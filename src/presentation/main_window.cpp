#include "presentation/main_window.h"
#include "presentation/power_analysis_window.h"

#include "domain/display_labels.h"
#include "persistence/json_project_store.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QGraphicsEllipseItem>
#include <QGraphicsItem>
#include <QGraphicsPathItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsTextItem>
#include <QGraphicsView>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainterPath>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStatusBar>
#include <QTableWidget>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>
#include <QtConcurrent>

#include <functional>
#include <map>
#include <type_traits>

namespace pbt::presentation {
namespace {

using namespace domain;

class ComponentItem final : public QGraphicsRectItem {
public:
  ComponentItem(std::function<void(QPointF)> moved,
                std::function<void()> toggled)
      : QGraphicsRectItem(0, 0, 150, 78), moved_(std::move(moved)),
        toggled_(std::move(toggled)) {
    setFlags(ItemIsMovable | ItemIsSelectable);
  }

protected:
  void mousePressEvent(QGraphicsSceneMouseEvent *event) override {
    dragStart_ = pos();
    QGraphicsRectItem::mousePressEvent(event);
  }

  void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override {
    QGraphicsRectItem::mouseReleaseEvent(event);
    if (pos() != dragStart_) {
      moved_(pos());
    }
  }

  void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override {
    QGraphicsRectItem::mouseDoubleClickEvent(event);
    toggled_();
  }

private:
  std::function<void(QPointF)> moved_;
  std::function<void()> toggled_;
  QPointF dragStart_;
};

class ConnectionItem final : public QGraphicsPathItem {
public:
  ConnectionItem(const QPainterPath &path,
                 std::function<void(QPointF)> addWaypoint,
                 std::function<void(bool)> selected)
      : QGraphicsPathItem(path), addWaypoint_(std::move(addWaypoint)),
        selected_(std::move(selected)) {
    setFlag(ItemIsSelectable);
  }

protected:
  void mousePressEvent(QGraphicsSceneMouseEvent *event) override {
    selected_(event->modifiers().testFlag(Qt::ControlModifier));
    QGraphicsPathItem::mousePressEvent(event);
  }
  void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override {
    addWaypoint_(event->scenePos());
    event->accept();
  }

private:
  std::function<void(QPointF)> addWaypoint_;
  std::function<void(bool)> selected_;
};

class ContainerItem final : public QGraphicsRectItem {
public:
  ContainerItem(const QRectF &bounds, std::function<void()> toggled)
      : QGraphicsRectItem(bounds), toggled_(std::move(toggled)) {
    setFlag(ItemIsSelectable);
  }

protected:
  void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override {
    toggled_();
    event->accept();
  }

private:
  std::function<void()> toggled_;
};

class RailLabelItem final : public QGraphicsTextItem {
public:
  RailLabelItem(QString label, std::function<void(QPointF)> moved)
      : QGraphicsTextItem(std::move(label)), moved_(std::move(moved)) {
    setFlags(ItemIsMovable | ItemIsSelectable);
    setDefaultTextColor(Qt::darkMagenta);
    setZValue(4);
  }

protected:
  void mousePressEvent(QGraphicsSceneMouseEvent *event) override {
    start_ = pos();
    QGraphicsTextItem::mousePressEvent(event);
  }
  void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override {
    QGraphicsTextItem::mouseReleaseEvent(event);
    if (pos() != start_)
      moved_(pos());
  }

private:
  std::function<void(QPointF)> moved_;
  QPointF start_;
};

class WaypointItem final : public QGraphicsEllipseItem {
public:
  WaypointItem(std::function<void(QPointF)> moved,
               std::function<void()> removed)
      : QGraphicsEllipseItem(-6, -6, 12, 12), moved_(std::move(moved)),
        removed_(std::move(removed)) {
    setFlags(ItemIsMovable | ItemIsSelectable);
    setBrush(QColor("#ffffff"));
    setPen(QPen(Qt::darkBlue, 2));
    setZValue(2);
  }

protected:
  void mousePressEvent(QGraphicsSceneMouseEvent *event) override {
    dragStart_ = pos();
    QGraphicsEllipseItem::mousePressEvent(event);
  }

  void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override {
    QGraphicsEllipseItem::mouseReleaseEvent(event);
    if (pos() != dragStart_)
      moved_(pos());
  }

  void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override {
    removed_();
    event->accept();
  }

private:
  std::function<void(QPointF)> moved_;
  std::function<void()> removed_;
  QPointF dragStart_;
};

class PortItem final : public QGraphicsEllipseItem {
public:
  PortItem(std::function<void(QPointF)> dropped)
      : QGraphicsEllipseItem(-6, -6, 12, 12), dropped_(std::move(dropped)) {
    setBrush(Qt::white);
    setPen(QPen(Qt::black, 2));
    setAcceptedMouseButtons(Qt::LeftButton);
    setFlag(ItemIsFocusable);
    setZValue(3);
  }

protected:
  void mousePressEvent(QGraphicsSceneMouseEvent *event) override {
    start_ = scenePos();
    setFocus();
    preview_ = scene()->addPath(QPainterPath(start_),
                                QPen(Qt::darkGreen, 2, Qt::DashLine));
    event->accept();
  }
  void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override {
    if (!preview_)
      return;
    QPainterPath path(start_);
    auto p = event->scenePos();
    auto middle = (start_.x() + p.x()) / 2;
    path.lineTo(middle, start_.y());
    path.lineTo(middle, p.y());
    path.lineTo(p);
    preview_->setPath(path);
    event->accept();
  }
  void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override {
    if (preview_) {
      scene()->removeItem(preview_);
      delete preview_;
      preview_ = nullptr;
    }
    dropped_(event->scenePos());
    event->accept();
  }
  void keyPressEvent(QKeyEvent *event) override {
    if (event->key() == Qt::Key_Escape && preview_) {
      scene()->removeItem(preview_);
      delete preview_;
      preview_ = nullptr;
      event->accept();
      return;
    }
    QGraphicsEllipseItem::keyPressEvent(event);
  }

private:
  std::function<void(QPointF)> dropped_;
  QPointF start_;
  QGraphicsPathItem *preview_{};
};

class EndpointItem final : public QGraphicsEllipseItem {
public:
  EndpointItem(bool dangling, std::function<void(QPointF)> dropped)
      : QGraphicsEllipseItem(-7, -7, 14, 14), dropped_(std::move(dropped)) {
    setBrush(dangling ? QBrush(Qt::NoBrush) : QBrush(QColor("#fff4b8")));
    setPen(QPen(dangling ? Qt::red : Qt::darkBlue, 2));
    setFlag(ItemIsMovable);
    setFlag(ItemIsSelectable);
    setZValue(5);
    if (dangling) {
      auto *a = new QGraphicsLineItem(-6, -6, 6, 6, this);
      auto *b = new QGraphicsLineItem(-6, 6, 6, -6, this);
      a->setPen(QPen(Qt::red, 2));
      b->setPen(QPen(Qt::red, 2));
    }
  }

protected:
  void mousePressEvent(QGraphicsSceneMouseEvent *event) override {
    start_ = pos();
    preview_ = scene()->addPath(QPainterPath(scenePos()),
                                QPen(Qt::darkGreen, 2, Qt::DashLine));
    QGraphicsEllipseItem::mousePressEvent(event);
  }
  void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override {
    QGraphicsEllipseItem::mouseMoveEvent(event);
    if (preview_) {
      QPainterPath p(start_);
      auto end = scenePos();
      p.lineTo(end.x(), p.currentPosition().y());
      p.lineTo(end);
      preview_->setPath(p);
    }
  }
  void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override {
    QGraphicsEllipseItem::mouseReleaseEvent(event);
    if (preview_) {
      scene()->removeItem(preview_);
      delete preview_;
      preview_ = nullptr;
    }
    if (pos() != start_)
      dropped_(scenePos());
  }

private:
  std::function<void(QPointF)> dropped_;
  QPointF start_;
  QGraphicsPathItem *preview_{};
};

QString componentTypeName(const ComponentSpec &spec) {
  return std::visit(
      [](const auto &value) {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, SourceSpec>)
          return QString("SOURCE");
        if constexpr (std::is_same_v<T, ConstantPowerLoadSpec>)
          return QString("CHARGE");
        if constexpr (std::is_same_v<T, LinearConverterSpec>)
          return QString("CV LINÉAIRE");
        if constexpr (std::is_same_v<T, DcDcConverterSpec>)
          return QString("DC/DC");
        return QString("LOI PERSONNALISÉE");
      },
      spec);
}

QString firstDiagnostic(const OperationResult &result) {
  return result.diagnostics.empty()
             ? QString("Modification refusée")
             : QString::fromStdString(result.diagnostics.front().message);
}

} // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
  setWindowTitle("Power Budget Tool V2");
  resize(1200, 720);
  service_.bootstrapProject().name = "Nouveau projet";

  scene_ = new QGraphicsScene(this);
  view_ = new QGraphicsView(scene_, this);
  view_->setRenderHint(QPainter::Antialiasing);
  setCentralWidget(view_);
  connect(scene_, &QGraphicsScene::selectionChanged, this,
          [this] { updateInspectorFromSelection(); });

  status_ = new QLabel(this);
  status_->setObjectName("calculationStatus");
  statusBar()->addWidget(status_);

  auto *fileMenu = menuBar()->addMenu("Fichier");
  fileMenu->addAction("Ouvrir", QKeySequence::Open, this, [this] { open(); });
  fileMenu->addAction("Sauvegarder", QKeySequence::Save, this,
                      [this] { save(); });
  auto *editMenu = menuBar()->addMenu("Édition");
  editMenu->addAction("Annuler", QKeySequence::Undo, this, [this] {
    if (service_.undo())
      refreshScene();
  });
  editMenu->addAction("Rétablir", QKeySequence::Redo, this, [this] {
    if (service_.redo())
      refreshScene();
  });

  auto *toolbar = addToolBar("Schéma");
  toolbar->addAction("Source", this, [this] { addSource(); });
  toolbar->addAction("Charge", this, [this] { addLoad(); });
  toolbar->addAction("CV linéaire", this, [this] { addLinear(); });
  toolbar->addAction("DC/DC", this, [this] { addDcDc(); });
  toolbar->addAction("Loi personnalisée", this, [this] { addCustomLaw(); });
  toolbar->addAction("Conteneur", this, [this] { createContainer(); });
  toolbar->addSeparator();
  toolbar->addAction("Supprimer", QKeySequence::Delete, this,
                     [this] { deleteSelection(); });
  toolbar->addAction("Calculer", this, [this] { calculate(); });

  auto *inspectorDock = new QDockWidget("Propriétés", this);
  auto *inspector = new QWidget(inspectorDock);
  auto *form = new QFormLayout(inspector);
  inspectorTitle_ = new QLabel("Aucun composant sélectionné", inspector);
  inspectorTitle_->setWordWrap(true);
  nameEdit_ = new QLineEdit(inspector);
  enabledEdit_ = new QCheckBox("Composant actif", inspector);
  primaryLabel_ = new QLabel(inspector);
  primaryEdit_ = new QDoubleSpinBox(inspector);
  secondaryLabel_ = new QLabel(inspector);
  secondaryEdit_ = new QDoubleSpinBox(inspector);
  inspectorHint_ = new QLabel(inspector);
  inspectorHint_->setWordWrap(true);
  efficiencyTable_ = new QTableWidget(0, 2, inspector);
  lawLabel_ = new QLabel("Pin(Pout)", inspector);
  lawExpression_ = new QLineEdit(inspector);
  lawExpression_->setPlaceholderText("Pout / 0.9 + 0.2");
  efficiencyTable_->setHorizontalHeaderLabels({"Pout (W)", "Rendement (%)"});
  efficiencyTable_->horizontalHeader()->setSectionResizeMode(
      QHeaderView::Stretch);
  auto *efficiencyButtons = new QHBoxLayout;
  addEfficiencyPointButton_ = new QPushButton("Ajouter un point", inspector);
  removeEfficiencyPointButton_ = new QPushButton("Retirer", inspector);
  efficiencyButtons->addWidget(addEfficiencyPointButton_);
  efficiencyButtons->addWidget(removeEfficiencyPointButton_);
  applyButton_ = new QPushButton("Appliquer", inspector);
  for (auto *editor : {primaryEdit_, secondaryEdit_}) {
    editor->setDecimals(6);
    editor->setRange(-1.0e9, 1.0e9);
  }
  form->addRow(inspectorTitle_);
  form->addRow("Nom", nameEdit_);
  form->addRow(enabledEdit_);
  form->addRow(primaryLabel_, primaryEdit_);
  form->addRow(secondaryLabel_, secondaryEdit_);
  form->addRow(inspectorHint_);
  form->addRow(efficiencyTable_);
  form->addRow(lawLabel_, lawExpression_);
  form->addRow(efficiencyButtons);
  form->addRow(applyButton_);
  inspectorDock->setWidget(inspector);
  addDockWidget(Qt::RightDockWidgetArea, inspectorDock);
  connect(applyButton_, &QPushButton::clicked, this,
          [this] { applyInspector(); });
  connect(addEfficiencyPointButton_, &QPushButton::clicked, this,
          [this] { addEfficiencyPoint(); });
  connect(removeEfficiencyPointButton_, &QPushButton::clicked, this,
          [this] { removeEfficiencyPoint(); });

  auto *modesDock = new QDockWidget("Modes", this);
  auto *modesWidget = new QWidget(modesDock);
  auto *modesLayout = new QVBoxLayout(modesWidget);
  modeSelector_ = new QComboBox(modesWidget);
  auto *modeButtons = new QHBoxLayout;
  auto *createModeButton = new QPushButton("Créer", modesWidget);
  renameModeButton_ = new QPushButton("Renommer", modesWidget);
  deleteModeButton_ = new QPushButton("Supprimer", modesWidget);
  modeButtons->addWidget(createModeButton);
  modeButtons->addWidget(renameModeButton_);
  modeButtons->addWidget(deleteModeButton_);
  modeTable_ = new QTableWidget(0, 2, modesWidget);
  modeTable_->setHorizontalHeaderLabels({"Composant", "ON"});
  modeTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
  modeTable_->horizontalHeader()->setSectionResizeMode(
      1, QHeaderView::ResizeToContents);
  modesLayout->addWidget(modeSelector_);
  modesLayout->addLayout(modeButtons);
  modesLayout->addWidget(modeTable_);
  modesDock->setWidget(modesWidget);
  addDockWidget(Qt::LeftDockWidgetArea, modesDock);
  connect(modeSelector_, &QComboBox::currentIndexChanged, this,
          [this](int index) { selectMode(index); });
  connect(createModeButton, &QPushButton::clicked, this,
          [this] { createMode(); });
  connect(renameModeButton_, &QPushButton::clicked, this,
          [this] { renameMode(); });
  connect(deleteModeButton_, &QPushButton::clicked, this,
          [this] { deleteMode(); });
  connect(modeTable_, &QTableWidget::itemChanged, this,
          [this](QTableWidgetItem *item) {
            if (item->column() != 1)
              return;
            const auto id =
                ComponentId{item->data(Qt::UserRole).toString().toStdString()};
            const auto result = service_.setComponentEnabled(
                id, item->checkState() == Qt::Checked, activeMode_);
            if (!result.accepted)
              QMessageBox::warning(this, "Modes", firstDiagnostic(result));
            refreshScene();
          });

  auto *scenariosDock = new QDockWidget("Scénarios", this);
  auto *scenariosWidget = new QWidget(scenariosDock);
  auto *scenariosLayout = new QVBoxLayout(scenariosWidget);
  scenarioSelector_ = new QComboBox(scenariosWidget);
  auto *scenarioButtons = new QHBoxLayout;
  auto *createScenarioButton = new QPushButton("Créer", scenariosWidget);
  renameScenarioButton_ = new QPushButton("Renommer", scenariosWidget);
  deleteScenarioButton_ = new QPushButton("Supprimer", scenariosWidget);
  scenarioButtons->addWidget(createScenarioButton);
  scenarioButtons->addWidget(renameScenarioButton_);
  scenarioButtons->addWidget(deleteScenarioButton_);
  auto *marginRow = new QHBoxLayout;
  marginRow->addWidget(new QLabel("Facteur de marge", scenariosWidget));
  scenarioMargin_ = new QDoubleSpinBox(scenariosWidget);
  scenarioMargin_->setRange(1.0, 100.0);
  scenarioMargin_->setDecimals(3);
  scenarioMargin_->setSingleStep(0.05);
  marginRow->addWidget(scenarioMargin_);
  scenarioTable_ = new QTableWidget(0, 2, scenariosWidget);
  scenarioTable_->setObjectName("scenarioTimelineTable");
  scenarioTable_->setHorizontalHeaderLabels(
      {"Mode ou bloc", "Durée (s) / répétitions"});
  scenarioTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
  scenarioTable_->setSelectionMode(QAbstractItemView::ExtendedSelection);
  scenarioTable_->horizontalHeader()->setSectionResizeMode(
      0, QHeaderView::Stretch);
  scenarioTable_->horizontalHeader()->setSectionResizeMode(
      1, QHeaderView::ResizeToContents);
  auto *segmentButtons = new QHBoxLayout;
  auto *addSegmentButton = new QPushButton("Ajouter", scenariosWidget);
  auto *removeSegmentButton = new QPushButton("Retirer", scenariosWidget);
  auto *upSegmentButton = new QPushButton("Monter", scenariosWidget);
  auto *downSegmentButton = new QPushButton("Descendre", scenariosWidget);
  auto *repeatSegmentButton = new QPushButton("Répéter", scenariosWidget);
  auto *dissolveRepeatButton = new QPushButton("Dissoudre", scenariosWidget);
  for (auto *button :
       {addSegmentButton, removeSegmentButton, upSegmentButton,
        downSegmentButton, repeatSegmentButton, dissolveRepeatButton})
    segmentButtons->addWidget(button);
  scenarioResult_ = new QLabel(scenariosWidget);
  scenarioResult_->setWordWrap(true);
  timelineScene_ = new QGraphicsScene(this);
  timelineView_ = new QGraphicsView(timelineScene_, scenariosWidget);
  timelineView_->setInteractive(false);
  timelineView_->setMinimumHeight(105);
  timelineView_->setMaximumHeight(145);
  timelineView_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  auto *analysisButton =
      new QPushButton("Analyse de puissance…", scenariosWidget);
  scenariosLayout->addWidget(scenarioSelector_);
  scenariosLayout->addLayout(scenarioButtons);
  scenariosLayout->addLayout(marginRow);
  scenariosLayout->addWidget(scenarioTable_);
  scenariosLayout->addLayout(segmentButtons);
  scenariosLayout->addWidget(scenarioResult_);
  scenariosLayout->addWidget(new QLabel("Chronologie", scenariosWidget));
  scenariosLayout->addWidget(timelineView_);
  scenariosLayout->addWidget(analysisButton);
  scenariosDock->setWidget(scenariosWidget);
  addDockWidget(Qt::LeftDockWidgetArea, scenariosDock);
  tabifyDockWidget(modesDock, scenariosDock);
  connect(scenarioSelector_, &QComboBox::currentIndexChanged, this,
          [this](int index) { selectScenario(index); });
  connect(createScenarioButton, &QPushButton::clicked, this,
          [this] { createScenario(); });
  connect(renameScenarioButton_, &QPushButton::clicked, this,
          [this] { renameScenario(); });
  connect(deleteScenarioButton_, &QPushButton::clicked, this,
          [this] { deleteScenario(); });
  connect(addSegmentButton, &QPushButton::clicked, this,
          [this] { addScenarioSegment(); });
  connect(removeSegmentButton, &QPushButton::clicked, this,
          [this] { removeScenarioSegment(); });
  connect(upSegmentButton, &QPushButton::clicked, this,
          [this] { moveScenarioSegment(-1); });
  connect(downSegmentButton, &QPushButton::clicked, this,
          [this] { moveScenarioSegment(1); });
  connect(repeatSegmentButton, &QPushButton::clicked, this,
          [this] { createScenarioRepeatBlock(); });
  connect(dissolveRepeatButton, &QPushButton::clicked, this,
          [this] { dissolveScenarioRepeatBlock(); });
  connect(analysisButton, &QPushButton::clicked, this,
          [this] { openPowerAnalysis(); });
  connect(scenarioMargin_, &QDoubleSpinBox::valueChanged, this,
          [this](double value) {
            if (!activeScenario_)
              return;
            auto result = service_.setScenarioMargin(*activeScenario_, value);
            if (!result.accepted)
              QMessageBox::warning(this, "Scénarios", firstDiagnostic(result));
            refreshScene();
          });

  auto *profilesDock = new QDockWidget("Profils d'analyse", this);
  auto *profilesWidget = new QWidget(profilesDock);
  auto *profilesLayout = new QVBoxLayout(profilesWidget);
  profileSelector_ = new QComboBox(profilesWidget);
  auto *profileButtons = new QHBoxLayout;
  auto *createProfileButton = new QPushButton("Créer", profilesWidget);
  renameProfileButton_ = new QPushButton("Renommer", profilesWidget);
  deleteProfileButton_ = new QPushButton("Supprimer", profilesWidget);
  profileButtons->addWidget(createProfileButton);
  profileButtons->addWidget(renameProfileButton_);
  profileButtons->addWidget(deleteProfileButton_);
  auto *globalRow = new QHBoxLayout;
  globalLossEnabled_ = new QCheckBox("Pertes globales max.", profilesWidget);
  globalLossLimit_ = new QDoubleSpinBox(profilesWidget);
  globalLossLimit_->setRange(0, 1.0e12);
  globalLossLimit_->setDecimals(3);
  globalRow->addWidget(globalLossEnabled_);
  globalRow->addWidget(globalLossLimit_);
  profileTable_ = new QTableWidget(0, 4, profilesWidget);
  profileTable_->setHorizontalHeaderLabels({"Composant", "I source max. (A)",
                                            "P source max. (W)",
                                            "Pertes max. (W)"});
  profileTable_->horizontalHeader()->setSectionResizeMode(0,
                                                          QHeaderView::Stretch);
  for (int column = 1; column < 4; ++column)
    profileTable_->horizontalHeader()->setSectionResizeMode(
        column, QHeaderView::ResizeToContents);
  containerProfileTable_ = new QTableWidget(0, 2, profilesWidget);
  containerProfileTable_->setHorizontalHeaderLabels(
      {"Conteneur", "Pertes max. (W)"});
  containerProfileTable_->horizontalHeader()->setSectionResizeMode(
      0, QHeaderView::Stretch);
  containerProfileTable_->horizontalHeader()->setSectionResizeMode(
      1, QHeaderView::ResizeToContents);
  profilesLayout->addWidget(profileSelector_);
  profilesLayout->addLayout(profileButtons);
  profilesLayout->addLayout(globalRow);
  profilesLayout->addWidget(profileTable_);
  profilesLayout->addWidget(
      new QLabel("Limites des conteneurs", profilesWidget));
  profilesLayout->addWidget(containerProfileTable_);
  profilesDock->setWidget(profilesWidget);
  addDockWidget(Qt::RightDockWidgetArea, profilesDock);
  tabifyDockWidget(inspectorDock, profilesDock);
  connect(profileSelector_, &QComboBox::currentIndexChanged, this,
          [this](int index) { selectProfile(index); });
  connect(createProfileButton, &QPushButton::clicked, this,
          [this] { createProfile(); });
  connect(renameProfileButton_, &QPushButton::clicked, this,
          [this] { renameProfile(); });
  connect(deleteProfileButton_, &QPushButton::clicked, this,
          [this] { deleteProfile(); });
  connect(profileTable_, &QTableWidget::itemChanged, this,
          [this](QTableWidgetItem *item) { updateProfileThreshold(item); });
  connect(containerProfileTable_, &QTableWidget::itemChanged, this,
          [this](QTableWidgetItem *item) {
            updateContainerProfileThreshold(item);
          });
  auto updateGlobal = [this] {
    if (!activeProfile_)
      return;
    auto profile = service_.project().profiles.at(*activeProfile_);
    profile.globalLossMax =
        globalLossEnabled_->isChecked()
            ? std::optional<PowerW>{{globalLossLimit_->value()}}
            : std::nullopt;
    auto result = service_.updateProfile(std::move(profile));
    if (!result.accepted)
      QMessageBox::warning(this, "Profils", firstDiagnostic(result));
    refreshScene();
  };
  connect(globalLossEnabled_, &QCheckBox::toggled, this,
          [updateGlobal](bool) { updateGlobal(); });
  connect(globalLossLimit_, &QDoubleSpinBox::editingFinished, this,
          updateGlobal);

  auto *containersDock = new QDockWidget("Conteneurs", this);
  auto *containersWidget = new QWidget(containersDock);
  auto *containersLayout = new QVBoxLayout(containersWidget);
  containerSelector_ = new QComboBox(containersWidget);
  auto *containerButtons = new QHBoxLayout;
  auto *createContainerButton =
      new QPushButton("Créer depuis la sélection", containersWidget);
  deleteContainerButton_ = new QPushButton("Supprimer", containersWidget);
  containerButtons->addWidget(createContainerButton);
  containerButtons->addWidget(deleteContainerButton_);
  auto *containerForm = new QFormLayout;
  containerName_ = new QLineEdit(containersWidget);
  containerParent_ = new QComboBox(containersWidget);
  containerMargin_ = new QDoubleSpinBox(containersWidget);
  containerEnabled_ =
      new QCheckBox("Actif dans l'état affiché", containersWidget);
  containerEnabled_->setTristate(true);
  containerMargin_->setRange(0, 1000);
  containerMargin_->setDecimals(1);
  containerForm->addRow("Nom", containerName_);
  containerForm->addRow("Parent", containerParent_);
  containerForm->addRow("Marge supplémentaire", containerMargin_);
  containerForm->addRow(containerEnabled_);
  containerMembers_ = new QTableWidget(0, 2, containersWidget);
  containerMembers_->setHorizontalHeaderLabels({"Composant", "Membre"});
  containerMembers_->horizontalHeader()->setSectionResizeMode(
      0, QHeaderView::Stretch);
  containerMembers_->horizontalHeader()->setSectionResizeMode(
      1, QHeaderView::ResizeToContents);
  auto *applyContainerButton = new QPushButton("Appliquer", containersWidget);
  containerResult_ = new QLabel(containersWidget);
  containerResult_->setWordWrap(true);
  containersLayout->addWidget(containerSelector_);
  containersLayout->addLayout(containerButtons);
  containersLayout->addLayout(containerForm);
  containersLayout->addWidget(containerMembers_);
  containersLayout->addWidget(containerResult_);
  containersLayout->addWidget(applyContainerButton);
  containersDock->setWidget(containersWidget);
  addDockWidget(Qt::RightDockWidgetArea, containersDock);
  tabifyDockWidget(inspectorDock, containersDock);
  connect(containerSelector_, &QComboBox::currentIndexChanged, this,
          [this](int index) { selectContainer(index); });
  connect(createContainerButton, &QPushButton::clicked, this,
          [this] { createContainer(); });
  connect(deleteContainerButton_, &QPushButton::clicked, this,
          [this] { deleteContainer(); });
  connect(applyContainerButton, &QPushButton::clicked, this,
          [this] { applyContainer(); });
  connect(containerEnabled_, &QCheckBox::checkStateChanged, this,
          [this](Qt::CheckState state) {
            if (!activeContainer_ || state == Qt::PartiallyChecked)
              return;
            auto result = service_.setContainerEnabled(
                *activeContainer_, state == Qt::Checked, activeMode_);
            if (!result.accepted)
              QMessageBox::warning(this, "Conteneur", firstDiagnostic(result));
            refreshScene();
          });
  recalculationTimer_ = new QTimer(this);
  recalculationTimer_->setSingleShot(true);
  recalculationTimer_->setInterval(80);
  connect(recalculationTimer_, &QTimer::timeout, this,
          [this] { startRecalculation(); });
  clearInspector();
  refreshScene();
  autosaveTimer_ = new QTimer(this);
  autosaveTimer_->setInterval(30000);
  connect(autosaveTimer_, &QTimer::timeout, this, [this] { autosave(); });
  autosaveTimer_->start();
  QTimer::singleShot(0, this, [this] { recoverAutosaveAtStartup(); });
}

void MainWindow::addSource() {
  bool ok;
  const auto name = QInputDialog::getText(this, "Source", "Nom",
                                          QLineEdit::Normal, "Source", &ok);
  if (!ok)
    return;
  const auto voltage = QInputDialog::getDouble(this, "Source", "Tension (V)",
                                               28, -10000, 10000, 3, &ok);
  if (!ok || voltage == 0)
    return;
  auto component = makeSource(name.toStdString(), {voltage});
  service_.addComponent(std::move(component),
                        {40.0 + placementIndex_ * 20.0, 80.0});
  ++placementIndex_;
  refreshScene();
}

void MainWindow::addLoad() {
  bool ok;
  const auto name = QInputDialog::getText(this, "Charge", "Nom",
                                          QLineEdit::Normal, "Charge", &ok);
  if (!ok)
    return;
  const auto power = QInputDialog::getDouble(this, "Charge", "Puissance (W)", 1,
                                             0, 1e9, 3, &ok);
  if (!ok)
    return;
  auto component = makeLoad(name.toStdString(), {power});
  service_.addComponent(std::move(component),
                        {400.0 + placementIndex_ * 20.0, 80.0});
  ++placementIndex_;
  refreshScene();
}

void MainWindow::addLinear() {
  bool ok;
  const auto name = QInputDialog::getText(this, "Convertisseur linéaire", "Nom",
                                          QLineEdit::Normal, "Linear CV", &ok);
  if (!ok)
    return;
  const auto voltage = QInputDialog::getDouble(this, "Convertisseur linéaire",
                                               "Tension de sortie (V)", 5,
                                               -10000, 10000, 3, &ok);
  if (!ok || voltage == 0)
    return;
  auto component = makeLinearConverter(name.toStdString(), {voltage});
  service_.addComponent(std::move(component),
                        {220.0 + placementIndex_ * 20.0, 180.0});
  ++placementIndex_;
  refreshScene();
}

void MainWindow::addDcDc() {
  bool ok;
  const auto name =
      QInputDialog::getText(this, "Convertisseur à rendement", "Nom",
                            QLineEdit::Normal, "DC/DC", &ok);
  if (!ok)
    return;
  const auto voltage = QInputDialog::getDouble(
      this, "Convertisseur à rendement", "Tension de sortie (V)", 5, -10000,
      10000, 3, &ok);
  if (!ok || voltage == 0)
    return;
  const auto efficiency =
      QInputDialog::getDouble(this, "Convertisseur à rendement",
                              "Rendement (%)", 90, 0.01, 100, 2, &ok);
  if (!ok)
    return;
  auto component = makeDcDcConverter(name.toStdString(), {voltage},
                                     {{{0}, {efficiency / 100.0}}});
  service_.addComponent(std::move(component),
                        {220.0 + placementIndex_ * 20.0, 280.0});
  ++placementIndex_;
  refreshScene();
}

void MainWindow::addCustomLaw() {
  bool accepted = false;
  const auto name =
      QInputDialog::getText(this, "Composant à loi personnalisée", "Nom",
                            QLineEdit::Normal, "Loi personnalisée", &accepted);
  if (!accepted)
    return;
  const auto voltage = QInputDialog::getDouble(
      this, "Composant à loi personnalisée", "Tension de sortie (V)", 5, -10000,
      10000, 3, &accepted);
  if (!accepted || voltage == 0)
    return;
  const auto expression = QInputDialog::getText(
      this, "Composant à loi personnalisée", "Expression de Pin utilisant Pout",
      QLineEdit::Normal, "Pout / 0.9", &accepted);
  if (!accepted)
    return;
  const auto result = service_.addComponent(
      makeCustomLawComponent(name.toStdString(), {voltage},
                             expression.toStdString()),
      {220.0 + placementIndex_ * 20.0, 380.0});
  if (!result.accepted) {
    QMessageBox::warning(this, "Loi personnalisée", firstDiagnostic(result));
    return;
  }
  ++placementIndex_;
  refreshScene();
}

void MainWindow::addEfficiencyPoint() {
  const int row = efficiencyTable_->rowCount();
  efficiencyTable_->insertRow(row);
  efficiencyTable_->setItem(
      row, 0, new QTableWidgetItem(QString::number(row ? 100.0 * row : 0.0)));
  efficiencyTable_->setItem(row, 1, new QTableWidgetItem("90"));
}
void MainWindow::removeEfficiencyPoint() {
  if (efficiencyTable_->rowCount() <= 1) {
    QMessageBox::information(this, "DC/DC",
                             "La courbe doit conserver au moins un point.");
    return;
  }
  const int row = efficiencyTable_->currentRow() >= 0
                      ? efficiencyTable_->currentRow()
                      : efficiencyTable_->rowCount() - 1;
  efficiencyTable_->removeRow(row);
}

void MainWindow::connectSelection() {
  QList<QGraphicsItem *> selected;
  for (auto *item : scene_->selectedItems()) {
    if (item->data(1).toString() == "component")
      selected.push_back(item);
  }
  if (selected.size() != 2) {
    QMessageBox::information(this, "Connexion",
                             "Sélectionne exactement deux composants.");
    return;
  }
  ComponentId first{selected[0]->data(0).toString().toStdString()};
  ComponentId second{selected[1]->data(0).toString().toStdString()};
  const auto &components = service_.project().schematic.components();
  const auto validDirection = [&](const auto &from, const auto &to) {
    return components.at(from).output && components.at(to).input;
  };
  ComponentId from = first;
  ComponentId to = second;
  if (!validDirection(from, to)) {
    from = second;
    to = first;
  }
  if (!validDirection(from, to)) {
    QMessageBox::warning(
        this, "Connexion",
        "Il faut sélectionner un producteur et un consommateur.");
    return;
  }
  auto net = makeNet("");
  const auto producer = *components.at(from).output;
  const auto consumer = *components.at(to).input;
  const auto result =
      service_.addConnection(std::move(net), producer, consumer);
  if (!result.accepted)
    QMessageBox::warning(this, "Connexion", firstDiagnostic(result));
  refreshScene();
}

void MainWindow::deleteSelection() {
  const auto selected = scene_->selectedItems();
  if (selected.size() != 1) {
    QMessageBox::information(
        this, "Supprimer",
        "Sélectionne exactement un rail ou un point de passage.");
    return;
  }
  const auto kind = selected.front()->data(1).toString();
  const auto connectionId =
      ConnectionId{selected.front()->data(0).toString().toStdString()};
  if (kind == "component") {
    auto componentId =
        ComponentId{selected.front()->data(0).toString().toStdString()};
    int connections = 0;
    for (const auto &[railId, rail] : service_.project().schematic.nets()) {
      (void)railId;
      for (const auto &connection : rail.connections)
        for (auto endpoint : {connection.endpointA, connection.endpointB})
          if (endpoint &&
              service_.project().schematic.ports().at(*endpoint).owner ==
                  componentId) {
            ++connections;
            break;
          }
    }
    const auto answer = QMessageBox::question(
        this, "Supprimer le composant",
        QString("Supprimer ce composant et %1 connexion(s) associée(s) ?")
            .arg(connections));
    if (answer != QMessageBox::Yes)
      return;
    auto result = service_.deleteComponent(componentId);
    if (!result.accepted)
      QMessageBox::warning(this, "Composant", firstDiagnostic(result));
    else if (inspectedComponent_ == componentId)
      inspectedComponent_.reset();
    refreshScene();
    return;
  }
  if (kind == "waypoint") {
    deleteWaypoint(connectionId, selected.front()->data(2).toInt());
    return;
  }
  if (kind == "container") {
    activeContainer_ =
        ContainerId{selected.front()->data(0).toString().toStdString()};
    deleteContainer();
    return;
  }
  if (kind != "connection") {
    QMessageBox::information(this, "Supprimer",
                             "Cet élément ne peut pas être supprimé ici.");
    return;
  }
  const auto answer = QMessageBox::question(
      this, "Supprimer le rail", "Supprimer cette connexion électrique ?");
  if (answer != QMessageBox::Yes)
    return;
  const auto result = service_.deleteConnection(connectionId);
  if (!result.accepted)
    QMessageBox::warning(this, "Connexion", firstDiagnostic(result));
  refreshScene();
}

void MainWindow::addWaypoint(const ConnectionId &connectionId, double x,
                             double y) {
  std::vector<Point> waypoints;
  if (const auto layout =
          service_.project().presentation.connections.find(connectionId);
      layout != service_.project().presentation.connections.end())
    waypoints = layout->second.waypoints;
  waypoints.push_back({x, y});
  const auto result =
      service_.setConnectionWaypoints(connectionId, std::move(waypoints));
  if (!result.accepted)
    QMessageBox::warning(this, "Connexion", firstDiagnostic(result));
  refreshScene();
}

void MainWindow::moveWaypoint(const ConnectionId &connectionId, int index,
                              double x, double y) {
  const auto layout =
      service_.project().presentation.connections.find(connectionId);
  if (layout == service_.project().presentation.connections.end() ||
      index < 0 || index >= static_cast<int>(layout->second.waypoints.size()))
    return;
  auto waypoints = layout->second.waypoints;
  waypoints[index] = {x, y};
  service_.setConnectionWaypoints(connectionId, std::move(waypoints));
  QTimer::singleShot(0, this, [this] { refreshScene(); });
}

void MainWindow::deleteWaypoint(const ConnectionId &connectionId, int index) {
  const auto layout =
      service_.project().presentation.connections.find(connectionId);
  if (layout == service_.project().presentation.connections.end() ||
      index < 0 || index >= static_cast<int>(layout->second.waypoints.size()))
    return;
  auto waypoints = layout->second.waypoints;
  waypoints.erase(waypoints.begin() + index);
  const auto result =
      service_.setConnectionWaypoints(connectionId, std::move(waypoints));
  if (!result.accepted)
    QMessageBox::warning(this, "Connexion", firstDiagnostic(result));
  QTimer::singleShot(0, this, [this] { refreshScene(); });
}

void MainWindow::dropConnection(const PortId &start, const QPointF &position) {
  std::optional<PortId> target;
  for (auto *item : scene_->items(position))
    if (item->data(1).toString() == "port") {
      auto candidate = PortId{item->data(0).toString().toStdString()};
      if (candidate != start) {
        target = candidate;
        break;
      }
    }
  const auto result =
      service_.dropConnection(start, target, {position.x(), position.y()});
  if (!result.accepted)
    QMessageBox::warning(this, "Connexion", firstDiagnostic(result));
  refreshScene();
}

void MainWindow::dropEndpoint(const ConnectionId &id, int endpoint,
                              const QPointF &position) {
  std::optional<PortId> target;
  for (auto *item : scene_->items(position))
    if (item->data(1).toString() == "port") {
      target = PortId{item->data(0).toString().toStdString()};
      break;
    }
  auto result =
      service_.dropEndpoint(id, endpoint, target, {position.x(), position.y()});
  if (!result.accepted)
    QMessageBox::warning(this, "Connexion", firstDiagnostic(result));
  selectedConnection_ = id;
  refreshScene();
}

void MainWindow::updatePosition(const ComponentId &id, double x, double y) {
  service_.mutate([&](Project &project) {
    project.presentation.components[id] = {{x, y}};
    return OperationResult{};
  });
  QTimer::singleShot(0, this, [this] { refreshScene(); });
}

void MainWindow::refreshScene() {
  setWindowTitle(
      QString("Power Budget Tool V2%1").arg(service_.isModified() ? " *" : ""));
  ++calculationGeneration_;
  recalculationTimer_->start();
  status_->setText("Calcul…");
}

void MainWindow::startRecalculation() {
  const auto generation = calculationGeneration_;
  const auto project = service_.project();
  const auto mode = activeMode_;
  const auto profile = activeProfile_;
  auto *watcher = new QFutureWatcher<CalculationBundle>(this);
  connect(watcher, &QFutureWatcher<CalculationBundle>::finished, this,
          [this, watcher, generation] {
            auto result = watcher->result();
            watcher->deleteLater();
            if (generation != calculationGeneration_)
              return;
            renderScene(std::move(result));
          });
  watcher->setFuture(QtConcurrent::run([project, mode, profile] {
    Calculator calculator;
    return CalculationBundle{calculator.calculate(project, mode, profile),
                             calculator.calculateScenarios(project, profile)};
  }));
}

void MainWindow::renderScene(CalculationBundle bundle) {
  latestAnalysis_ = std::move(bundle.analysis);
  latestScenarioResults_ = std::move(bundle.scenarios);
  const auto &result = *latestAnalysis_;
  globalLossEnabled_->setText("Puissance système max.");
  const QSignalBlocker sceneBlocker(scene_);
  if (activeMode_ && !service_.project().modes.contains(*activeMode_))
    activeMode_.reset();
  const auto selectedId = inspectedComponent_;
  scene_->clear();
  std::map<ComponentId, QGraphicsItem *> items;
  for (const auto &[id, component] :
       service_.project().schematic.components()) {
    const auto componentResult = result.components.at(id);
    const auto state = componentResult.state;
    const bool warning =
        std::ranges::any_of(result.diagnostics, [&](const auto &diagnostic) {
          return diagnostic.severity == Severity::Warning &&
                 diagnostic.entityId == id.value();
        });
    const QColor color = state == EntityState::Off         ? QColor("#dddddd")
                         : state == EntityState::Unpowered ? QColor("#d9d7ee")
                         : state == EntityState::Error     ? QColor("#ffaaaa")
                         : warning                         ? QColor("#ffe082")
                                                           : QColor("#dceeff");
    const QString stateText = state == EntityState::Off ? "OFF"
                              : state == EntityState::Unpowered
                                  ? "⚡ NON ALIMENTÉ"
                              : state == EntityState::Error ? "⛔ ERREUR"
                              : warning                     ? "⚠ WARNING"
                                                            : "ALIMENTÉ";
    auto *item = new ComponentItem(
        [this, id](QPointF position) {
          updatePosition(id, position.x(), position.y());
        },
        [this, id] { toggleComponent(id); });
    item->setPen(QPen(state == EntityState::Error ? Qt::red
                      : warning                   ? Qt::darkYellow
                                                  : Qt::black,
                      state == EntityState::Error || warning ? 3 : 2));
    item->setBrush(color);
    item->setData(0, QString::fromStdString(id.value()));
    item->setData(1, "component");
    if (const auto layout = service_.project().presentation.components.find(id);
        layout != service_.project().presentation.components.end()) {
      item->setPos(layout->second.position.x, layout->second.position.y);
    }
    scene_->addItem(item);
    auto *text =
        scene_->addText(QString("%1 — %2\n%3\nPin %4 W  Pout %5 W\nPertes %6 W")
                            .arg(componentTypeName(component.spec), stateText,
                                 QString::fromStdString(component.name))
                            .arg(componentResult.input.value, 0, 'g', 4)
                            .arg(componentResult.output.value, 0, 'g', 4)
                            .arg(componentResult.loss.value, 0, 'g', 4));
    text->setParentItem(item);
    text->setPos(8, 4);
    if (component.input) {
      auto id = *component.input;
      auto *port =
          new PortItem([this, id](QPointF p) { dropConnection(id, p); });
      port->setParentItem(item);
      port->setPos(0, 39);
      port->setData(0, QString::fromStdString(id.value()));
      port->setData(1, "port");
      port->setData(2, "input");
    }
    if (component.output) {
      auto id = *component.output;
      auto *port =
          new PortItem([this, id](QPointF p) { dropConnection(id, p); });
      port->setParentItem(item);
      port->setPos(150, 39);
      port->setData(0, QString::fromStdString(id.value()));
      port->setData(1, "port");
      port->setData(2, "output");
    }
    items[id] = item;
  }

  std::map<ContainerId, QRectF> containerBounds;
  std::function<QRectF(ContainerId)> boundsFor = [&](ContainerId id) {
    if (containerBounds.contains(id))
      return containerBounds[id];
    QRectF bounds;
    bool initialized = false;
    const auto &container = service_.project().schematic.containers().at(id);
    for (auto componentId : container.components)
      if (items.contains(componentId)) {
        auto rect = items[componentId]->sceneBoundingRect();
        bounds = initialized ? bounds.united(rect) : rect;
        initialized = true;
      }
    for (const auto &[childId, child] :
         service_.project().schematic.containers())
      if (child.parent == id) {
        auto rect = boundsFor(childId);
        if (!rect.isNull()) {
          bounds = initialized ? bounds.united(rect) : rect;
          initialized = true;
        }
      }
    if (!initialized)
      return QRectF{};
    double extra = 0;
    if (auto layout = service_.project().presentation.containers.find(id);
        layout != service_.project().presentation.containers.end())
      extra = layout->second.extraMargin;
    bounds.adjust(-25 - extra, -35 - extra, 25 + extra, 25 + extra);
    containerBounds[id] = bounds;
    return bounds;
  };
  for (const auto &[id, container] :
       service_.project().schematic.containers()) {
    auto bounds = boundsFor(id);
    if (bounds.isNull())
      continue;
    auto *frame = new ContainerItem(bounds, [this, id] {
      std::vector<ComponentId> members;
      std::function<void(ContainerId)> collect = [&](ContainerId current) {
        const auto &value =
            service_.project().schematic.containers().at(current);
        members.insert(members.end(), value.components.begin(),
                       value.components.end());
        for (const auto &[childId, child] :
             service_.project().schematic.containers())
          if (child.parent == current)
            collect(childId);
      };
      collect(id);
      bool allOn = !members.empty();
      for (auto componentId : members) {
        const auto &component =
            service_.project().schematic.components().at(componentId);
        allOn &= activeMode_ ? service_.project()
                                   .modes.at(*activeMode_)
                                   .states.at(componentId)
                             : component.enabled;
      }
      auto command = service_.setContainerEnabled(id, !allOn, activeMode_);
      if (!command.accepted)
        QMessageBox::warning(this, "Conteneur", firstDiagnostic(command));
      refreshScene();
    });
    frame->setData(0, QString::fromStdString(id.value()));
    frame->setData(1, "container");
    frame->setZValue(-2);
    bool warning =
        std::ranges::any_of(result.diagnostics, [&](const auto &diagnostic) {
          return diagnostic.severity == Severity::Warning &&
                 diagnostic.entityId == id.value();
        });
    frame->setPen(QPen(warning ? Qt::darkYellow : Qt::darkGray, warning ? 4 : 2,
                       Qt::DashLine));
    frame->setBrush(Qt::NoBrush);
    scene_->addItem(frame);
    auto *label = scene_->addText(
        QString("%1 — Pin %2 W, pertes %3 W")
            .arg(QString::fromStdString(container.name))
            .arg(result.containers.at(id).input.value, 0, 'g', 4)
            .arg(result.containers.at(id).loss.value, 0, 'g', 4));
    label->setParentItem(frame);
    label->setPos(bounds.left() + 5, bounds.top() + 3);
    if (activeContainer_ && *activeContainer_ == id)
      frame->setSelected(true);
  }

  std::map<RailId, QRectF> railBounds;
  for (const auto &[netId, net] : service_.project().schematic.nets()) {
    bool railSelected = selectedRail_ && *selectedRail_ == netId;
    for (const auto &connectionModel : net.connections) {
      const auto layoutIt =
          service_.project().presentation.connections.find(connectionModel.id);
      ConnectionLayout emptyLayout;
      const auto &layout =
          layoutIt == service_.project().presentation.connections.end()
              ? emptyLayout
              : layoutIt->second;
      auto endpointPosition =
          [&](const std::optional<PortId> &endpoint,
              const std::optional<Point> &dangling) -> std::optional<QPointF> {
        if (!endpoint) {
          if (!dangling)
            return {};
          return QPointF{dangling->x, dangling->y};
        }
        auto port = service_.project().schematic.ports().find(*endpoint);
        if (port == service_.project().schematic.ports().end() ||
            !items.contains(port->second.owner))
          return {};
        auto point = items[port->second.owner]->sceneBoundingRect().center();
        point.setX(port->second.direction == PortDirection::Output
                       ? items[port->second.owner]->sceneBoundingRect().right()
                       : items[port->second.owner]->sceneBoundingRect().left());
        return point;
      };
      auto startPosition =
               endpointPosition(connectionModel.endpointA, layout.danglingA),
           endPosition =
               endpointPosition(connectionModel.endpointB, layout.danglingB);
      if (!startPosition || !endPosition)
        continue;
      auto start = *startPosition, end = *endPosition;
      const auto &waypoints = layout.waypoints;
      bool connectionSelected =
          selectedConnection_ && *selectedConnection_ == connectionModel.id;
      for (int endpoint = 0; endpoint < 2; ++endpoint) {
        bool dangling = endpoint == 0 ? !connectionModel.endpointA
                                      : !connectionModel.endpointB;
        if (dangling || connectionSelected) {
          auto id = connectionModel.id;
          auto *handle =
              new EndpointItem(dangling, [this, id, endpoint](QPointF p) {
                dropEndpoint(id, endpoint, p);
              });
          handle->setPos(endpoint == 0 ? start : end);
          handle->setData(0, QString::fromStdString(id.value()));
          handle->setData(1, "endpoint");
          scene_->addItem(handle);
        }
      }
      QPainterPath path(start);
      QPointF cursor = start;
      std::vector<QPointF> targets;
      for (const auto &waypoint : waypoints)
        targets.emplace_back(waypoint.x, waypoint.y);
      targets.push_back(end);
      if (waypoints.empty()) {
        const auto middle = (start.x() + end.x()) / 2;
        path.lineTo(middle, start.y());
        path.lineTo(middle, end.y());
      } else {
        for (const auto &target : targets) {
          path.lineTo(target.x(), cursor.y());
          path.lineTo(target);
          cursor = target;
        }
      }
      path.lineTo(end);
      railBounds[netId] = railBounds[netId].isNull()
                              ? path.boundingRect()
                              : railBounds[netId].united(path.boundingRect());
      auto connectionId = connectionModel.id;
      auto *connection = new ConnectionItem(
          path,
          [this, connectionId](QPointF point) {
            addWaypoint(connectionId, point.x(), point.y());
          },
          [this, netId, connectionId](bool rail) {
            if (rail) {
              selectedRail_ = netId;
              selectedConnection_.reset();
            } else {
              selectedConnection_ = connectionId;
              selectedRail_.reset();
            }
            QTimer::singleShot(0, this, [this] { refreshScene(); });
          });
      connection->setPen(QPen(railSelected ? Qt::darkMagenta : Qt::darkBlue,
                              railSelected ? 5 : 3));
      connection->setData(0,
                          QString::fromStdString(connectionModel.id.value()));
      connection->setData(1, "connection");
      connection->setData(3, QString::fromStdString(netId.value()));
      connection->setZValue(-1);
      scene_->addItem(connection);
      if (connectionSelected)
        connection->setSelected(true);
      for (int index = 0; index < static_cast<int>(waypoints.size()); ++index) {
        auto *handle = new WaypointItem(
            [this, connectionId, index](QPointF point) {
              moveWaypoint(connectionId, index, point.x(), point.y());
            },
            [this, connectionId, index] {
              deleteWaypoint(connectionId, index);
            });
        handle->setPos(waypoints[index].x, waypoints[index].y);
        handle->setData(0, QString::fromStdString(connectionId.value()));
        handle->setData(1, "waypoint");
        handle->setData(2, index);
        scene_->addItem(handle);
      }
    }
  }
  for (const auto &[railId, rail] : service_.project().schematic.nets())
    if (!rail.name.empty() && railBounds.contains(railId)) {
      auto *label = new RailLabelItem(
          QString::fromStdString(rail.name), [this, railId](QPointF position) {
            updateRailLabelPosition(railId, position.x(), position.y());
          });
      auto layout = service_.project().presentation.rails.find(railId);
      if (layout != service_.project().presentation.rails.end() &&
          layout->second.labelPosition)
        label->setPos(layout->second.labelPosition->x,
                      layout->second.labelPosition->y);
      else
        label->setPos(railBounds.at(railId).center());
      label->setData(0, QString::fromStdString(railId.value()));
      label->setData(1, "rail-label");
      scene_->addItem(label);
    }

  if (selectedId && items.contains(*selectedId)) {
    items[*selectedId]->setSelected(true);
    showComponentInInspector(*selectedId);
  } else if (selectedRail_ &&
             service_.project().schematic.nets().contains(*selectedRail_)) {
    showRailInInspector(*selectedRail_);
  } else {
    clearInspector();
  }
  const auto status = result.status == AnalysisStatus::Incomplete ? "Incomplet"
                      : result.status == AnalysisStatus::Warning  ? "Warning"
                                                                  : "Valide";
  status_->setText(QString("%1 — %2 W — pertes %3 W")
                       .arg(status)
                       .arg(result.totalSourcePower.value)
                       .arg(result.globalLoss.value));
  rebuildModesPanel();
  rebuildScenariosPanel();
  rebuildTimeline();
  rebuildProfilesPanel();
  rebuildContainersPanel();
  if (powerAnalysisWindow_ && powerAnalysisWindow_->isVisible())
    powerAnalysisWindow_->refresh();
}

void MainWindow::updateInspectorFromSelection() {
  const auto selected = scene_->selectedItems();
  for (auto *item : selected)
    if (item->data(1).toString() == "rail-label") {
      selectedRail_ = RailId{item->data(0).toString().toStdString()};
      showRailInInspector(*selectedRail_);
      return;
    }
  for (auto *item : selected)
    if (item->data(1).toString() == "connection") {
      selectedConnection_ =
          ConnectionId{item->data(0).toString().toStdString()};
      showConnectionInInspector(*selectedConnection_);
      return;
    }
  for (auto *item : selected)
    if (item->data(1).toString() == "container") {
      activeContainer_ = ContainerId{item->data(0).toString().toStdString()};
      rebuildContainersPanel();
      clearInspector();
      return;
    }
  if (selected.size() != 1 ||
      selected.front()->data(1).toString() != "component") {
    clearInspector();
    return;
  }
  showComponentInInspector(
      ComponentId{selected.front()->data(0).toString().toStdString()});
}

void MainWindow::showComponentInInspector(const ComponentId &id) {
  const auto component = service_.project().schematic.components().find(id);
  if (component == service_.project().schematic.components().end()) {
    clearInspector();
    return;
  }
  inspectedRail_.reset();
  inspectedComponent_ = id;
  const auto &value = component->second;
  inspectorTitle_->setText(componentTypeName(value.spec));
  nameEdit_->setText(QString::fromStdString(value.name));
  const bool contextualEnabled =
      activeMode_ ? service_.project().modes.at(*activeMode_).states.at(id)
                  : value.enabled;
  enabledEdit_->setText(activeMode_ ? "Actif dans ce mode"
                                    : "Actif par défaut");
  enabledEdit_->setChecked(contextualEnabled);
  primaryEdit_->setRange(-1.0e9, 1.0e9);
  secondaryEdit_->setRange(-1.0e9, 1.0e9);
  secondaryLabel_->show();
  secondaryEdit_->show();
  efficiencyTable_->hide();
  lawLabel_->hide();
  lawExpression_->hide();
  addEfficiencyPointButton_->hide();
  removeEfficiencyPointButton_->hide();
  inspectorHint_->clear();
  std::visit(
      [&](const auto &spec) {
        using T = std::decay_t<decltype(spec)>;
        if constexpr (std::is_same_v<T, SourceSpec>) {
          primaryLabel_->setText("Tension de sortie (V)");
          primaryEdit_->setValue(spec.outputVoltage.value);
          secondaryLabel_->hide();
          secondaryEdit_->hide();
        } else if constexpr (std::is_same_v<T, ConstantPowerLoadSpec>) {
          primaryLabel_->setText("Puissance demandée (W)");
          primaryEdit_->setRange(0, 1.0e9);
          primaryEdit_->setValue(spec.requestedPower.value);
          secondaryLabel_->hide();
          secondaryEdit_->hide();
        } else if constexpr (std::is_same_v<T, LinearConverterSpec>) {
          primaryLabel_->setText("Tension de sortie (V)");
          primaryEdit_->setValue(spec.outputVoltage.value);
          secondaryLabel_->hide();
          secondaryEdit_->hide();
        } else if constexpr (std::is_same_v<T, DcDcConverterSpec>) {
          primaryLabel_->setText("Tension de sortie (V)");
          primaryEdit_->setValue(spec.outputVoltage.value);
          secondaryLabel_->hide();
          secondaryEdit_->hide();
          efficiencyTable_->setRowCount(0);
          for (const auto &point : spec.curve) {
            const int row = efficiencyTable_->rowCount();
            efficiencyTable_->insertRow(row);
            efficiencyTable_->setItem(row, 0,
                                      new QTableWidgetItem(QString::number(
                                          point.outputPower.value, 'g', 12)));
            efficiencyTable_->setItem(
                row, 1,
                new QTableWidgetItem(
                    QString::number(point.efficiency.value * 100.0, 'g', 12)));
          }
          efficiencyTable_->show();
          addEfficiencyPointButton_->show();
          removeEfficiencyPointButton_->show();
        } else {
          primaryLabel_->setText("Tension de sortie (V)");
          primaryEdit_->setValue(spec.outputVoltage.value);
          secondaryLabel_->hide();
          secondaryEdit_->hide();
          lawExpression_->setText(QString::fromStdString(spec.expression));
          lawLabel_->show();
          lawExpression_->show();
          inspectorHint_->setText(
              "Expression sûre : Pout, nombres avec point décimal, +, -, *, / "
              "et parenthèses.");
        }
      },
      value.spec);
  nameEdit_->setEnabled(true);
  enabledEdit_->setEnabled(true);
  enabledEdit_->show();
  primaryLabel_->show();
  primaryEdit_->show();
  primaryEdit_->setEnabled(true);
  secondaryEdit_->setEnabled(true);
  applyButton_->setEnabled(true);
}

void MainWindow::showRailInInspector(const RailId &id) {
  const auto found = service_.project().schematic.nets().find(id);
  if (found == service_.project().schematic.nets().end()) {
    clearInspector();
    return;
  }
  inspectedComponent_.reset();
  inspectedRail_ = id;
  inspectorTitle_->setText("RAIL");
  nameEdit_->setText(QString::fromStdString(found->second.name));
  nameEdit_->setEnabled(true);
  enabledEdit_->hide();
  primaryLabel_->hide();
  primaryEdit_->hide();
  secondaryLabel_->hide();
  secondaryEdit_->hide();
  efficiencyTable_->hide();
  lawLabel_->hide();
  lawExpression_->hide();
  addEfficiencyPointButton_->hide();
  removeEfficiencyPointButton_->hide();
  applyButton_->setEnabled(true);
  QString producer = "Aucune";
  for (const auto &connection : found->second.connections)
    for (const auto endpoint : {connection.endpointA, connection.endpointB})
      if (endpoint) {
        const auto &port = service_.project().schematic.ports().at(*endpoint);
        if (port.direction == PortDirection::Output)
          producer = QString::fromStdString(
              service_.project().schematic.components().at(port.owner).name);
      }
  QString values;
  if (latestAnalysis_)
    if (const auto result = latestAnalysis_->rails.find(id);
        result != latestAnalysis_->rails.end())
      values = QString("\nPuissance : %1 W\nCourant : %2 A")
                   .arg(result->second.power.value, 0, 'g', 8)
                   .arg(result->second.current.value, 0, 'g', 8);
  inspectorHint_->setText(
      QString("Identifiant : %1\nConnexions : %2\nSortie productrice : %3%4")
          .arg(QString::fromStdString(id.value()))
          .arg(found->second.connections.size())
          .arg(producer, values));
}

void MainWindow::showConnectionInInspector(const ConnectionId &id) {
  const Net *rail = nullptr;
  const Connection *found = nullptr;
  for (const auto &[railId, candidate] : service_.project().schematic.nets()) {
    (void)railId;
    for (const auto &connection : candidate.connections)
      if (connection.id == id) {
        rail = &candidate;
        found = &connection;
        break;
      }
    if (found)
      break;
  }
  if (!found || !rail) {
    clearInspector();
    return;
  }
  inspectedComponent_.reset();
  inspectedRail_.reset();
  inspectorTitle_->setText("CONNEXION");
  nameEdit_->setText(
      QString::fromStdString(connectionDisplayName(service_.project(), id)));
  nameEdit_->setEnabled(false);
  enabledEdit_->hide();
  primaryLabel_->hide();
  primaryEdit_->hide();
  secondaryLabel_->hide();
  secondaryEdit_->hide();
  efficiencyTable_->hide();
  lawLabel_->hide();
  lawExpression_->hide();
  addEfficiencyPointButton_->hide();
  removeEfficiencyPointButton_->hide();
  applyButton_->setEnabled(false);
  auto endpointName = [&](const std::optional<PortId> &endpoint) {
    if (!endpoint)
      return QString("Pendante");
    const auto &port = service_.project().schematic.ports().at(*endpoint);
    const auto &component =
        service_.project().schematic.components().at(port.owner);
    return QString("%1 (%2)").arg(
        QString::fromStdString(component.name),
        port.direction == PortDirection::Output ? "sortie" : "entrée");
  };
  QString resultText = "Indisponible";
  if (latestAnalysis_)
    if (const auto result = latestAnalysis_->connections.find(id);
        result != latestAnalysis_->connections.end()) {
      const auto state =
          result->second.state == EntityState::Powered     ? "Alimentée"
          : result->second.state == EntityState::Off       ? "Off"
          : result->second.state == EntityState::Unpowered ? "Non alimentée"
                                                           : "Erreur";
      resultText = QString("%1\nPuissance : %2 W\nCourant : %3 A")
                       .arg(state)
                       .arg(result->second.power.value, 0, 'g', 8)
                       .arg(result->second.current.value, 0, 'g', 8);
    }
  inspectorHint_->setText(QString("Identifiant : %1\nRail : %2\nExtrémité A : "
                                  "%3\nExtrémité B : %4\nÉtat : %5")
                              .arg(QString::fromStdString(id.value()),
                                   QString::fromStdString(rail->name),
                                   endpointName(found->endpointA),
                                   endpointName(found->endpointB), resultText));
}

void MainWindow::updateRailLabelPosition(const RailId &id, double x, double y) {
  const auto result = service_.setRailLabelPosition(id, {x, y});
  if (!result.accepted)
    QMessageBox::warning(this, "Rail", firstDiagnostic(result));
  QTimer::singleShot(0, this, [this] { refreshScene(); });
}

void MainWindow::clearInspector() {
  inspectedComponent_.reset();
  inspectedRail_.reset();
  inspectorTitle_->setText("Aucun composant sélectionné");
  nameEdit_->clear();
  enabledEdit_->setChecked(false);
  enabledEdit_->setText(activeMode_ ? "Actif dans ce mode"
                                    : "Actif par défaut");
  enabledEdit_->show();
  primaryLabel_->show();
  primaryEdit_->show();
  primaryLabel_->setText("Paramètre");
  primaryEdit_->setValue(0);
  secondaryLabel_->hide();
  secondaryEdit_->hide();
  efficiencyTable_->hide();
  lawLabel_->hide();
  lawExpression_->hide();
  addEfficiencyPointButton_->hide();
  removeEfficiencyPointButton_->hide();
  inspectorHint_->clear();
  nameEdit_->setEnabled(false);
  enabledEdit_->setEnabled(false);
  primaryEdit_->setEnabled(false);
  applyButton_->setEnabled(false);
}

void MainWindow::applyInspector() {
  if (inspectedRail_) {
    const auto result =
        service_.renameRail(*inspectedRail_, nameEdit_->text().toStdString());
    if (!result.accepted)
      QMessageBox::warning(this, "Rail", firstDiagnostic(result));
    refreshScene();
    return;
  }
  if (!inspectedComponent_)
    return;
  const auto found =
      service_.project().schematic.components().find(*inspectedComponent_);
  if (found == service_.project().schematic.components().end())
    return;
  auto component = found->second;
  component.name = nameEdit_->text().toStdString();
  if (!activeMode_)
    component.enabled = enabledEdit_->isChecked();
  std::visit(
      [&](auto &spec) {
        using T = std::decay_t<decltype(spec)>;
        if constexpr (std::is_same_v<T, ConstantPowerLoadSpec>) {
          spec.requestedPower = {primaryEdit_->value()};
        } else {
          spec.outputVoltage = {primaryEdit_->value()};
          if constexpr (std::is_same_v<T, DcDcConverterSpec>) {
            spec.curve.clear();
            for (int row = 0; row < efficiencyTable_->rowCount(); ++row) {
              bool powerOk = false, efficiencyOk = false;
              const double power =
                  efficiencyTable_->item(row, 0)
                      ? efficiencyTable_->item(row, 0)->text().toDouble(
                            &powerOk)
                      : 0;
              const double efficiency =
                  efficiencyTable_->item(row, 1)
                      ? efficiencyTable_->item(row, 1)->text().toDouble(
                            &efficiencyOk)
                      : 0;
              if (!powerOk || !efficiencyOk) {
                spec.curve.clear();
                break;
              }
              spec.curve.push_back({{power}, {efficiency / 100.0}});
            }
            std::ranges::sort(spec.curve, {}, [](const auto &point) {
              return point.outputPower.value;
            });
          } else if constexpr (std::is_same_v<T, CustomLawComponentSpec>) {
            spec.expression = lawExpression_->text().toStdString();
          }
        }
      },
      component.spec);
  const auto result = service_.updateComponent(
      std::move(component), activeMode_, enabledEdit_->isChecked());
  if (!result.accepted) {
    QMessageBox::warning(this, "Propriétés", firstDiagnostic(result));
    return;
  }
  refreshScene();
}

void MainWindow::rebuildModesPanel() {
  const QSignalBlocker selectorBlocker(modeSelector_);
  const QSignalBlocker tableBlocker(modeTable_);
  modeSelector_->clear();
  modeSelector_->addItem("État nominal", QString{});
  int selectedIndex = 0;
  for (const auto &[id, mode] : service_.project().modes) {
    modeSelector_->addItem(QString::fromStdString(mode.name),
                           QString::fromStdString(id.value()));
    if (activeMode_ && id == *activeMode_)
      selectedIndex = modeSelector_->count() - 1;
  }
  modeSelector_->setCurrentIndex(selectedIndex);
  renameModeButton_->setEnabled(activeMode_.has_value());
  deleteModeButton_->setEnabled(activeMode_.has_value());

  modeTable_->setRowCount(0);
  for (const auto &[id, component] :
       service_.project().schematic.components()) {
    const auto row = modeTable_->rowCount();
    modeTable_->insertRow(row);
    auto *name = new QTableWidgetItem(
        QString("%1 — %2").arg(QString::fromStdString(component.name),
                               componentTypeName(component.spec)));
    name->setFlags(name->flags() & ~Qt::ItemIsEditable);
    auto *state = new QTableWidgetItem;
    state->setFlags((state->flags() | Qt::ItemIsUserCheckable) &
                    ~Qt::ItemIsEditable);
    state->setData(Qt::UserRole, QString::fromStdString(id.value()));
    const bool enabled =
        activeMode_ ? service_.project().modes.at(*activeMode_).states.at(id)
                    : component.enabled;
    state->setCheckState(enabled ? Qt::Checked : Qt::Unchecked);
    modeTable_->setItem(row, 0, name);
    modeTable_->setItem(row, 1, state);
  }
}

void MainWindow::selectMode(int index) {
  if (index < 0)
    return;
  const auto id = modeSelector_->itemData(index).toString();
  activeMode_ = id.isEmpty() ? std::optional<ModeId>{}
                             : std::optional<ModeId>{ModeId{id.toStdString()}};
  refreshScene();
}

void MainWindow::createMode() {
  bool accepted = false;
  const auto name =
      QInputDialog::getText(this, "Nouveau mode", "Nom", QLineEdit::Normal,
                            "Nouveau mode", &accepted);
  if (!accepted)
    return;
  const auto id = newId<ModeTag>();
  const auto result = service_.createMode(id, name.toStdString(), activeMode_);
  if (!result.accepted) {
    QMessageBox::warning(this, "Modes", firstDiagnostic(result));
    return;
  }
  activeMode_ = id;
  refreshScene();
}

void MainWindow::renameMode() {
  if (!activeMode_)
    return;
  const auto &current = service_.project().modes.at(*activeMode_);
  bool accepted = false;
  const auto name =
      QInputDialog::getText(this, "Renommer le mode", "Nom", QLineEdit::Normal,
                            QString::fromStdString(current.name), &accepted);
  if (!accepted)
    return;
  const auto result = service_.renameMode(*activeMode_, name.toStdString());
  if (!result.accepted)
    QMessageBox::warning(this, "Modes", firstDiagnostic(result));
  refreshScene();
}

void MainWindow::deleteMode() {
  if (!activeMode_)
    return;
  const auto id = *activeMode_;
  auto result = service_.deleteMode(id, false);
  if (!result.accepted && !result.diagnostics.empty() &&
      result.diagnostics.front().code == "mode.referenced") {
    const auto answer = QMessageBox::warning(
        this, "Supprimer le mode",
        "Ce mode est utilisé par un ou plusieurs scénarios. Supprimer "
        "également ces scénarios ?",
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
    if (answer != QMessageBox::Yes)
      return;
    result = service_.deleteMode(id, true);
  }
  if (!result.accepted) {
    QMessageBox::warning(this, "Modes", firstDiagnostic(result));
    return;
  }
  activeMode_.reset();
  refreshScene();
}

void MainWindow::toggleComponent(const ComponentId &id) {
  const auto &component = service_.project().schematic.components().at(id);
  const bool current =
      activeMode_ ? service_.project().modes.at(*activeMode_).states.at(id)
                  : component.enabled;
  const auto result = service_.setComponentEnabled(id, !current, activeMode_);
  if (!result.accepted)
    QMessageBox::warning(this, "Modes", firstDiagnostic(result));
  refreshScene();
}

void MainWindow::rebuildScenariosPanel() {
  const QSignalBlocker selectorBlocker(scenarioSelector_);
  const QSignalBlocker marginBlocker(scenarioMargin_);
  scenarioSelector_->clear();
  int selectedIndex = -1;
  for (const auto &[id, scenario] : service_.project().scenarios) {
    scenarioSelector_->addItem(QString::fromStdString(scenario.name),
                               QString::fromStdString(id.value()));
    if (activeScenario_ && id == *activeScenario_)
      selectedIndex = scenarioSelector_->count() - 1;
  }
  if (selectedIndex < 0)
    activeScenario_.reset();
  scenarioSelector_->setCurrentIndex(selectedIndex);
  const bool enabled = activeScenario_.has_value();
  renameScenarioButton_->setEnabled(enabled);
  deleteScenarioButton_->setEnabled(enabled);
  scenarioMargin_->setEnabled(enabled);
  scenarioTable_->setEnabled(enabled);
  scenarioTable_->setRowCount(0);
  if (!enabled) {
    scenarioResult_->setText(
        "Créez un scénario pour construire une chronologie.");
    return;
  }
  const auto &scenario = service_.project().scenarios.at(*activeScenario_);
  scenarioMargin_->setValue(scenario.marginFactor);
  for (std::size_t index = 0; index < scenario.timeline.size(); ++index) {
    const auto row = scenarioTable_->rowCount();
    scenarioTable_->insertRow(row);
    if (const auto *block =
            std::get_if<TimelineRepeatBlock>(&scenario.timeline[index])) {
      auto *label = new QTableWidgetItem(
          QString("Bloc répété — %1 segment(s)").arg(block->segments.size()));
      label->setFlags(label->flags() & ~Qt::ItemIsEditable);
      label->setBackground(QColor("#e8def8"));
      scenarioTable_->setItem(row, 0, label);
      auto *repetitions = new QSpinBox(scenarioTable_);
      repetitions->setRange(1, 1000000);
      repetitions->setPrefix("× ");
      repetitions->setValue(static_cast<int>(block->repetitions));
      scenarioTable_->setCellWidget(row, 1, repetitions);
      const auto scenarioId = *activeScenario_;
      connect(repetitions, &QSpinBox::editingFinished, this,
              [this, scenarioId, index, repetitions] {
                const auto result = service_.setScenarioRepeatCount(
                    scenarioId, index,
                    static_cast<std::size_t>(repetitions->value()));
                if (!result.accepted)
                  QMessageBox::warning(this, "Scénarios",
                                       firstDiagnostic(result));
                refreshScene();
              });
      continue;
    }
    const auto &segment = std::get<TimelineSegment>(scenario.timeline[index]);
    auto *mode = new QComboBox(scenarioTable_);
    int current = 0;
    for (const auto &[modeId, value] : service_.project().modes) {
      mode->addItem(QString::fromStdString(value.name),
                    QString::fromStdString(modeId.value()));
      if (modeId == segment.mode)
        current = mode->count() - 1;
    }
    mode->setCurrentIndex(current);
    auto *duration = new QDoubleSpinBox(scenarioTable_);
    duration->setRange(0.001, 1.0e12);
    duration->setDecimals(3);
    duration->setValue(segment.duration.value);
    scenarioTable_->setCellWidget(row, 0, mode);
    scenarioTable_->setCellWidget(row, 1, duration);
    const auto scenarioId = *activeScenario_;
    connect(mode, &QComboBox::currentIndexChanged, this,
            [this, scenarioId, index, mode, duration](int) {
              auto id = ModeId{mode->currentData().toString().toStdString()};
              auto result = service_.updateScenarioSegment(
                  scenarioId, index, id, {duration->value()});
              if (!result.accepted)
                QMessageBox::warning(this, "Scénarios",
                                     firstDiagnostic(result));
              QTimer::singleShot(0, this, [this] { refreshScene(); });
            });
    connect(duration, &QDoubleSpinBox::editingFinished, this,
            [this, scenarioId, index, mode, duration] {
              auto id = ModeId{mode->currentData().toString().toStdString()};
              auto result = service_.updateScenarioSegment(
                  scenarioId, index, id, {duration->value()});
              if (!result.accepted)
                QMessageBox::warning(this, "Scénarios",
                                     firstDiagnostic(result));
              QTimer::singleShot(0, this, [this] { refreshScene(); });
            });
  }
  const auto &results = latestScenarioResults_;
  auto result = std::ranges::find_if(results, [&](const auto &value) {
    return value.scenario == *activeScenario_;
  });
  if (result == results.end())
    scenarioResult_->clear();
  else
    scenarioResult_->setText(
        QString("Énergie nominale : %1 J\nAvec marge : %2 J\nStatut : %3")
            .arg(result->nominalEnergyJ, 0, 'g', 8)
            .arg(result->marginEnergyJ, 0, 'g', 8)
            .arg(result->status == AnalysisStatus::Incomplete ? "Incomplet"
                 : result->status == AnalysisStatus::Warning  ? "Warning"
                                                              : "Valide"));
}

void MainWindow::rebuildTimeline() {
  timelineScene_->clear();
  if (!activeScenario_ ||
      !service_.project().scenarios.contains(*activeScenario_)) {
    timelineScene_->addText("Aucun scénario sélectionné");
    timelineScene_->setSceneRect(0, 0, 320, 75);
    return;
  }
  const auto &scenario = service_.project().scenarios.at(*activeScenario_);
  const auto expanded = expandedTimeline(scenario);
  double total = 0;
  for (const auto &segment : expanded)
    total += segment.duration.value;
  const double scale = total > 0 ? std::max(1.0, 700.0 / total) : 1.0;
  const auto &scenarioResults = latestScenarioResults_;
  const auto calculated =
      std::ranges::find_if(scenarioResults, [&](const auto &value) {
        return value.scenario == *activeScenario_;
      });
  double x = 0;
  std::size_t index = 0;
  for (const auto &segment : expanded) {
    const auto mode = service_.project().modes.find(segment.mode);
    const QString modeName = mode == service_.project().modes.end()
                                 ? "Mode absent"
                                 : QString::fromStdString(mode->second.name);
    ScenarioSegmentResult result;
    result.mode = segment.mode;
    result.duration = segment.duration;
    result.analysis.status = AnalysisStatus::Incomplete;
    if (calculated != scenarioResults.end() &&
        index < calculated->segments.size())
      result = calculated->segments[index];
    const double width = std::max(70.0, segment.duration.value * scale);
    QColor color("#b7cfea");
    if (result.analysis.status == AnalysisStatus::Incomplete)
      color = QColor("#ef9a9a");
    else if (result.analysis.status == AnalysisStatus::Warning)
      color = QColor("#ffe082");
    const QString status =
        result.analysis.status == AnalysisStatus::Incomplete ? "⛔ Incomplet"
        : result.analysis.status == AnalysisStatus::Warning  ? "⚠ Warning"
                                                             : "Valide";
    const QString tooltip =
        QString("%1\nDurée : %2 s\nPuissance système : %3 W\nÉnergie : %4 "
                "J\nStatut : %5")
            .arg(modeName)
            .arg(segment.duration.value, 0, 'g', 8)
            .arg(result.analysis.totalSourcePower.value, 0, 'g', 8)
            .arg(result.energyJ, 0, 'g', 8)
            .arg(status);
    auto *block = timelineScene_->addRect(
        x, 5, width, 55,
        QPen(result.analysis.status == AnalysisStatus::Incomplete ? Qt::red
             : result.analysis.status == AnalysisStatus::Warning
                 ? Qt::darkYellow
                 : Qt::darkBlue),
        QBrush(color));
    block->setToolTip(tooltip);
    auto *text =
        timelineScene_->addText(QString("%1\n%2 s — %3")
                                    .arg(modeName)
                                    .arg(segment.duration.value, 0, 'g', 6)
                                    .arg(status));
    text->setTextWidth(width - 8);
    text->setPos(x + 4, 8);
    text->setAcceptedMouseButtons(Qt::NoButton);
    x += width;
    ++index;
  }
  timelineScene_->setSceneRect(0, 0, std::max(x, 320.0), 70);
}

void MainWindow::openPowerAnalysis() {
  if (!powerAnalysisWindow_)
    powerAnalysisWindow_ = new PowerAnalysisWindow(service_, this);
  powerAnalysisWindow_->refresh(activeScenario_, activeProfile_);
  powerAnalysisWindow_->show();
  powerAnalysisWindow_->raise();
  powerAnalysisWindow_->activateWindow();
}

void MainWindow::selectScenario(int index) {
  if (index < 0) {
    activeScenario_.reset();
    rebuildScenariosPanel();
    rebuildTimeline();
    return;
  }
  activeScenario_ =
      ScenarioId{scenarioSelector_->itemData(index).toString().toStdString()};
  rebuildScenariosPanel();
  rebuildTimeline();
}

void MainWindow::createScenario() {
  bool accepted = false;
  auto name =
      QInputDialog::getText(this, "Nouveau scénario", "Nom", QLineEdit::Normal,
                            "Nouveau scénario", &accepted);
  if (!accepted)
    return;
  auto id = newId<ScenarioTag>();
  auto result = service_.createScenario(id, name.toStdString());
  if (!result.accepted) {
    QMessageBox::warning(this, "Scénarios", firstDiagnostic(result));
    return;
  }
  activeScenario_ = id;
  refreshScene();
}

void MainWindow::renameScenario() {
  if (!activeScenario_)
    return;
  bool accepted = false;
  auto name = QInputDialog::getText(
      this, "Renommer le scénario", "Nom", QLineEdit::Normal,
      QString::fromStdString(
          service_.project().scenarios.at(*activeScenario_).name),
      &accepted);
  if (!accepted)
    return;
  auto result = service_.renameScenario(*activeScenario_, name.toStdString());
  if (!result.accepted)
    QMessageBox::warning(this, "Scénarios", firstDiagnostic(result));
  refreshScene();
}

void MainWindow::deleteScenario() {
  if (!activeScenario_)
    return;
  if (QMessageBox::question(this, "Supprimer le scénario",
                            "Supprimer ce scénario et sa chronologie ?") !=
      QMessageBox::Yes)
    return;
  auto result = service_.deleteScenario(*activeScenario_);
  if (!result.accepted)
    QMessageBox::warning(this, "Scénarios", firstDiagnostic(result));
  else
    activeScenario_.reset();
  refreshScene();
}

void MainWindow::addScenarioSegment() {
  if (!activeScenario_ || service_.project().modes.empty()) {
    QMessageBox::information(
        this, "Scénarios",
        "Créez au moins un mode avant d'ajouter un segment.");
    return;
  }
  QStringList names;
  std::vector<ModeId> ids;
  for (const auto &[id, mode] : service_.project().modes) {
    ids.push_back(id);
    names.push_back(QString::fromStdString(mode.name));
  }
  bool accepted = false;
  auto name = QInputDialog::getItem(this, "Ajouter un segment", "Mode", names,
                                    0, false, &accepted);
  if (!accepted)
    return;
  auto duration =
      QInputDialog::getDouble(this, "Ajouter un segment", "Durée (s)", 1.0,
                              0.001, 1.0e12, 3, &accepted);
  if (!accepted)
    return;
  auto index = names.indexOf(name);
  auto result = service_.addScenarioSegment(
      *activeScenario_, ids[static_cast<std::size_t>(index)], {duration});
  if (!result.accepted)
    QMessageBox::warning(this, "Scénarios", firstDiagnostic(result));
  refreshScene();
}

void MainWindow::removeScenarioSegment() {
  if (!activeScenario_ || scenarioTable_->currentRow() < 0)
    return;
  auto result = service_.removeScenarioSegment(
      *activeScenario_, static_cast<std::size_t>(scenarioTable_->currentRow()));
  if (!result.accepted)
    QMessageBox::warning(this, "Scénarios", firstDiagnostic(result));
  refreshScene();
}

void MainWindow::moveScenarioSegment(int offset) {
  if (!activeScenario_ || scenarioTable_->currentRow() < 0)
    return;
  const auto from = scenarioTable_->currentRow();
  const auto to = from + offset;
  if (to < 0 || to >= scenarioTable_->rowCount())
    return;
  auto result = service_.moveScenarioSegment(*activeScenario_,
                                             static_cast<std::size_t>(from),
                                             static_cast<std::size_t>(to));
  if (!result.accepted)
    QMessageBox::warning(this, "Scénarios", firstDiagnostic(result));
  refreshScene();
  scenarioTable_->selectRow(to);
}

void MainWindow::createScenarioRepeatBlock() {
  if (!activeScenario_)
    return;
  auto rows = scenarioTable_->selectionModel()->selectedRows();
  if (rows.empty())
    return;
  std::ranges::sort(rows, {},
                    [](const QModelIndex &index) { return index.row(); });
  const int first = rows.front().row();
  const int last = rows.back().row();
  if (last - first + 1 != rows.size()) {
    QMessageBox::warning(this, "Scénarios",
                         "Sélectionnez des segments consécutifs.");
    return;
  }
  const auto &timeline =
      service_.project().scenarios.at(*activeScenario_).timeline;
  for (int row = first; row <= last; ++row)
    if (!std::holds_alternative<TimelineSegment>(timeline[row])) {
      QMessageBox::warning(
          this, "Scénarios",
          "Un bloc répété ne peut contenir un autre bloc répété.");
      return;
    }
  bool accepted = false;
  const int repetitions = QInputDialog::getInt(this, "Créer un bloc répété",
                                               "Nombre de répétitions", 2, 1,
                                               1000000, 1, &accepted);
  if (!accepted)
    return;
  const auto result = service_.createScenarioRepeatBlock(
      *activeScenario_, static_cast<std::size_t>(first),
      static_cast<std::size_t>(rows.size()),
      static_cast<std::size_t>(repetitions));
  if (!result.accepted)
    QMessageBox::warning(this, "Scénarios", firstDiagnostic(result));
  refreshScene();
}

void MainWindow::dissolveScenarioRepeatBlock() {
  if (!activeScenario_ || scenarioTable_->currentRow() < 0)
    return;
  const auto result = service_.dissolveScenarioRepeatBlock(
      *activeScenario_, static_cast<std::size_t>(scenarioTable_->currentRow()));
  if (!result.accepted)
    QMessageBox::warning(this, "Scénarios", firstDiagnostic(result));
  refreshScene();
}

void MainWindow::rebuildProfilesPanel() {
  const QSignalBlocker selectorBlocker(profileSelector_);
  const QSignalBlocker tableBlocker(profileTable_);
  const QSignalBlocker containerTableBlocker(containerProfileTable_);
  const QSignalBlocker enabledBlocker(globalLossEnabled_);
  const QSignalBlocker limitBlocker(globalLossLimit_);
  profileSelector_->clear();
  profileSelector_->addItem("Sans profil", QString{});
  int selected = 0;
  for (const auto &[id, profile] : service_.project().profiles) {
    profileSelector_->addItem(QString::fromStdString(profile.name),
                              QString::fromStdString(id.value()));
    if (activeProfile_ && id == *activeProfile_)
      selected = profileSelector_->count() - 1;
  }
  if (selected == 0)
    activeProfile_.reset();
  profileSelector_->setCurrentIndex(selected);
  const bool enabled = activeProfile_.has_value();
  renameProfileButton_->setEnabled(enabled);
  deleteProfileButton_->setEnabled(enabled);
  globalLossEnabled_->setEnabled(enabled);
  globalLossLimit_->setEnabled(enabled);
  profileTable_->setEnabled(enabled);
  containerProfileTable_->setEnabled(enabled);
  profileTable_->setRowCount(0);
  containerProfileTable_->setRowCount(0);
  if (!enabled) {
    globalLossEnabled_->setChecked(false);
    globalLossLimit_->setValue(0);
    return;
  }
  const auto &profile = service_.project().profiles.at(*activeProfile_);
  globalLossEnabled_->setChecked(profile.globalLossMax.has_value());
  globalLossLimit_->setValue(
      profile.globalLossMax ? profile.globalLossMax->value : 0);
  for (const auto &[id, component] :
       service_.project().schematic.components()) {
    auto row = profileTable_->rowCount();
    profileTable_->insertRow(row);
    auto *name = new QTableWidgetItem(QString::fromStdString(component.name));
    name->setData(Qt::UserRole, QString::fromStdString(id.value()));
    name->setFlags(name->flags() & ~Qt::ItemIsEditable);
    profileTable_->setItem(row, 0, name);
    const bool source = std::holds_alternative<SourceSpec>(component.spec);
    auto makeValue = [&](const auto &values, bool applicable) {
      auto *item = new QTableWidgetItem;
      item->setData(Qt::UserRole, QString::fromStdString(id.value()));
      if (values.contains(id))
        item->setText(QString::number(values.at(id).value, 'g', 12));
      if (!applicable)
        item->setFlags(item->flags() & ~Qt::ItemIsEditable),
            item->setBackground(QColor("#eeeeee"));
      return item;
    };
    profileTable_->setItem(row, 1, makeValue(profile.sourceCurrentMax, source));
    profileTable_->setItem(row, 2, makeValue(profile.sourcePowerMax, source));
    profileTable_->setItem(row, 3, makeValue(profile.componentLossMax, true));
  }
  for (const auto &[id, container] :
       service_.project().schematic.containers()) {
    const int row = containerProfileTable_->rowCount();
    containerProfileTable_->insertRow(row);
    auto *name = new QTableWidgetItem(QString::fromStdString(container.name));
    name->setFlags(name->flags() & ~Qt::ItemIsEditable);
    containerProfileTable_->setItem(row, 0, name);
    auto *value = new QTableWidgetItem;
    value->setData(Qt::UserRole, QString::fromStdString(id.value()));
    if (profile.containerLossMax.contains(id))
      value->setText(
          QString::number(profile.containerLossMax.at(id).value, 'g', 12));
    containerProfileTable_->setItem(row, 1, value);
  }
}

void MainWindow::selectProfile(int index) {
  if (index <= 0)
    activeProfile_.reset();
  else
    activeProfile_ =
        ProfileId{profileSelector_->itemData(index).toString().toStdString()};
  refreshScene();
}
void MainWindow::createProfile() {
  bool accepted = false;
  auto name =
      QInputDialog::getText(this, "Nouveau profil", "Nom", QLineEdit::Normal,
                            "Nouveau profil", &accepted);
  if (!accepted)
    return;
  auto id = newId<ProfileTag>();
  auto result = service_.createProfile(id, name.toStdString());
  if (!result.accepted) {
    QMessageBox::warning(this, "Profils", firstDiagnostic(result));
    return;
  }
  activeProfile_ = id;
  refreshScene();
}
void MainWindow::renameProfile() {
  if (!activeProfile_)
    return;
  bool accepted = false;
  auto name = QInputDialog::getText(
      this, "Renommer le profil", "Nom", QLineEdit::Normal,
      QString::fromStdString(
          service_.project().profiles.at(*activeProfile_).name),
      &accepted);
  if (!accepted)
    return;
  auto profile = service_.project().profiles.at(*activeProfile_);
  profile.name = name.toStdString();
  auto result = service_.updateProfile(std::move(profile));
  if (!result.accepted)
    QMessageBox::warning(this, "Profils", firstDiagnostic(result));
  refreshScene();
}
void MainWindow::deleteProfile() {
  if (!activeProfile_)
    return;
  auto result = service_.deleteProfile(*activeProfile_);
  if (!result.accepted)
    QMessageBox::warning(this, "Profils", firstDiagnostic(result));
  else
    activeProfile_.reset();
  refreshScene();
}
void MainWindow::updateProfileThreshold(QTableWidgetItem *item) {
  if (!activeProfile_ || !item || item->column() == 0)
    return;
  bool valid = true;
  const auto text = item->text().trimmed();
  const auto value = text.isEmpty() ? 0.0 : text.toDouble(&valid);
  if (!valid || value < 0) {
    QMessageBox::warning(this, "Profils",
                         "Le seuil doit être vide ou positif.");
    QTimer::singleShot(0, this, [this] { rebuildProfilesPanel(); });
    return;
  }
  auto profile = service_.project().profiles.at(*activeProfile_);
  auto id = ComponentId{item->data(Qt::UserRole).toString().toStdString()};
  auto update = [&](auto &values) {
    if (text.isEmpty())
      values.erase(id);
    else
      values[id] = {value};
  };
  if (item->column() == 1)
    update(profile.sourceCurrentMax);
  else if (item->column() == 2)
    update(profile.sourcePowerMax);
  else
    update(profile.componentLossMax);
  auto result = service_.updateProfile(std::move(profile));
  if (!result.accepted)
    QMessageBox::warning(this, "Profils", firstDiagnostic(result));
  QTimer::singleShot(0, this, [this] { refreshScene(); });
}

void MainWindow::updateContainerProfileThreshold(QTableWidgetItem *item) {
  if (!activeProfile_ || !item || item->column() != 1)
    return;
  bool valid = true;
  const auto text = item->text().trimmed();
  const double value = text.isEmpty() ? 0.0 : text.toDouble(&valid);
  if (!valid || value < 0) {
    QMessageBox::warning(this, "Profils",
                         "Le seuil doit être vide ou positif.");
    QTimer::singleShot(0, this, [this] { rebuildProfilesPanel(); });
    return;
  }
  auto profile = service_.project().profiles.at(*activeProfile_);
  const auto id =
      ContainerId{item->data(Qt::UserRole).toString().toStdString()};
  if (text.isEmpty())
    profile.containerLossMax.erase(id);
  else
    profile.containerLossMax[id] = {value};
  const auto result = service_.updateProfile(std::move(profile));
  if (!result.accepted)
    QMessageBox::warning(this, "Profils", firstDiagnostic(result));
  QTimer::singleShot(0, this, [this] { refreshScene(); });
}

void MainWindow::createContainer() {
  std::vector<ComponentId> members;
  std::vector<ContainerId> children;
  for (auto *item : scene_->selectedItems()) {
    if (item->data(1).toString() == "component")
      members.emplace_back(item->data(0).toString().toStdString());
    else if (item->data(1).toString() == "container")
      children.emplace_back(item->data(0).toString().toStdString());
  }
  if (members.empty() && children.empty()) {
    QMessageBox::information(
        this, "Conteneur",
        "Sélectionnez au moins un composant ou un conteneur.");
    return;
  }
  bool accepted = false;
  auto name = QInputDialog::getText(this, "Nouveau conteneur", "Nom",
                                    QLineEdit::Normal, "Conteneur", &accepted);
  if (!accepted)
    return;
  Container container{
      newId<ContainerTag>(), name.toStdString(), {}, std::move(members)};
  auto id = container.id;
  auto result =
      service_.createContainer(std::move(container), std::move(children));
  if (!result.accepted) {
    QMessageBox::warning(this, "Conteneur", firstDiagnostic(result));
    return;
  }
  activeContainer_ = id;
  refreshScene();
}

void MainWindow::rebuildContainersPanel() {
  const QSignalBlocker selectorBlocker(containerSelector_);
  const QSignalBlocker membersBlocker(containerMembers_);
  const QSignalBlocker enabledBlocker(containerEnabled_);
  containerSelector_->clear();
  containerSelector_->addItem("Aucun", QString{});
  int selected = 0;
  for (const auto &[id, container] :
       service_.project().schematic.containers()) {
    containerSelector_->addItem(QString::fromStdString(container.name),
                                QString::fromStdString(id.value()));
    if (activeContainer_ && id == *activeContainer_)
      selected = containerSelector_->count() - 1;
  }
  if (selected == 0)
    activeContainer_.reset();
  containerSelector_->setCurrentIndex(selected);
  const bool enabled = activeContainer_.has_value();
  containerName_->setEnabled(enabled);
  containerParent_->setEnabled(enabled);
  containerMargin_->setEnabled(enabled);
  containerEnabled_->setEnabled(enabled);
  containerMembers_->setEnabled(enabled);
  deleteContainerButton_->setEnabled(enabled);
  containerMembers_->setRowCount(0);
  containerParent_->clear();
  containerParent_->addItem("Aucun", QString{});
  if (!enabled) {
    containerName_->clear();
    containerMargin_->setValue(0);
    containerEnabled_->setCheckState(Qt::Unchecked);
    containerResult_->clear();
    return;
  }
  const auto &container =
      service_.project().schematic.containers().at(*activeContainer_);
  containerName_->setText(QString::fromStdString(container.name));
  for (const auto &[id, parent] : service_.project().schematic.containers())
    if (id != *activeContainer_)
      containerParent_->addItem(QString::fromStdString(parent.name),
                                QString::fromStdString(id.value()));
  if (container.parent) {
    auto index = containerParent_->findData(
        QString::fromStdString(container.parent->value()));
    if (index >= 0)
      containerParent_->setCurrentIndex(index);
  }
  auto layout =
      service_.project().presentation.containers.find(*activeContainer_);
  containerMargin_->setValue(
      layout == service_.project().presentation.containers.end()
          ? 0
          : layout->second.extraMargin);
  for (const auto &[id, component] :
       service_.project().schematic.components()) {
    auto row = containerMembers_->rowCount();
    containerMembers_->insertRow(row);
    auto *name = new QTableWidgetItem(QString::fromStdString(component.name));
    name->setFlags(name->flags() & ~Qt::ItemIsEditable);
    auto *member = new QTableWidgetItem;
    member->setData(Qt::UserRole, QString::fromStdString(id.value()));
    member->setFlags((member->flags() | Qt::ItemIsUserCheckable) &
                     ~Qt::ItemIsEditable);
    member->setCheckState(std::ranges::find(container.components, id) !=
                                  container.components.end()
                              ? Qt::Checked
                              : Qt::Unchecked);
    containerMembers_->setItem(row, 0, name);
    containerMembers_->setItem(row, 1, member);
  }
  std::vector<ComponentId> descendants;
  std::function<void(ContainerId)> collect = [&](ContainerId current) {
    const auto &value = service_.project().schematic.containers().at(current);
    descendants.insert(descendants.end(), value.components.begin(),
                       value.components.end());
    for (const auto &[childId, child] :
         service_.project().schematic.containers())
      if (child.parent == current)
        collect(childId);
  };
  collect(*activeContainer_);
  int onCount = 0;
  for (auto id : descendants) {
    const auto &component = service_.project().schematic.components().at(id);
    if (activeMode_ ? service_.project().modes.at(*activeMode_).states.at(id)
                    : component.enabled)
      ++onCount;
  }
  containerEnabled_->setCheckState(
      onCount == 0                                      ? Qt::Unchecked
      : onCount == static_cast<int>(descendants.size()) ? Qt::Checked
                                                        : Qt::PartiallyChecked);
  if (latestAnalysis_) {
    const auto values = latestAnalysis_->containers.find(*activeContainer_);
    if (values != latestAnalysis_->containers.end())
      containerResult_->setText(QString("Pin %1 W — Pout %2 W — pertes %3 W")
                                    .arg(values->second.input.value, 0, 'g', 6)
                                    .arg(values->second.output.value, 0, 'g', 6)
                                    .arg(values->second.loss.value, 0, 'g', 6));
  }
}

void MainWindow::selectContainer(int index) {
  if (index <= 0)
    activeContainer_.reset();
  else
    activeContainer_ = ContainerId{
        containerSelector_->itemData(index).toString().toStdString()};
  rebuildContainersPanel();
}

void MainWindow::applyContainer() {
  if (!activeContainer_)
    return;
  auto container =
      service_.project().schematic.containers().at(*activeContainer_);
  container.name = containerName_->text().toStdString();
  auto parent = containerParent_->currentData().toString();
  container.parent =
      parent.isEmpty()
          ? std::optional<ContainerId>{}
          : std::optional<ContainerId>{ContainerId{parent.toStdString()}};
  container.components.clear();
  for (int row = 0; row < containerMembers_->rowCount(); ++row) {
    auto *item = containerMembers_->item(row, 1);
    if (item && item->checkState() == Qt::Checked)
      container.components.emplace_back(
          item->data(Qt::UserRole).toString().toStdString());
  }
  auto result =
      service_.updateContainer(std::move(container), containerMargin_->value());
  if (!result.accepted) {
    QMessageBox::warning(this, "Conteneur", firstDiagnostic(result));
    return;
  }
  refreshScene();
}

void MainWindow::deleteContainer() {
  if (!activeContainer_)
    return;
  auto result = service_.deleteContainer(*activeContainer_);
  if (!result.accepted) {
    QMessageBox::warning(this, "Conteneur", firstDiagnostic(result));
    return;
  }
  activeContainer_.reset();
  refreshScene();
}

void MainWindow::calculate() { refreshScene(); }

void MainWindow::save() {
  if (currentFile_.isEmpty()) {
    currentFile_ = QFileDialog::getSaveFileName(this, "Sauvegarder", {},
                                                "Power Budget (*.pbt.json)");
  }
  if (currentFile_.isEmpty())
    return;
  QString error;
  if (!persistence::JsonProjectStore::save(service_.project(), currentFile_,
                                           &error)) {
    QMessageBox::critical(this, "Sauvegarde", error);
    return;
  }
  persistence::JsonProjectStore::discardAutosave(currentFile_);
  service_.markSaved();
  lastAutosaveSerial_ = service_.changeSerial();
  QSettings{}.setValue("recentProject", currentFile_);
  setWindowTitle("Power Budget Tool V2");
  statusBar()->showMessage("Projet sauvegardé", 3000);
}

void MainWindow::open() {
  autosave();
  const auto file = QFileDialog::getOpenFileName(this, "Ouvrir", {},
                                                 "Power Budget (*.pbt.json)");
  if (file.isEmpty())
    return;
  loadProjectFile(file, true);
}

void MainWindow::autosave() {
  setWindowTitle(
      QString("Power Budget Tool V2%1").arg(service_.isModified() ? " *" : ""));
  if (currentFile_.isEmpty() || !service_.isModified() ||
      lastAutosaveSerial_ == service_.changeSerial())
    return;
  QString error;
  if (persistence::JsonProjectStore::saveAutosave(service_.project(),
                                                  currentFile_, &error)) {
    lastAutosaveSerial_ = service_.changeSerial();
    statusBar()->showMessage("Sauvegarde automatique effectuée", 2000);
  } else
    statusBar()->showMessage("Échec de la sauvegarde automatique : " + error,
                             5000);
}

bool MainWindow::loadProjectFile(const QString &file, bool offerRecovery) {
  QString path = file;
  bool recovered = false;
  if (offerRecovery && persistence::JsonProjectStore::hasAutosave(file)) {
    const auto choice = QMessageBox::question(
        this, "Récupération disponible",
        "Une sauvegarde automatique plus récente ou non validée existe. "
        "Voulez-vous la récupérer ?",
        QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel,
        QMessageBox::Yes);
    if (choice == QMessageBox::Cancel)
      return false;
    if (choice == QMessageBox::Yes) {
      path = persistence::JsonProjectStore::autosavePath(file);
      recovered = true;
    } else
      persistence::JsonProjectStore::discardAutosave(file);
  }
  auto result = persistence::JsonProjectStore::load(path);
  if (!result.project) {
    QMessageBox::critical(this, recovered ? "Récupération" : "Ouverture",
                          result.error);
    return false;
  }
  service_.replaceProject(std::move(*result.project), recovered);
  currentFile_ = file;
  lastAutosaveSerial_ = recovered ? 0 : service_.changeSerial();
  QSettings{}.setValue("recentProject", file);
  inspectedComponent_.reset();
  inspectedRail_.reset();
  selectedConnection_.reset();
  selectedRail_.reset();
  activeMode_.reset();
  activeScenario_.reset();
  activeProfile_.reset();
  activeContainer_.reset();
  refreshScene();
  if (recovered)
    statusBar()->showMessage(
        "Sauvegarde automatique récupérée — sauvegardez pour la valider", 8000);
  return true;
}

void MainWindow::recoverAutosaveAtStartup() {
  const auto file = QSettings{}.value("recentProject").toString();
  if (!file.isEmpty() && persistence::JsonProjectStore::hasAutosave(file))
    loadProjectFile(file, true);
}

void MainWindow::closeEvent(QCloseEvent *event) {
  autosave();
  QMainWindow::closeEvent(event);
}

} // namespace pbt::presentation
