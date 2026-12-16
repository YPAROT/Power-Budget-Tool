// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "presentation/main_window.h"
#include "presentation/component_card_item.h"
#include "presentation/board_view_window.h"
#include "presentation/container_frame_item.h"
#include "presentation/help_window.h"
#include "presentation/navigable_graphics_view.h"
#include "presentation/power_analysis_window.h"
#include "presentation/scenario_editor_window.h"
#include "presentation/schematic_items.h"
#include "presentation/ui_state.h"

#include "domain/display_labels.h"
#include "persistence/project_bundle.h"
#include "persistence/odb_importer.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QSaveFile>
#include <utility>
#include <QGraphicsItem>
#include <QGraphicsPathItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainterPath>
#include <QProgressDialog>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStatusBar>
#include <QStyle>
#include <QStyledItemDelegate>
#include <cmath>
#include <QStringList>
#include <QTableWidget>
#include <QTabBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent>

#include <functional>
#include <map>
#include <set>
#include <type_traits>

namespace pbt::presentation {
namespace {

using namespace domain;

QString firstDiagnostic(const OperationResult &result) {
  return result.diagnostics.empty()
             ? QString("Modification refusée")
             : QString::fromStdString(result.diagnostics.front().message);
}

QString projectNameFromFile(const QString &path) {
  QString name = QFileInfo(path).fileName();
  if (name.endsWith(".pbt", Qt::CaseInsensitive))
    name.chop(QStringLiteral(".pbt").size());
  else
    name = QFileInfo(path).completeBaseName();
  return name.trimmed().isEmpty() ? QStringLiteral("Projet") : name.trimmed();
}

bool isDefaultProjectName(const std::string &name) {
  const auto value = QString::fromStdString(name).trimmed();
  return value.isEmpty() ||
         value.compare("Nouveau projet", Qt::CaseInsensitive) == 0;
}

QString blockSupplySummary(const BlockResult &result) {
  auto text = QString("%1/%2 alimentés").arg(result.poweredComponents)
      .arg(result.totalComponents - result.noConnectComponents);
  if (result.noConnectComponents != 0)
    text += QString(" · %1 NC").arg(result.noConnectComponents);
  return text;
}

using DetailEntity = std::variant<ComponentId, ContainerId, BlockId>;
using DetailRow = std::pair<QTreeWidgetItem *, DetailEntity>;

// Return rows in post-order so callers can aggregate children before parents.
std::vector<DetailRow> appendDetailsHierarchy(QTreeWidget &tree, const Project &project,
                                               const QPalette &palette) {
  const auto &containers = project.schematic.containers();
  const auto &components = project.schematic.components();
  std::set<ComponentId> groupedComponents;
  std::set<ContainerId> ownedContainers;
  for (const auto &[id, container] : containers)
    groupedComponents.insert(container.components.begin(), container.components.end());
  for (const auto &[id, block] : project.blocks) {
    groupedComponents.insert(block.components.begin(), block.components.end());
    ownedContainers.insert(block.containers.begin(), block.containers.end());
  }

  std::vector<DetailRow> rows;
  const auto addComponent = [&](QTreeWidgetItem *parent, const ComponentId &id) {
    auto *item = new QTreeWidgetItem(parent, {QString::fromStdString(components.at(id).name)});
    rows.emplace_back(item, id);
  };

  std::function<void(QTreeWidgetItem *, const BlockId &)> addBlock;
  const auto addContainer = [&](auto &&recurse, QTreeWidgetItem *parent, const ContainerId &id) -> void {
    const auto &container = containers.at(id);
    auto *item = new QTreeWidgetItem(parent, {QString::fromStdString(container.name)});
    item->setIcon(0, themedIcon(":/icons/resources/container.svg", palette));
    for (const auto &component : container.components)
      addComponent(item, component);
    for (const auto &[childId, child] : containers)
      if (child.parent == id)
        recurse(recurse, item, childId);
    for (const auto &block : container.blocks)
      addBlock(item, block);
    rows.emplace_back(item, id);
  };
  addBlock = [&](QTreeWidgetItem *parent, const BlockId &id) {
    const auto &block = project.blocks.at(id);
    auto *item = new QTreeWidgetItem(parent, {QString::fromStdString(block.name)});
    item->setIcon(0, themedIcon(":/icons/resources/block.svg", palette));
    for (const auto &component : block.components)
      addComponent(item, component);
    for (const auto &container : block.containers)
      addContainer(addContainer, item, container);
    for (const auto &[childId, child] : project.blocks)
      if (child.parent == id)
        addBlock(item, childId);
    rows.emplace_back(item, id);
  };

  auto *root = tree.invisibleRootItem();
  for (const auto &[id, block] : project.blocks)
    if (!block.parent)
      addBlock(root, id);
  for (const auto &[id, container] : containers)
    if (!container.parent && !ownedContainers.contains(id))
      addContainer(addContainer, root, id);
  for (const auto &[id, component] : components)
    if (!groupedComponents.contains(id))
      addComponent(root, id);

  return rows;
}

void connectDetailsSearch(QLineEdit *search, QTreeWidget *tree) {
  auto *root = tree->invisibleRootItem();
  QObject::connect(search, &QLineEdit::textChanged, tree, [root](const QString &text) {
    const auto query = text.trimmed();
    const auto filter = [&](auto &&recurse, QTreeWidgetItem *item, bool inherited) -> bool {
      const bool match = inherited || item->text(0).contains(query, Qt::CaseInsensitive);
      bool visible = match;
      for (int i = 0; i < item->childCount(); ++i)
        visible |= recurse(recurse, item->child(i), match);
      item->setHidden(!visible);
      if (visible && !query.isEmpty())
        item->setExpanded(true);
      return visible;
    };
    for (int i = 0; i < root->childCount(); ++i)
      filter(filter, root->child(i), false);
  });
}

class ProfileThresholdDelegate final : public QStyledItemDelegate {
public:
  using QStyledItemDelegate::QStyledItemDelegate;

  QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &option,
                        const QModelIndex &index) const override {
    if (!index.data(Qt::UserRole).toBool())
      return nullptr;
    return QStyledItemDelegate::createEditor(parent, option, index);
  }
};

} // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
  setWindowTitle("Power Budget Tool V2");
  resize(1200, 720);
  service_.bootstrapProject().name = "Nouveau projet";

  scene_ = new QGraphicsScene(this);
  view_ = new NavigableGraphicsView(
      scene_, NavigableGraphicsView::Mode::Diagram, this);
  view_->setObjectName("schematicView");
  view_->viewport()->installEventFilter(this);
  connect(view_, &NavigableGraphicsView::selectionClearRequested, this,
          &MainWindow::clearSchematicSelection);
  connect(view_, &NavigableGraphicsView::placementCancelled, this,
          &MainWindow::cancelObjectPlacement);
  connect(view_, &NavigableGraphicsView::placementRequested, this, [this](QPointF origin) {
    const auto viewport = view_->visibleSceneRect();
    auto place = std::exchange(placeObject_, {});
    cancelObjectPlacement();
    if (!place)
      return;
    const auto result = place({origin.x(), origin.y()});
    if (!result.accepted) {
      QMessageBox::warning(this, "Placement", firstDiagnostic(result));
      return;
    }
    placementSceneExtent_ = placementSceneExtent_.value_or(viewport).united(viewport);
    placementViewCenter_ = viewport.center();
    notifyProjectChanged();
  });
  view_->setRenderHint(QPainter::Antialiasing);
  view_->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(view_, &QWidget::customContextMenuRequested, this,
          [this](const QPoint &position) {
            if (placeObject_)
              return;
            QMenu menu(this);
            auto *target = view_->itemAt(position);
            addBlockPortNoConnectAction(menu, target);
            addRailReferenceActions(menu, target);
            auto *clicked=view_->itemAt(position);while(clicked&&clicked->data(1).toString()!="block")clicked=clicked->parentItem();
            if(clicked&&clicked->data(1).toString()=="block"){
              const BlockId blockId{clicked->data(0).toString().toStdString()};clicked->setSelected(true);
              menu.addAction("Ouvrir le bloc",this,[this,blockId]{openBlockView(blockId);});
              auto*children=menu.addMenu("Descendre vers un sous-bloc");bool hasChild=false;for(const auto&[childId,child]:service_.project().blocks)if(child.parent==blockId){hasChild=true;children->addAction(QString::fromStdString(child.name),this,[this,childId]{openBlockView(childId);});}children->setEnabled(hasChild);menu.addSeparator();
            }
            const auto selected = scene_->selectedItems();
            if (selected.size() == 1 && selected.front()->data(1).toString() == "container")
              menu.addAction("Convertir en bloc hiérarchique", this,
                             [this] { promoteContainerToBlock(); });
            if (activeBlock_ && selectedRail_) {
              menu.addAction("Promouvoir ce rail en entrée", this,
                             [this] { promoteSelectedRailToBlockPort(PortDirection::Input); });
              menu.addAction("Promouvoir ce rail en sortie", this,
                             [this] { promoteSelectedRailToBlockPort(PortDirection::Output); });
              menu.addAction("Retirer le port de ce rail", this,
                             [this] { removeSelectedRailBlockPort(); });
              menu.addAction("Renommer le port de ce rail", this,
                             [this] { renameSelectedRailBlockPort(); });
              menu.addSeparator();
            }
            menu.addAction("Ajuster le schéma à la vue", this,
                           [this] { fitDiagram(); });
            menu.addAction("Zoom 100 %", this,
                           [this] { resetDiagramZoom(); });
            menu.exec(view_->mapToGlobal(position));
          });
  auto *schematicWorkspace = new QWidget(this);
  auto *schematicLayout = new QVBoxLayout(schematicWorkspace);
  schematicLayout->setContentsMargins(0, 0, 0, 0);
  schematicLayout->setSpacing(0);
  schematicTabs_ = new QTabBar(schematicWorkspace);
  schematicTabs_->setObjectName("schematicTabs");
  schematicTabs_->setTabsClosable(true);
  schematicTabs_->setMovable(true);
  const auto rootTab = schematicTabs_->addTab("Projet");
  schematicTabs_->setTabData(rootTab, QString{});
  schematicTabs_->setTabButton(rootTab, QTabBar::RightSide, nullptr);
  schematicLayout->addWidget(schematicTabs_);
  associationBanner_=new QWidget(schematicWorkspace);associationBanner_->setObjectName("boardAssociationBanner");associationBanner_->setStyleSheet("#boardAssociationBanner { background:#fff1c7; border-bottom:1px solid #d18a00; padding:6px; }");auto*associationLayout=new QHBoxLayout(associationBanner_);associationLayout->setContentsMargins(10,5,10,5);associationLabel_=new QLabel(associationBanner_);associationLabel_->setWordWrap(true);associationValidateButton_=new QPushButton("Valider",associationBanner_);auto*associationCancel=new QPushButton("Annuler",associationBanner_);associationLayout->addWidget(associationLabel_,1);associationLayout->addWidget(associationValidateButton_);associationLayout->addWidget(associationCancel);associationBanner_->hide();associationValidateButton_->setEnabled(false);schematicLayout->addWidget(associationBanner_);connect(associationValidateButton_,&QPushButton::clicked,this,[this]{finishBoardAssociation(true);});connect(associationCancel,&QPushButton::clicked,this,[this]{finishBoardAssociation(false);});
  schematicLayout->addWidget(view_, 1);
  setCentralWidget(schematicWorkspace);
  connect(schematicTabs_, &QTabBar::currentChanged, this, [this](int index) {
    if (index < 0) return;
    const auto id = schematicTabs_->tabData(index).toString();
    if (placeObject_)
      cancelObjectPlacement();
    placementSceneExtent_.reset();
    placementViewCenter_.reset();
    scene_->setSceneRect(QRectF{});
    if (std::exchange(pendingRailReference_, std::nullopt))
      statusBar()->clearMessage();
    activeBlock_ = id.isEmpty() ? std::nullopt
                                : std::optional<BlockId>{BlockId{id.toStdString()}};
    refreshScene();
  });
  connect(schematicTabs_, &QTabBar::tabCloseRequested, this,
          [this](int index) { closeBlockView(index); });
  connect(scene_, &QGraphicsScene::selectionChanged, this,
          [this] { updateInspectorFromSelection(); });

  status_ = new QLabel(this);
  status_->setObjectName("calculationStatus");
  statusBar()->addWidget(status_);
  zoomStatus_ = new QLabel("Zoom 100 %", this);
  statusBar()->addPermanentWidget(zoomStatus_);
  view_->setZoomChangedCallback([this](double percent) {
    zoomStatus_->setText(QString("Zoom %1 %").arg(qRound(percent)));
  });

  auto *fileMenu = menuBar()->addMenu("Fichier");
  auto *newProjectAction = fileMenu->addAction(
      style()->standardIcon(QStyle::SP_FileIcon), "Nouveau projet",
      QKeySequence::New, this, [this] { newProject(); });
  newProjectAction->setObjectName("newProjectAction");
  auto *openAction = fileMenu->addAction(
      style()->standardIcon(QStyle::SP_DialogOpenButton), "Ouvrir…",
      QKeySequence::Open, this, [this] { open(); });
  recentFilesMenu_ = fileMenu->addMenu("Fichiers récents");
  recentFilesMenu_->setObjectName("recentFilesMenu");
  auto *saveAction = fileMenu->addAction(
      style()->standardIcon(QStyle::SP_DialogSaveButton), "Sauvegarder",
      QKeySequence::Save, this, [this] { save(); });
  saveAction->setObjectName("saveProjectAction");
  auto *saveAsAction = fileMenu->addAction("Enregistrer sous…",
      QKeySequence::SaveAs, this, &MainWindow::saveAs);
  saveAsAction->setObjectName("saveProjectAsAction");
  fileMenu->addSeparator();
  fileMenu->addAction("Quitter", QKeySequence::Quit, this, &QWidget::close);
  auto *editMenu = menuBar()->addMenu("Édition");
  editMenu->addAction(style()->standardIcon(QStyle::SP_ArrowBack), "Annuler",
                      QKeySequence::Undo, this, [this] {
    if (service_.undo())
      notifyProjectChanged();
  });
  editMenu->addAction(style()->standardIcon(QStyle::SP_ArrowForward),
                      "Rétablir", QKeySequence::Redo, this, [this] {
    if (service_.redo())
      notifyProjectChanged();
  });
  editMenu->addAction(style()->standardIcon(QStyle::SP_TrashIcon), "Supprimer",
                      QKeySequence::Delete, this,
                      [this] { deleteSelection(); });
  duplicateAction_ = editMenu->addAction("Dupliquer", this, &MainWindow::duplicateSelection);
  duplicateAction_->setObjectName("duplicateSchematicSelectionAction");

  auto *schematicMenu = menuBar()->addMenu("Schéma");
  auto *sourceAction = schematicMenu->addAction("Ajouter une source", this,
                                                 [this] { addSource(); });
  auto *loadAction = schematicMenu->addAction("Ajouter une charge", this,
                                               [this] { addLoad(); });
  auto *linearAction = schematicMenu->addAction(
      "Ajouter un CV linéaire", this, [this] { addLinear(); });
  auto *dcDcAction = schematicMenu->addAction("Ajouter un DC/DC", this,
                                               [this] { addDcDc(); });
  auto *customAction = schematicMenu->addAction(
      "Ajouter une loi personnalisée", this, [this] { addCustomLaw(); });
  auto *containerAction = schematicMenu->addAction(
      "Créer un conteneur", this, [this] { createContainer(); });
  blockFromSelectionAction_ = schematicMenu->addAction(
      "Créer un bloc depuis la sélection", this, &MainWindow::createBlock);
  blockFromSelectionAction_->setObjectName("createBlockFromSelectionAction");
  auto *emptyBlockAction = schematicMenu->addAction(
      "Créer un bloc vide…", this, &MainWindow::createEmptyBlock);
  emptyBlockAction->setObjectName("createEmptyBlockAction");
  auto *odbAction = schematicMenu->addAction(
      "Importer ODB++ dans le bloc sélectionné…", this,
      [this] { importOdbForSelectedBlock(); });
  auto *showOdbAction = schematicMenu->addAction(
      "Voir la carte ODB++…", this, [this] { openBoardView(); });
  auto *configureOdbAction = schematicMenu->addAction(
      "Configuration de la carte ODB++…", this,
      [this] { cleanSelectedBlockBoard(); });
  auto *removeOdbAction = schematicMenu->addAction(
      "Détacher la carte ODB++…", this,
      [this] { removeOdbFromSelectedBlock(); });
  const auto assignThemedIcon = [this](QAction *action, const char *path) {
    action->setProperty("pbtIconPath", path);
    action->setIcon(themedIcon(QString::fromLatin1(path), palette()));
    themedActions_.push_back(action);
  };
  assignThemedIcon(sourceAction, ":/icons/resources/source.svg");
  assignThemedIcon(loadAction, ":/icons/resources/load.svg");
  assignThemedIcon(linearAction, ":/icons/resources/linear.svg");
  assignThemedIcon(dcDcAction, ":/icons/resources/dcdc.svg");
  assignThemedIcon(customAction, ":/icons/resources/custom-law.svg");
  assignThemedIcon(containerAction, ":/icons/resources/container.svg");
  assignThemedIcon(duplicateAction_, ":/icons/resources/duplicate.svg");
  assignThemedIcon(blockFromSelectionAction_, ":/icons/resources/block-from-selection.svg");
  assignThemedIcon(emptyBlockAction, ":/icons/resources/empty-block.svg");
  schematicMenu->addSeparator();
  schematicMenu->addAction("Recalculer", QKeySequence(Qt::Key_F5), this,
                           [this] { calculate(); });

  auto *viewMenu = menuBar()->addMenu("Affichage");
  railLabelsVisible_ = QSettings().value("schematic/showRailLabels", true).toBool();
  auto *showRailLabels = viewMenu->addAction("Afficher les étiquettes de rail");
  showRailLabels->setObjectName("showRailLabelsAction");
  showRailLabels->setCheckable(true);
  showRailLabels->setChecked(railLabelsVisible_);
  connect(showRailLabels, &QAction::toggled, this, [this](bool visible) {
    railLabelsVisible_ = visible;
    QSettings().setValue("schematic/showRailLabels", visible);
    updateRailLabelVisibility();
  });
  scenarioWindowAction_ = viewMenu->addAction("Éditeur de scénarios");
  scenarioWindowAction_->setObjectName("showScenarioEditorAction");
  scenarioWindowAction_->setCheckable(true);
  analysisWindowAction_ = viewMenu->addAction("Analyse de puissance");
  analysisWindowAction_->setObjectName("showPowerAnalysisAction");
  analysisWindowAction_->setCheckable(true);
  auto *boardWindowAction = viewMenu->addAction("Vue de carte ODB++…");
  boardWindowAction->setObjectName("showOdbBoardViewAction");
  connect(scenarioWindowAction_, &QAction::triggered, this,
          [this](bool shown) { shown ? openScenarioEditor()
                                     : scenarioEditorWindow_->hide(); });
  connect(analysisWindowAction_, &QAction::triggered, this, [this](bool shown) {
    shown ? openPowerAnalysis() : powerAnalysisWindow_->hide();
  });
  connect(boardWindowAction, &QAction::triggered, this,
          [this] { openBoardView(); });
  viewMenu->addSeparator();
  viewMenu->addAction("Ajuster le schéma à la vue", this,
                      [this] { fitDiagram(); });
  viewMenu->addAction("Zoom 100 %", this,
                      [this] { resetDiagramZoom(); });
  viewMenu->addSeparator();
  viewMenu->addAction("Réinitialiser la disposition", this,
                      [this] { resetUiState(); });

  auto *helpMenu = menuBar()->addMenu("Aide");
  auto *manualAction = helpMenu->addAction(
      style()->standardIcon(QStyle::SP_DialogHelpButton), "Manuel utilisateur",
      QKeySequence::HelpContents, this, [this] { openHelp("schematic"); });
  manualAction->setObjectName("userManualAction");
  helpMenu->addAction("Licence et mentions légales", this,
                      [this] { openHelp("legal"); });
  helpMenu->addSeparator();
  auto *aboutAction = helpMenu->addAction("À propos de Power Budget Tool", this,
                                          [this] { showAbout(); });
  aboutAction->setObjectName("aboutAction");

  auto *toolbar = addToolBar("Schéma");
  toolbar->setObjectName("schematicToolbar");
  toolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);
  for (auto *action : {sourceAction, loadAction, linearAction, dcDcAction,
                       customAction, containerAction, blockFromSelectionAction_, emptyBlockAction})
    toolbar->addAction(action);
  toolbar->addSeparator();
  toolbar->addAction(duplicateAction_);
  connect(scene_, &QGraphicsScene::selectionChanged, this, &MainWindow::updateSchematicSelectionActions);
  updateSchematicSelectionActions();
  toolbar->addAction(style()->standardIcon(QStyle::SP_TrashIcon), "Supprimer",
                     this, [this] { deleteSelection(); });
  Q_UNUSED(openAction);
  Q_UNUSED(saveAction);

  auto *blocksDock=new QDockWidget("Blocs hiérarchiques",this);
  blocksDock->setObjectName("blocksDock");managedDocks_.push_back(blocksDock);
  auto *blocksWidget=new QWidget(blocksDock);auto *blocksLayout=new QVBoxLayout(blocksWidget);
  blockTree_=new QTreeWidget(blocksWidget);blockTree_->setObjectName("blocksTree");blockTree_->setHeaderLabel("Projet et blocs");blockTree_->setContextMenuPolicy(Qt::CustomContextMenu);
  auto *blocksButtons=new QGridLayout;auto *createBlockButton=new QPushButton("Créer depuis la sélection",blocksWidget);auto *importOdbButton=new QPushButton("Importer ODB++…",blocksWidget);auto*cleanOdbButton=new QPushButton("Configurer…",blocksWidget);auto*viewOdbButton=new QPushButton("Voir la carte…",blocksWidget);auto*removeOdbButton=new QPushButton("Détacher ODB++…",blocksWidget);auto*syncPortsButton=new QPushButton("Synchroniser les ports",blocksWidget);blocksButtons->addWidget(createBlockButton,0,0,1,2);  auto *emptyBlockButton = new QToolButton(blocksWidget);
  emptyBlockButton->setObjectName("createEmptyBlockDockButton");
  emptyBlockButton->setDefaultAction(emptyBlockAction);
  emptyBlockButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  emptyBlockButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  blocksButtons->addWidget(emptyBlockButton, 1, 0, 1, 2);
  blocksButtons->addWidget(importOdbButton, 2, 0);
  blocksButtons->addWidget(viewOdbButton, 2, 1);
  blocksButtons->addWidget(cleanOdbButton, 3, 0);
  blocksButtons->addWidget(syncPortsButton, 3, 1);
  blocksButtons->addWidget(removeOdbButton, 4, 0, 1, 2);
  blocksLayout->addWidget(blockTree_,1);blocksLayout->addLayout(blocksButtons);blocksDock->setWidget(blocksWidget);addDockWidget(Qt::LeftDockWidgetArea,blocksDock);
  connect(createBlockButton,&QPushButton::clicked,this,[this]{createBlock();});connect(importOdbButton,&QPushButton::clicked,this,[this]{importOdbForSelectedBlock();});
  connect(cleanOdbButton,&QPushButton::clicked,this,[this]{cleanSelectedBlockBoard();});
  connect(viewOdbButton,&QPushButton::clicked,this,[this]{openBoardView();});
  connect(removeOdbButton,&QPushButton::clicked,this,[this]{removeOdbFromSelectedBlock();});
  connect(syncPortsButton,&QPushButton::clicked,this,[this]{synchronizeActiveBlockPorts();});
  connect(blockTree_,&QTreeWidget::itemActivated,this,[this](QTreeWidgetItem*item,int){const auto value=item->data(0,Qt::UserRole).toString();openBlockView(value.isEmpty()?std::nullopt:std::optional<BlockId>{BlockId{value.toStdString()}});});
  connect(blockTree_,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem*item,QTreeWidgetItem*){if(!associationBlock_||!item)return;const auto value=item->data(0,Qt::UserRole).toString();if(value.isEmpty())return;BoardAssociationTarget candidate=BlockId{value.toStdString()};const auto preview=service_.previewBoardAssociation(*associationBlock_,associationReference_,candidate);if(preview.operation.accepted){associationCandidate_=candidate;const auto info=service_.describeBoardAssociationTarget(candidate);QString warning=preview.replacedAssociations.empty()?QString{}:QString(" — remplacera %1 association(s) chevauchante(s)").arg(preview.replacedAssociations.size());associationLabel_->setText(QString("Association de %1 — candidat : Bloc · %2%3. Validez pour confirmer.").arg(QString::fromStdString(associationReference_),info?QString::fromStdString(info->path):value,warning));associationValidateButton_->setEnabled(true);}else{associationCandidate_.reset();associationLabel_->setText(QString("Association de %1 — %2").arg(QString::fromStdString(associationReference_),firstDiagnostic(preview.operation)));associationValidateButton_->setEnabled(false);}});
  connect(blockTree_,&QWidget::customContextMenuRequested,this,[this](const QPoint&position){auto*item=blockTree_->itemAt(position);if(!item)return;const auto value=item->data(0,Qt::UserRole).toString();if(value.isEmpty())return;blockTree_->setCurrentItem(item);const BlockId blockId{value.toStdString()};QMenu menu(this);menu.addAction("Ouvrir le bloc",this,[this,blockId]{openBlockView(blockId);});const bool hasBoard=service_.project().blocks.contains(blockId)&&service_.project().blocks.at(blockId).board.has_value();auto*viewBoard=menu.addAction("Voir la carte ODB++…",this,[this,blockId]{openBoardView(blockId);});viewBoard->setEnabled(hasBoard);auto*configureBoard=menu.addAction("Configuration de la carte ODB++…",this,[this,blockId]{openBoardView(blockId);if(boardViewWindow_)boardViewWindow_->openConfiguration();});configureBoard->setEnabled(hasBoard);menu.addAction("Importer ou réimporter ODB++…",this,[this]{importOdbForSelectedBlock();});auto*removeBoard=menu.addAction("Détacher la carte ODB++…",this,[this]{removeOdbFromSelectedBlock();});removeBoard->setEnabled(hasBoard);menu.exec(blockTree_->viewport()->mapToGlobal(position));});
  Q_UNUSED(odbAction);Q_UNUSED(showOdbAction);Q_UNUSED(configureOdbAction);Q_UNUSED(removeOdbAction);

  auto *inspectorDock = new QDockWidget("Propriétés", this);
  inspectorDock->setObjectName("propertiesDock");
  managedDocks_.push_back(inspectorDock);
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
      QHeaderView::Interactive);
  efficiencyTable_->setColumnWidth(0, 120);
  efficiencyTable_->setColumnWidth(1, 120);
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
  railLabelVisibleEdit_ = new QCheckBox("Afficher l’étiquette du rail", inspector);
  railLabelVisibleEdit_->setObjectName("railLabelVisibleEdit");
  railLabelVisibleEdit_->hide();
  form->addRow(railLabelVisibleEdit_);
  connect(railLabelVisibleEdit_, &QCheckBox::clicked, this, [this](bool visible) {
    if (!inspectedRail_)
      return;
    const auto result = service_.setRailLabelVisible(*inspectedRail_, visible);
    if (!result.accepted) {
      QMessageBox::warning(this, "Rail", firstDiagnostic(result));
      return;
    }
    updateRailLabelVisibility();
    setWindowTitle("Power Budget Tool V2 *");
  });
  form->addRow(primaryLabel_, primaryEdit_);
  form->addRow(secondaryLabel_, secondaryEdit_);
  form->addRow(inspectorHint_);
  blockInspectorPanel_=new QWidget(inspector);auto*blockInspectorLayout=new QVBoxLayout(blockInspectorPanel_);blockInspectorLayout->setContentsMargins(0,0,0,0);
  auto*parentRow=new QHBoxLayout;parentRow->addWidget(new QLabel("Bloc parent",blockInspectorPanel_));blockParentEdit_=new QComboBox(blockInspectorPanel_);parentRow->addWidget(blockParentEdit_,1);blockInspectorLayout->addLayout(parentRow);
  blockInspectorLayout->addWidget(new QLabel("Membres directs",blockInspectorPanel_));blockMembersTable_=new QTableWidget(0,2,blockInspectorPanel_);blockMembersTable_->setHorizontalHeaderLabels({"Élément","Dans le bloc"});blockMembersTable_->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);blockMembersTable_->setMaximumHeight(180);blockInspectorLayout->addWidget(blockMembersTable_);
  blockInspectorLayout->addWidget(new QLabel("Ports publiés",blockInspectorPanel_));blockPortsTable_=new QTableWidget(0,4,blockInspectorPanel_);blockPortsTable_->setHorizontalHeaderLabels({"Nom","Direction","Rail","État"});blockPortsTable_->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);blockPortsTable_->setMaximumHeight(190);blockInspectorLayout->addWidget(blockPortsTable_);
  blockPortsTable_->setObjectName("blockPortsTable");
  auto* portOrder = new QHBoxLayout;
  auto* movePortUp = new QPushButton("Monter", blockInspectorPanel_);
  auto* movePortDown = new QPushButton("Descendre", blockInspectorPanel_);
  movePortUp->setObjectName("moveBlockPortUp");
  movePortDown->setObjectName("moveBlockPortDown");
  movePortUp->setToolTip("Monter le port parmi les ports du même côté");
  movePortDown->setToolTip("Descendre le port parmi les ports du même côté");
  portOrder->addWidget(movePortUp);
  portOrder->addWidget(movePortDown);
  portOrder->addStretch();
  blockInspectorLayout->addLayout(portOrder);
  connect(movePortUp, &QPushButton::clicked, this, [this] { moveInspectorBlockPort(true); });
  connect(movePortDown, &QPushButton::clicked, this, [this] { moveInspectorBlockPort(false); });
  auto*portButtons=new QHBoxLayout;auto*addInput=new QPushButton("+ Entrée",blockInspectorPanel_);auto*addOutput=new QPushButton("+ Sortie",blockInspectorPanel_);blockRemovePortButton_=new QPushButton("Retirer",blockInspectorPanel_);auto*openRail=new QPushButton("Ouvrir rail",blockInspectorPanel_);auto*syncPorts=new QPushButton("Synchroniser",blockInspectorPanel_);portButtons->addWidget(addInput);portButtons->addWidget(addOutput);portButtons->addWidget(blockRemovePortButton_);portButtons->addWidget(openRail);portButtons->addWidget(syncPorts);blockInspectorLayout->addLayout(portButtons);
  auto*odbButtons=new QHBoxLayout;auto*importBoard=new QPushButton("Importer ODB++…",blockInspectorPanel_);auto*cleanBoard=new QPushButton("Configurer…",blockInspectorPanel_);auto*viewBoard=new QPushButton("Voir la carte…",blockInspectorPanel_);auto*removeBoard=new QPushButton("Détacher…",blockInspectorPanel_);odbButtons->addWidget(importBoard);odbButtons->addWidget(cleanBoard);odbButtons->addWidget(viewBoard);odbButtons->addWidget(removeBoard);blockInspectorLayout->addLayout(odbButtons);blockInspectorPanel_->hide();form->addRow(blockInspectorPanel_);
  containerInspectorPanel_ = new QWidget(inspector);
  containerInspectorPanel_->setObjectName("containerInspectorPanel");
  auto *containerLayout = new QVBoxLayout(containerInspectorPanel_);
  containerLayout->setContentsMargins(0, 0, 0, 0);
  auto *containerForm = new QFormLayout;
  containerParent_ = new QComboBox(containerInspectorPanel_);
  containerMargin_ = new QDoubleSpinBox(containerInspectorPanel_);
  containerEnabled_ = new QCheckBox("Actif dans l'état affiché", containerInspectorPanel_);
  containerEnabled_->setTristate(true);
  containerMargin_->setRange(0, 1000);
  containerMargin_->setDecimals(1);
  containerForm->addRow("Parent", containerParent_);
  containerForm->addRow("Marge supplémentaire", containerMargin_);
  containerForm->addRow(containerEnabled_);
  containerLayout->addLayout(containerForm);
  containerMembers_ = new QTableWidget(0, 2, containerInspectorPanel_);
  containerMembers_->setObjectName("containerInspectorMembers");
  containerMembers_->setHorizontalHeaderLabels({"Élément", "Membre"});
  containerMembers_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
  containerMembers_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Interactive);
  containerLayout->addWidget(containerMembers_);
  containerResult_ = new QLabel(containerInspectorPanel_);
  containerResult_->setWordWrap(true);
  containerLayout->addWidget(containerResult_);
  auto *containerActions = new QHBoxLayout;
  deleteContainerButton_ = new QPushButton("Supprimer", containerInspectorPanel_);
  promoteContainerButton_ = new QPushButton("Convertir en bloc", containerInspectorPanel_);
  containerActions->addWidget(deleteContainerButton_);
  containerActions->addWidget(promoteContainerButton_);
  containerLayout->addLayout(containerActions);
  containerInspectorPanel_->hide();
  form->addRow(containerInspectorPanel_);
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
  connect(deleteContainerButton_, &QPushButton::clicked, this,
          [this] { deleteContainer(); });
  connect(promoteContainerButton_, &QPushButton::clicked, this,
          [this] { promoteContainerToBlock(); });
  connect(containerEnabled_, &QCheckBox::checkStateChanged, this,
          [this](Qt::CheckState state) {
            if (!inspectedContainer_ || state == Qt::PartiallyChecked)
              return;
            const auto result = service_.setContainerEnabled(
                *inspectedContainer_, state == Qt::Checked, std::nullopt);
            if (!result.accepted)
              QMessageBox::warning(this, "Conteneur", firstDiagnostic(result));
            refreshScene();
          });
  connect(addInput,&QPushButton::clicked,this,[this]{addInspectorBlockPort(PortDirection::Input);});connect(addOutput,&QPushButton::clicked,this,[this]{addInspectorBlockPort(PortDirection::Output);});connect(blockRemovePortButton_,&QPushButton::clicked,this,[this]{removeInspectorBlockPort();});connect(openRail,&QPushButton::clicked,this,[this]{openInspectorBlockPortRail();});connect(syncPorts,&QPushButton::clicked,this,[this]{if(inspectedBlock_){auto r=service_.synchronizeBlockPorts(*inspectedBlock_,false);if(!r.accepted)QMessageBox::warning(this,"Ports",firstDiagnostic(r));notifyProjectChanged();}});connect(importBoard,&QPushButton::clicked,this,[this]{importOdbForSelectedBlock();});connect(cleanBoard,&QPushButton::clicked,this,[this]{cleanSelectedBlockBoard();});connect(viewBoard,&QPushButton::clicked,this,[this]{openBoardView(inspectedBlock_);});connect(removeBoard,&QPushButton::clicked,this,[this]{removeOdbFromSelectedBlock();});

  auto *modesDock = new QDockWidget("Modes", this);
  modesDock->setObjectName("modesDock");
  managedDocks_.push_back(modesDock);
  auto *modesWidget = new QWidget(modesDock);
  auto *modesLayout = new QVBoxLayout(modesWidget);
  auto *currentState = new QHBoxLayout;
  currentModePower_ = new QLabel("État courant", modesWidget);
  currentModePower_->setObjectName("currentStatePower");
  auto *currentDetails = new QPushButton("Détails…", modesWidget);
  currentDetails->setObjectName("currentStateDetails");
  currentState->addWidget(currentModePower_, 1);
  currentState->addWidget(currentDetails);
  connect(currentDetails, &QPushButton::clicked, this, [this] { showModeDetails(std::nullopt); });

  auto *modeButtons = new QHBoxLayout;
  auto *createModeButton = new QPushButton("Créer depuis l’état courant…", modesWidget);
  createModeButton->setObjectName("createModeFromCurrentAction");
  modeActionsButton_ = new QPushButton("Actions du mode", modesWidget);
  modeActionsButton_->setObjectName("savedModeActions");
  modeActionsButton_->setEnabled(false);
  auto *actions = new QMenu(modeActionsButton_);
  actions->addAction("Charger dans l’état courant", this, &MainWindow::loadSelectedMode);
  actions->addAction("Enregistrer l’état courant dans ce mode…", this, &MainWindow::saveSelectedMode);
  actions->addSeparator();
  actions->addAction("Renommer…", this, &MainWindow::renameMode);
  actions->addAction("Supprimer…", this, &MainWindow::deleteMode);
  modeActionsButton_->setMenu(actions);
  modeButtons->addWidget(createModeButton);
  modeButtons->addWidget(modeActionsButton_);

  modeTable_ = new QTableWidget(0, 3, modesWidget);
  modeTable_->setObjectName("savedModesTable");
  modeTable_->setHorizontalHeaderLabels({"Mode enregistré", "Puissance système", ""});
  modeTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
  modeTable_->setSelectionMode(QAbstractItemView::SingleSelection);
  modeTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  modeTable_->verticalHeader()->hide();
  modeTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
  modeTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  modeTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
  modesLayout->addLayout(currentState);
  modesLayout->addWidget(modeTable_);
  modesLayout->addLayout(modeButtons);
  modesDock->setWidget(modesWidget);
  addDockWidget(Qt::LeftDockWidgetArea, modesDock);
  connect(createModeButton, &QPushButton::clicked, this, &MainWindow::createMode);
  connect(modeTable_, &QTableWidget::itemSelectionChanged, this, [this] {
    selectedMode_.reset();
    const auto selected = modeTable_->selectionModel()->selectedRows();
    if (!selected.isEmpty())
      selectedMode_ = ModeId{selected.front().data(Qt::UserRole).toString().toStdString()};
    modeActionsButton_->setEnabled(selectedMode_.has_value());
  });

  connect(modeTable_, &QTableWidget::itemDoubleClicked, this, [this](QTableWidgetItem *item) {
    modeTable_->selectRow(item->row());
    loadSelectedMode();
  });

  auto *profilesDock = new QDockWidget("Profils d'analyse", this);
  profilesDock->setObjectName("profilesDock");
  managedDocks_.push_back(profilesDock);
  auto *profilesWidget = new QWidget(profilesDock);
  auto *profilesLayout = new QVBoxLayout(profilesWidget);
  profileTable_ = new QTableWidget(0, 2, profilesWidget);
  profileTable_->setObjectName("analysisProfilesTable");
  profileTable_->setHorizontalHeaderLabels({tr("Profil d’analyse"), ""});
  profileTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
  profileTable_->setSelectionMode(QAbstractItemView::SingleSelection);
  profileTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  profileTable_->verticalHeader()->hide();
  profileTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
  profileTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  auto *profileButtons = new QHBoxLayout;
  auto *createProfileButton = new QPushButton(tr("Créer…"), profilesWidget);
  deleteProfileButton_ = new QPushButton(tr("Supprimer…"), profilesWidget);
  deleteProfileButton_->setEnabled(false);
  profileButtons->addWidget(createProfileButton);
  profileButtons->addWidget(deleteProfileButton_);
  profilesLayout->addWidget(profileTable_);
  profilesLayout->addLayout(profileButtons);
  profilesDock->setWidget(profilesWidget);
  addDockWidget(Qt::RightDockWidgetArea, profilesDock);
  tabifyDockWidget(inspectorDock, profilesDock);
  connect(createProfileButton, &QPushButton::clicked, this, &MainWindow::createProfile);
  connect(deleteProfileButton_, &QPushButton::clicked, this, &MainWindow::deleteProfile);
  connect(profileTable_, &QTableWidget::itemSelectionChanged, this, [this] {
    const auto selected = profileTable_->selectionModel()->selectedRows();
    if (selected.isEmpty())
      return;
    const auto id = selected.front().data(Qt::UserRole).toString().toStdString();
    const auto profile = id.empty() ? std::nullopt : std::optional<ProfileId>{ProfileId{id}};
    if (activeProfile_ == profile)
      return;
    activeProfile_ = profile;
    deleteProfileButton_->setEnabled(activeProfile_.has_value());
    refreshScene();
  });

  viewMenu->insertSeparator(scenarioWindowAction_);
  for (auto *dock : managedDocks_)
    viewMenu->insertAction(scenarioWindowAction_, dock->toggleViewAction());
  inspectorDock->raise();

  scenarioEditorWindow_ = new ScenarioEditorWindow(
      service_, [this] { notifyProjectChanged(); },
      [this](auto scenario, auto profile) {
        openPowerAnalysis(scenario, profile);
      },
      [this] {
        if (service_.undo())
          notifyProjectChanged();
      },
      [this] {
        if (service_.redo())
          notifyProjectChanged();
      },
      this);
  scenarioEditorWindow_->installEventFilter(this);
  powerAnalysisWindow_ = new PowerAnalysisWindow(service_, this,
      [this](const std::string& id) { revealEntityInSchematic(id); });
  powerAnalysisWindow_->installEventFilter(this);
  helpWindow_ = new HelpWindow(this);
  const auto addContextHelp = [this](QWidget *window, const QString &section) {
    auto *action = new QAction(window);
    action->setShortcut(QKeySequence::HelpContents);
    action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    connect(action, &QAction::triggered, this,
            [this, section] { openHelp(section); });
    window->addAction(action);
  };
  addContextHelp(scenarioEditorWindow_, "scenarios");
  addContextHelp(powerAnalysisWindow_, "analysis");
  scenarioEditorWindow_->restoreUiState();
  rebuildRecentFilesMenu();
  recalculationTimer_ = new QTimer(this);
  recalculationTimer_->setSingleShot(true);
  recalculationTimer_->setInterval(80);
  connect(recalculationTimer_, &QTimer::timeout, this,
          [this] { startRecalculation(); });
  clearInspector();
  refreshScene();
  autosaveTimer_ = new QTimer(this);
  autosaveTimer_->setObjectName("projectAutosaveTimer");
  autosaveTimer_->setInterval(30000);
  connect(autosaveTimer_, &QTimer::timeout, this, [this] { autosave(); });
  autosaveTimer_->start();
  restoreUiState();
  if (!qEnvironmentVariableIsSet("PBT_SKIP_STARTUP_RECOVERY"))
    QTimer::singleShot(0, this, [this] { recoverAutosaveAtStartup(); });
}

void MainWindow::openHelp(const QString &section) {
  helpWindow_->showSection(section);
}

void MainWindow::showAbout() {
  QMessageBox::about(
      this, "À propos de Power Budget Tool",
      QString("<h3>Power Budget Tool V2 %1</h3>"
              "<p>Copyright © 2026 Yann Parot</p>"
              "<p>Distribué sous licence LGPL-3.0-or-later.</p>"
              "<p>Développé avec l’assistance de systèmes d’IA générative. "
              "Certaines parties peuvent avoir été produites partiellement ou "
              "entièrement par IA, puis examinées sous responsabilité humaine.</p>"
              "<p>Ce logiciel est fourni sans garantie, dans les limites permises "
              "par la loi. Consultez <b>Aide &gt; Licence et mentions légales</b>.</p>")
          .arg(QCoreApplication::applicationVersion()));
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
  beginComponentPlacement(makeSource(name.toStdString(), {voltage}));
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
  beginComponentPlacement(makeLoad(name.toStdString(), {power}));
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
  beginComponentPlacement(makeLinearConverter(name.toStdString(), {voltage}));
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
  beginComponentPlacement(makeDcDcConverter(name.toStdString(), {voltage},
                                     {{{0}, {efficiency / 100.0}}}));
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
  beginComponentPlacement(makeCustomLawComponent(name.toStdString(), {voltage},
                                                 expression.toStdString()));
}

void MainWindow::beginComponentPlacement(Component component, bool duplicate) {
  const auto &spec = component.spec;
  const auto scope = activeBlock_;
  auto preview = std::make_unique<ComponentCardItem>(
      ComponentCardContent{QString::fromStdString(component.name), componentTypeName(spec),
                           componentIconPixmap(spec, palette(), {32, 32}),
                           component.enabled ? CardVisualState::Unpowered : CardVisualState::Off},
      nullptr, nullptr);
  beginObjectPlacement(std::move(preview),
      [this, component = std::move(component), scope, duplicate](Point position) mutable {
        auto id = component.id;
        const auto result = duplicate
            ? service_.duplicateComponent(component.id, &id, position)
            : service_.addComponent(std::move(component), position, scope);
        if (result.accepted)
          entityToReveal_ = std::pair{QString::fromStdString(id.value()), QStringLiteral("component")};
        return result;
      });
}

void MainWindow::beginObjectPlacement(std::unique_ptr<QGraphicsItem> preview,
                                     std::function<OperationResult(Point)> place) {
  pendingRailReference_.reset();
  placeObject_ = std::move(place);
  view_->setPlacementPreview(std::move(preview));
  view_->setFocus();
  statusBar()->showMessage("Cliquez dans le schéma pour placer l’objet. Échap pour annuler.");
}

void MainWindow::cancelObjectPlacement() {
  placeObject_ = {};
  view_->setPlacementPreview(nullptr);
  statusBar()->clearMessage();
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
    inspectedContainer_ =
        ContainerId{selected.front()->data(0).toString().toStdString()};
    deleteContainer();
    return;
  }
  if (kind == "block") {
    const auto blockId = BlockId{selected.front()->data(0).toString().toStdString()};
    const auto found = service_.project().blocks.find(blockId);
    if (found == service_.project().blocks.end()) return;
    const auto parent = found->second.parent;
    QMessageBox dialog(QMessageBox::Question, "Supprimer le bloc",
                       QString("Que faire du contenu de « %1 » ?")
                           .arg(QString::fromStdString(found->second.name)),
                       QMessageBox::Cancel, this);
    dialog.setInformativeText(parent
        ? "Le contenu peut remonter dans le bloc parent ou être supprimé avec le bloc."
        : "Le contenu peut remonter à la racine du schéma ou être supprimé avec le bloc.");
    auto* moveUp = dialog.addButton("Remonter le contenu", QMessageBox::AcceptRole);
    auto* removeAll = dialog.addButton("Supprimer avec le contenu", QMessageBox::DestructiveRole);
    dialog.setDefaultButton(QMessageBox::Cancel);
    dialog.exec();
    const auto* clicked = dialog.clickedButton();
    if (clicked != moveUp && clicked != removeAll) return;
    const auto deletion = clicked == moveUp ? application::ProjectService::BlockDeletion::MoveContentsUp
                                            : application::ProjectService::BlockDeletion::DeleteContents;
    const auto result = service_.deleteBlock(blockId, deletion);
    if (!result.accepted) {
      QMessageBox::warning(this, "Bloc", firstDiagnostic(result));
      return;
    }
    for (int index = schematicTabs_->count() - 1; index > 0; --index)
      if (!service_.project().blocks.contains(BlockId{schematicTabs_->tabData(index).toString().toStdString()}))
        schematicTabs_->removeTab(index);
    openBlockView(parent);
    notifyProjectChanged();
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

void MainWindow::openBlockView(std::optional<BlockId> blockId) {
  const auto value = blockId ? QString::fromStdString(blockId->value()) : QString{};
  for (int index = 0; index < schematicTabs_->count(); ++index) {
    if (schematicTabs_->tabData(index).toString() == value) {
      schematicTabs_->setCurrentIndex(index);
      if (activeBlock_ == blockId) refreshScene();
      return;
    }
  }
  if (!blockId || !service_.project().blocks.contains(*blockId)) return;
  const auto &block = service_.project().blocks.at(*blockId);
  const auto index = schematicTabs_->addTab(QString::fromStdString(block.name));
  schematicTabs_->setTabData(index, value);
  schematicTabs_->setCurrentIndex(index);
}

void MainWindow::updateSchematicSelectionActions() {
  const auto selected = scene_->selectedItems();
  const auto canDuplicate = [](const QGraphicsItem *item) {
    const auto kind = item->data(1).toString();
    return kind == "component" || kind == "block";
  };
  duplicateAction_->setEnabled(selected.size() == 1 && canDuplicate(selected.front()));
  blockFromSelectionAction_->setEnabled(std::ranges::any_of(selected, [&](const auto *item) {
    return canDuplicate(item) || item->data(1).toString() == "container";
  }));
}

void MainWindow::duplicateSelection() {
  const auto selected = scene_->selectedItems();
  if (selected.size() != 1) return;
  const auto id = selected.front()->data(0).toString().toStdString();
  const auto kind = selected.front()->data(1).toString();
  OperationResult result;
  QString copyId;
  if (kind == "component") {
    beginComponentPlacement(service_.project().schematic.components().at(ComponentId{id}), true);
    return;
  } else if (kind == "block") {
    BlockId copy;
    result = service_.duplicateBlock(BlockId{id}, &copy);
    copyId = QString::fromStdString(copy.value());
  } else {
    return;
  }
  if (!result.accepted) {
    QMessageBox::warning(this, "Dupliquer", firstDiagnostic(result));
    return;
  }
  entityToReveal_ = std::pair{copyId, kind};
  notifyProjectChanged();
}

void MainWindow::revealEntityInSchematic(const std::string& id) {
  const auto& project = service_.project();
  std::optional<BlockId> scope;
  QString kind;
  if (project.schematic.components().contains(ComponentId{id})) {
    scope = service_.schematicBlockForComponent(ComponentId{id});
    kind = "component";
  } else if (const auto block = project.blocks.find(BlockId{id}); block != project.blocks.end()) {
    scope = block->second.parent;
    kind = "block";
  } else if (project.schematic.containers().contains(ContainerId{id})) {
    for (auto current = std::optional<ContainerId>{ContainerId{id}}; current && !scope;
         current = project.schematic.containers().at(*current).parent)
      for (const auto& [blockId, block] : project.blocks)
        if (std::ranges::find(block.containers, *current) != block.containers.end()) {
          scope = blockId;
          break;
        }
    kind = "container";
  } else if (const auto rail = project.schematic.nets().find(RailId{id}); rail != project.schematic.nets().end()) {
    scope = rail->second.scope;
    kind = "rail-label";
  } else {
    for (const auto& [blockId, block] : project.blocks)
      if (std::ranges::any_of(block.ports, [&](const auto& port) { return port.id.value() == id; })) {
        scope = blockId;
        kind = "hierarchical-port";
        break;
      }
    if (kind.isEmpty())
      for (const auto& [railId, rail] : project.schematic.nets())
        if (std::ranges::any_of(rail.connections, [&](const auto& edge) { return edge.id.value() == id; })) {
          scope = rail.scope;
          kind = "connection";
          break;
        }
  }
  if (kind.isEmpty()) return;
  entityToReveal_ = std::pair{QString::fromStdString(id), kind};
  openBlockView(scope);
  if (isMinimized()) setWindowState(windowState() & ~Qt::WindowMinimized);
  show();
  raise();
  activateWindow();
  view_->setFocus();
}

void MainWindow::closeBlockView(int index) {
  if (index <= 0 || index >= schematicTabs_->count()) return;
  const bool wasCurrent = index == schematicTabs_->currentIndex();
  schematicTabs_->removeTab(index);
  if (wasCurrent && schematicTabs_->currentIndex() < 0)
    schematicTabs_->setCurrentIndex(0);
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
  std::optional<BlockId> targetBlock;
  std::optional<BlockPortId> targetBlockPort;
  bool targetIsInternalBlockPort=false;
  for (auto *item : scene_->items(position)) {
    if (item->data(1).toString() == "port") {
      auto candidate = PortId{item->data(0).toString().toStdString()};
      if (candidate != start) {
        target = candidate;
        break;
      }
    }
    if (item->data(1).toString() == "block-port"||item->data(1).toString()=="hierarchical-port") {
      targetBlockPort = BlockPortId{item->data(0).toString().toStdString()};
      targetBlock = BlockId{item->data(2).toString().toStdString()};
      targetIsInternalBlockPort=item->data(1).toString()=="hierarchical-port";
    }
  }
  if (targetBlock && targetBlockPort) {
    const auto result = targetIsInternalBlockPort?service_.connectInternalBlockPort(*targetBlock,*targetBlockPort,start):service_.connectToBlockPort(*targetBlock, *targetBlockPort, start);
    if (!result.accepted) QMessageBox::warning(this, "Connexion", firstDiagnostic(result));
    refreshScene();
    return;
  }
  const auto result =
      service_.dropConnection(start, target, {position.x(), position.y()});
  if (!result.accepted)
    QMessageBox::warning(this, "Connexion", firstDiagnostic(result));
  refreshScene();
}

void MainWindow::dropBlockPort(const BlockId &blockId, const BlockPortId &blockPortId,
                               const QPointF &position) {
  std::optional<PortId> target;
  std::optional<RailId> targetRail;
  std::optional<BlockId> targetBlock;
  std::optional<BlockPortId> targetBlockPort;
  for (auto *item : scene_->items(position)){
    if (item->data(1).toString() == "port") {
      target = PortId{item->data(0).toString().toStdString()};
      break;
    }
    if (item->data(1).toString() == "block-port" ||
        item->data(1).toString() == "hierarchical-port") {
      const auto candidate = BlockPortId{item->data(0).toString().toStdString()};
      if (candidate != blockPortId) {
        targetBlockPort = candidate;
        targetBlock = BlockId{item->data(2).toString().toStdString()};
        break;
      }
    }
    if(item->data(1).toString()=="rail-label")targetRail=RailId{item->data(0).toString().toStdString()};
  }
  OperationResult result;
  if (targetBlock && targetBlockPort)
    result = service_.connectBlockPorts(blockId, blockPortId, *targetBlock, *targetBlockPort);
  else if (target)
    result = service_.connectToBlockPort(blockId, blockPortId, *target);
  else if (targetRail)
    result = service_.connectBlockPortToRail(blockId, blockPortId, *targetRail);
  else
    result = service_.dropBlockPortConnection(blockId, blockPortId, {position.x(), position.y()});
  if (!result.accepted) QMessageBox::warning(this, "Connexion", firstDiagnostic(result));
  else notifyProjectChanged();
}

void MainWindow::dropInternalBlockPort(const BlockId&blockId,const BlockPortId&blockPortId,const QPointF&position){
  for (auto* item : scene_->items(position)) {
    const auto kind = item->data(1).toString();
    const auto id = item->data(0).toString().toStdString();
    OperationResult result;
    if (kind == "port") {
      result = service_.connectInternalBlockPort(blockId, blockPortId, PortId{id});
    } else if (kind == "block-port") {
      const auto child = BlockId{item->data(2).toString().toStdString()};
      result = service_.connectBlockPorts(blockId, blockPortId, child, BlockPortId{id});
    } else {
      continue;
    }
    if (!result.accepted) QMessageBox::warning(this, "Connexion", firstDiagnostic(result));
    refreshScene();
    return;
  }
}

void MainWindow::dropEndpoint(const ConnectionId &id, int endpoint,
                              const QPointF &position) {
  std::optional<PortId> target;
  std::optional<BlockId>targetBlock;std::optional<BlockPortId>targetBlockPort;
  for (auto *item : scene_->items(position))
    if (item->data(1).toString() == "port") {
      target = PortId{item->data(0).toString().toStdString()};
      break;
    }
    else if(item->data(1).toString()=="block-port"||item->data(1).toString()=="hierarchical-port"){targetBlock=BlockId{item->data(2).toString().toStdString()};targetBlockPort=BlockPortId{item->data(0).toString().toStdString()};break;}
  if(targetBlock&&targetBlockPort){const auto result=service_.connectConnectionEndpointToBlockPort(id,endpoint,*targetBlock,*targetBlockPort);if(!result.accepted)QMessageBox::warning(this,"Connexion",firstDiagnostic(result));refreshScene();return;}
  auto result =
      service_.dropEndpoint(id, endpoint, target, {position.x(), position.y()});
  if (!result.accepted)
    QMessageBox::warning(this, "Connexion", firstDiagnostic(result));
  selectedConnection_ = id;
  refreshScene();
}

void MainWindow::highlightCompatiblePorts(
    const PortId &origin, bool active,
    std::optional<ConnectionId> ignoredConnection) {
  const auto originPort = service_.project().schematic.ports().find(origin);
  if (originPort == service_.project().schematic.ports().end())
    return;
  const auto scopeFor=[this](ComponentId component){std::optional<BlockId>best;int depth=-1;for(const auto&[blockId,block]:service_.project().blocks){Q_UNUSED(block);std::function<bool(BlockId)>contains=[&](BlockId current){const auto&value=service_.project().blocks.at(current);if(std::ranges::find(value.components,component)!=value.components.end())return true;for(const auto container:value.containers){std::function<bool(ContainerId)>inContainer=[&](ContainerId id){const auto&c=service_.project().schematic.containers().at(id);if(std::ranges::find(c.components,component)!=c.components.end())return true;for(const auto&[childId,child]:service_.project().schematic.containers())if(child.parent==id&&inContainer(childId))return true;return false;};if(inContainer(container))return true;}for(const auto&[childId,child]:service_.project().blocks)if(child.parent==current&&contains(childId))return true;return false;};if(!contains(blockId))continue;int candidateDepth=0;auto parent=service_.project().blocks.at(blockId).parent;while(parent){++candidateDepth;parent=service_.project().blocks.at(*parent).parent;}if(candidateDepth>depth){best=blockId;depth=candidateDepth;}}return best;};
  const auto originScope=scopeFor(originPort->second.owner);
  const auto occupied = [this, ignoredConnection](const PortId &id) {
    for (const auto &[railId, rail] : service_.project().schematic.nets()) {
      Q_UNUSED(railId);
      for (const auto &connection : rail.connections) {
        if (ignoredConnection && connection.id == *ignoredConnection)
          continue;
        if (connection.endpointA == id || connection.endpointB == id)
          return true;
      }
    }
    return false;
  };
  for (auto *item : scene_->items()) {
    auto *portItem = dynamic_cast<PortGraphicsItem *>(item);
    if (!portItem)
      continue;
    const PortId candidate{item->data(0).toString().toStdString()};
    const auto candidatePort =
        service_.project().schematic.ports().find(candidate);
    bool compatible = active && candidate != origin &&
                      candidatePort != service_.project().schematic.ports().end() &&
                      candidatePort->second.direction != originPort->second.direction &&
                      scopeFor(candidatePort->second.owner)==originScope;
    if (compatible &&
        candidatePort->second.direction == PortDirection::Input &&
        occupied(candidate))
      compatible = false;
    portItem->setCompatible(compatible);
  }
}

void MainWindow::updatePosition(const ComponentId &id, double x, double y) {
  service_.mutate([&](Project &project) {
    project.presentation.components[id] = {{x, y}};
    return OperationResult{};
  });
  QTimer::singleShot(0, this, [this] { refreshScene(); });
}

void MainWindow::updateBlockPosition(const BlockId &id, double x, double y) {
  service_.mutate([&](Project &project) {
    if (!project.blocks.contains(id))
      return OperationResult{false, {}};
    project.presentation.blocks[id] = {{x, y}};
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
  if (activeProfile_ && !service_.project().profiles.contains(*activeProfile_))
    activeProfile_.reset();
  auto project = makeCalculationSnapshot(service_.project());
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
  watcher->setFuture(QtConcurrent::run([project = std::move(project), profile] {
    Calculator calculator;
    CalculationBundle bundle;
    bundle.analysis = calculator.calculate(project, std::nullopt, profile);
    // Compare the same project revision and profile without switching the schematic.
    for (const auto &[id, mode] : project.modes) {
      const auto result = calculator.calculate(project, id, profile);
      bundle.modes.emplace(id, result.totalSourcePower);
    }
    return bundle;
  }));
}

void MainWindow::renderScene(CalculationBundle bundle) {
  latestAnalysis_ = std::move(bundle.analysis);
  const auto &result = *latestAnalysis_;
  const QSignalBlocker sceneBlocker(scene_);
  const auto selectedId = inspectedComponent_;
  scene_->clear();
  std::map<ComponentId, QGraphicsItem *> items;
  std::map<BlockId, BlockCardItem *> blockItems;
  std::map<RailId, QGraphicsItem *> internalBlockPorts;
  std::map<ComponentId, BlockId> componentBlocks;
  std::function<void(ContainerId, BlockId)> assignContainer = [&](ContainerId containerId, BlockId blockId) {
    const auto& container = service_.project().schematic.containers().at(containerId);
    for (const auto componentId : container.components) componentBlocks[componentId] = blockId;
    for (const auto& [childId, child] : service_.project().schematic.containers())
      if (child.parent == containerId) assignContainer(childId, blockId);
  };
  for (const auto& [blockId, block] : service_.project().blocks) {
    for (const auto componentId : block.components) componentBlocks[componentId] = blockId;
    for (const auto containerId : block.containers) assignContainer(containerId, blockId);
  }
  for (const auto &[id, component] :
       service_.project().schematic.components()) {
    const auto owner = componentBlocks.find(id);
    const bool visible = activeBlock_ ? owner != componentBlocks.end() && owner->second == *activeBlock_
                                      : owner == componentBlocks.end();
    if(!visible)continue;
    const auto componentResult = result.components.at(id);
    const auto state = componentResult.state;
    const bool warning =
        std::ranges::any_of(result.diagnostics, [&](const auto &diagnostic) {
          return diagnostic.severity == Severity::Warning &&
                 diagnostic.entityId == id.value();
        });
    const CardVisualState cardState =
        state == EntityState::Off         ? CardVisualState::Off
        : state == EntityState::Unpowered ? CardVisualState::Unpowered
        : state == EntityState::Error     ? CardVisualState::Error
        : warning                         ? CardVisualState::Warning
                                          : CardVisualState::Powered;
    const bool valuesAvailable = state != EntityState::Error;
    ComponentCardContent card{
        QString::fromStdString(component.name), componentTypeName(component.spec),
        componentIconPixmap(component.spec, palette(), {32, 32}), cardState,
        valuesAvailable ? std::optional(componentResult.input.value)
                        : std::nullopt,
        valuesAvailable ? std::optional(componentResult.output.value)
                        : std::nullopt,
        valuesAvailable ? std::optional(componentResult.loss.value)
                        : std::nullopt};
    auto *item = new ComponentCardItem(
        std::move(card),
        [this, id](QPointF position) {
          updatePosition(id, position.x(), position.y());
        },
        [this, id] { toggleComponent(id); });
    item->setData(0, QString::fromStdString(id.value()));
    item->setData(1, "component");
    if (const auto layout = service_.project().presentation.components.find(id);
        layout != service_.project().presentation.components.end()) {
      item->setPos(layout->second.position.x, layout->second.position.y);
    }
    scene_->addItem(item);
    if (component.input) {
      auto id = *component.input;
      auto *port = new PortGraphicsItem(
          PortDirection::Input,
          [this, id](QPointF p) { dropConnection(id, p); },
          [this, id](bool active) { highlightCompatiblePorts(id, active); });
      port->setParentItem(item);
      port->setPos(ComponentCardItem::inputAnchor());
      port->setData(0, QString::fromStdString(id.value()));
      port->setData(1, "port");
      port->setData(2, "input");
    }
    if (component.output) {
      auto id = *component.output;
      auto *port = new PortGraphicsItem(
          PortDirection::Output,
          [this, id](QPointF p) { dropConnection(id, p); },
          [this, id](bool active) { highlightCompatiblePorts(id, active); });
      port->setParentItem(item);
      port->setPos(ComponentCardItem::outputAnchor());
      port->setData(0, QString::fromStdString(id.value()));
      port->setData(1, "port");
      port->setData(2, "output");
    }
    items[id] = item;
  }

  if (activeBlock_ && service_.project().blocks.contains(*activeBlock_)) {
    const auto &active = service_.project().blocks.at(*activeBlock_); int in=0,out=0;
    for (const auto &model : active.ports) {
      const auto railName=service_.project().schematic.nets().contains(model.internalRail)?service_.project().schematic.nets().at(model.internalRail).name:"?";
      std::optional<std::string> parentIdentity;for(const auto&[candidateId,candidate]:service_.project().schematic.nets()){(void)candidateId;if(candidate.scope!=active.parent)continue;for(const auto&connection:candidate.connections)if(connection.blockEndpointA==model.id||connection.blockEndpointB==model.id)parentIdentity=candidate.name;}
      const auto resolved=resolvedRailIdentity(service_.project(),model.internalRail);const auto identity=model.direction==PortDirection::Input?(parentIdentity?(resolved?*resolved:*parentIdentity):"Non connecté"):(resolved?*resolved:railName);
      const auto portName=QString::fromStdString(model.name);
      const auto displayed=model.direction==PortDirection::Output
                               ? portName
                               : QString("%1 — %2").arg(portName,QString::fromStdString(identity));
      bool warning=false,error=false;for(const auto&diag:result.diagnostics)if(diag.entityId==model.id.value()){warning=true;error=diag.code=="block.port.direction"||diag.severity==Severity::Error;}
      auto *symbol=new HierarchicalPortItem(model.direction,displayed,QString::fromStdString(identity),[this,b=*activeBlock_,p=model.id](QPointF v){service_.setBlockPortPosition(b,p,{v.x(),v.y()});notifyProjectChanged();},warning,error);
      symbol->setData(0,QString::fromStdString(model.id.value()));symbol->setData(1,"hierarchical-port");symbol->setData(2,QString::fromStdString(activeBlock_->value()));
      const auto internalDirection=model.direction==PortDirection::Input?PortDirection::Output:PortDirection::Input;
      auto*connector=new PortGraphicsItem(internalDirection,[this,b=*activeBlock_,p=model.id](QPointF point){dropInternalBlockPort(b,p,point);},[](bool){});connector->setParentItem(symbol);connector->setPos(0,0);connector->setData(0,QString::fromStdString(model.id.value()));connector->setData(1,"hierarchical-port");connector->setData(2,QString::fromStdString(activeBlock_->value()));
      connector->setNoConnect(model.internalNc);
      if (model.internalNc)
        connector->setToolTip("Face interne volontairement non connectée (NC)");
      const auto saved=service_.project().presentation.blockPorts.find(model.id);
      if(saved!=service_.project().presentation.blockPorts.end())symbol->setPos(saved->second.position.x,saved->second.position.y);
      else {const int index=model.direction==PortDirection::Input?in++:out++;symbol->setPos(model.direction==PortDirection::Input?-180.0:520.0,40.0+index*64.0);}
      symbol->setRailHighlighted(selectedRail_ == model.internalRail);
      symbol->setData(3, QString::fromStdString(model.internalRail.value()));
      scene_->addItem(symbol);internalBlockPorts[model.internalRail]=symbol;
    }
  }

  std::function<void(ContainerId,std::set<ComponentId>&)> collectContainerMembers=[&](ContainerId id,std::set<ComponentId>&members){const auto&container=service_.project().schematic.containers().at(id);members.insert(container.components.begin(),container.components.end());for(const auto&[childId,child]:service_.project().schematic.containers())if(child.parent==id)collectContainerMembers(childId,members);};
  std::function<void(BlockId,std::set<ComponentId>&)> collectBlockMembers=[&](BlockId id,std::set<ComponentId>&members){const auto&value=service_.project().blocks.at(id);members.insert(value.components.begin(),value.components.end());for(const auto container:value.containers)collectContainerMembers(container,members);for(const auto&[childId,child]:service_.project().blocks)if(child.parent==id)collectBlockMembers(childId,members);};
  int blockIndex=0;
  for(const auto&[blockId,block]:service_.project().blocks)if(block.parent==activeBlock_){
    const auto values=result.blocks.find(blockId);
    const BlockResult empty{};
    const auto& blockResult=values==result.blocks.end()?empty:values->second;
    std::set<ComponentId> effectiveMembers;collectBlockMembers(blockId,effectiveMembers);std::size_t onCount=0;for(const auto componentId:effectiveMembers){const bool on=service_.project().schematic.components().at(componentId).enabled;if(on)++onCount;}
    const bool blockWarning = std::ranges::any_of(result.diagnostics, [&](const auto &diagnostic) {
      return diagnostic.severity == Severity::Warning && diagnostic.entityId == blockId.value();
    });
    const bool blockPowerLimitExceeded = std::ranges::any_of(result.limitViolations, [&](const auto &violation) {
      return violation.entity == LimitEntity::Block && violation.entityId == blockId.value();
    });
    auto visual=CardVisualState::Unpowered;
    if(blockResult.state==EntityState::Error)visual=CardVisualState::Error;
    else if(onCount==0)visual=CardVisualState::Off;
    else if(blockResult.state==EntityState::Powered)visual=blockWarning?CardVisualState::Warning:CardVisualState::Powered;
    else if(blockResult.poweredComponents>0)visual=CardVisualState::Partial;
    const auto type = QString("BLOC • %1/%2 ON • %3").arg(onCount).arg(effectiveMembers.size()).arg(blockSupplySummary(blockResult));
    std::vector<BlockCardPort> cardPorts;for(const auto&p:block.ports)cardPorts.push_back({p.id,QString::fromStdString(p.name),p.direction});
    auto*item=new BlockCardItem({QString::fromStdString(block.name),type,themedIcon(":/icons/resources/block.svg",palette()).pixmap(32,32),visual,blockResult.input.value,blockResult.output.value,blockResult.loss.value},std::move(cardPorts),[this,blockId](QPointF position){updateBlockPosition(blockId,position.x(),position.y());},[this,blockId,empty=effectiveMembers.empty()]{if(empty){openBlockView(blockId);return;}const auto result=service_.toggleBlockEnabled(blockId,std::nullopt);if(!result.accepted)QMessageBox::warning(this,"Bloc",firstDiagnostic(result));else notifyProjectChanged();}, blockPowerLimitExceeded);
    item->setData(0,QString::fromStdString(blockId.value()));item->setData(1,"block");
    const auto layout=service_.project().presentation.blocks.find(blockId);
    if(layout!=service_.project().presentation.blocks.end())item->setPos(layout->second.position.x,layout->second.position.y);else item->setPos(40+blockIndex*300,-180);
    int inputIndex=0,outputIndex=0;
    for(const auto&portModel:block.ports){
      auto*port=new PortGraphicsItem(portModel.direction,[this,blockId,portId=portModel.id](QPointF point){dropBlockPort(blockId,portId,point);},[](bool){});
      port->setParentItem(item);
      const int index=portModel.direction==PortDirection::Input?inputIndex++:outputIndex++;(void)index;
      port->setPos(item->portAnchor(portModel.id));
      port->setNoConnect(portModel.externalNc);
      port->setToolTip(QString::fromStdString(portModel.name) +
                       (portModel.externalNc ? " — Non connecté (NC)" : ""));
      port->setData(0,QString::fromStdString(portModel.id.value()));port->setData(1,"block-port");port->setData(2,QString::fromStdString(blockId.value()));
    }
    blockItems[blockId]=item;
    ++blockIndex;scene_->addItem(item);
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
    for (const auto &blockId : container.blocks)
      if (const auto card = blockItems.find(blockId); card != blockItems.end()) {
        const auto rect = card->second->sceneBoundingRect();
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
    bounds.adjust(-25 - extra,
                  -ContainerFrameItem::TopReservation - extra, 25 + extra,
                  25 + extra);
    containerBounds[id] = bounds;
    return bounds;
  };
  for (const auto &[id, container] :
       service_.project().schematic.containers()) {
    auto bounds = boundsFor(id);
    if (bounds.isNull())
      continue;
    std::optional<double> lossLimit;
    for (const auto &violation : result.limitViolations)
      if (violation.entity == LimitEntity::Container &&
          violation.metric == LimitMetric::ContainerLoss &&
          violation.entityId == id.value()) {
        lossLimit = violation.limit;
        break;
      }
    const auto &containerResult = result.containers.at(id);
    ContainerFrameContent frameContent{
        QString::fromStdString(container.name),
        themedIcon(":/icons/resources/container.svg", palette()).pixmap(24, 24),
        containerResult.input.value, containerResult.output.value,
        containerResult.loss.value, lossLimit};
    std::map<ComponentId, QGraphicsItem *> groupedComponents;
    std::map<BlockId, QGraphicsItem *> groupedBlocks;
    const auto collectCards = [&](auto &&recurse, const ContainerId &current) -> void {
      const auto &group = service_.project().schematic.containers().at(current);
      for (const auto &component : group.components)
        if (items.contains(component))
          groupedComponents.emplace(component, items.at(component));
      for (const auto &block : group.blocks)
        if (blockItems.contains(block))
          groupedBlocks.emplace(block, blockItems.at(block));
      for (const auto &[childId, child] : service_.project().schematic.containers())
        if (child.parent == current)
          recurse(recurse, childId);
    };
    collectCards(collectCards, id);
    auto *frame = new ContainerFrameItem(bounds, std::move(frameContent),
                                          [this, id] {
      const auto members = containerResultMembers(service_.project(), id);
      bool allOn = !members.empty();
      for (auto componentId : members) {
        const auto &component =
            service_.project().schematic.components().at(componentId);
        allOn &= component.enabled;
      }
      auto command = service_.setContainerEnabled(id, !allOn, std::nullopt);
      if (!command.accepted)
        QMessageBox::warning(this, "Conteneur", firstDiagnostic(command));
      refreshScene();
    }, [this, groupedComponents = std::move(groupedComponents),
         groupedBlocks = std::move(groupedBlocks)](QPointF delta) {
      service_.mutate([&](Project &project) {
        for (const auto &[component, card] : groupedComponents) {
          const auto position = card->pos() + delta;
          project.presentation.components[component] = {{position.x(), position.y()}};
        }
        for (const auto &[block, card] : groupedBlocks) {
          const auto position = card->pos() + delta;
          project.presentation.blocks[block] = {{position.x(), position.y()}};
        }
        return OperationResult{};
      });
      refreshScene();
    });
    frame->setData(0, QString::fromStdString(id.value()));
    frame->setData(1, "container");
    int depth = 0;
    auto parent = container.parent;
    while (parent) {
      ++depth;
      parent = service_.project().schematic.containers().at(*parent).parent;
    }
    frame->setZValue(-100 + depth);
    scene_->addItem(frame);
    if (inspectedContainer_ && *inspectedContainer_ == id)
      frame->setSelected(true);
  }

  std::map<RailId, QRectF> railBounds;
  for (const auto &[netId, net] : service_.project().schematic.nets()) {
    if(net.scope!=activeBlock_)continue;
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
              const std::optional<BlockPortId> &blockEndpoint,
              const std::optional<Point> &dangling) -> std::optional<QPointF> {
        if(blockEndpoint){for(const auto&[ownerId,owner]:service_.project().blocks){const auto found=std::ranges::find_if(owner.ports,[&](const auto&p){return p.id==*blockEndpoint;});if(found==owner.ports.end())continue;if(activeBlock_&&*activeBlock_==ownerId&&internalBlockPorts.contains(found->internalRail))return internalBlockPorts.at(found->internalRail)->scenePos();if(blockItems.contains(ownerId))return blockItems.at(ownerId)->mapToScene(blockItems.at(ownerId)->portAnchor(*blockEndpoint));}return{};}
        if (!endpoint) {
          if (!dangling)
            return {};
          return QPointF{dangling->x, dangling->y};
        }
        auto port = service_.project().schematic.ports().find(*endpoint);
        if (port == service_.project().schematic.ports().end()) return {};
        if (!items.contains(port->second.owner)) {
          if(activeBlock_&&internalBlockPorts.contains(netId))return internalBlockPorts.at(netId)->scenePos();
          const auto owner=componentBlocks.find(port->second.owner);
          if(owner==componentBlocks.end()||!blockItems.contains(owner->second))return {};
          const auto&block=service_.project().blocks.at(owner->second);
          const auto published=std::ranges::find_if(block.ports,[&](const auto&value){return value.internalRail==netId;});
          if(published==block.ports.end())return {};
          int index=0;for(const auto&candidate:block.ports){if(candidate.id==published->id)break;if(candidate.direction==published->direction)++index;}
          (void)index;return blockItems.at(owner->second)->mapToScene(blockItems.at(owner->second)->portAnchor(published->id));
        }
        auto point = items[port->second.owner]->sceneBoundingRect().center();
        point.setX(port->second.direction == PortDirection::Output
                       ? items[port->second.owner]->sceneBoundingRect().right()
                       : items[port->second.owner]->sceneBoundingRect().left());
        return point;
      };
      auto startPosition =
               endpointPosition(connectionModel.endpointA,connectionModel.blockEndpointA, layout.danglingA),
           endPosition =
               endpointPosition(connectionModel.endpointB,connectionModel.blockEndpointB, layout.danglingB);
      const bool referenceA = layout.referenceA && (connectionModel.endpointA || connectionModel.blockEndpointA);
      const bool referenceB = layout.referenceB && (connectionModel.endpointB || connectionModel.blockEndpointB);
      if (referenceA)
        startPosition = QPointF{layout.referenceA->x, layout.referenceA->y};
      if (referenceB)
        endPosition = QPointF{layout.referenceB->x, layout.referenceB->y};
      // Give a detached end a visible handle when no saved position exists.
      if (!startPosition && endPosition && !connectionModel.endpointA && !connectionModel.blockEndpointA)
        startPosition = *endPosition + QPointF(-60, -35);
      if (!endPosition && startPosition && !connectionModel.endpointB && !connectionModel.blockEndpointB)
        endPosition = *startPosition + QPointF(60, 35);
      if (!startPosition || !endPosition)
        continue;
      auto start = *startPosition, end = *endPosition;
      auto addReference = [&](int endpoint, QPointF position, QPointF other) {
        const auto name = QString::fromStdString(
            resolvedRailIdentity(service_.project(), netId).value_or(net.name));
        auto *symbol = new RailLabelGraphicsItem(
            name, QString("Renvoi de rail · %1").arg(name), railSelected,
            [this, id = connectionModel.id, endpoint](QPointF moved) {
              service_.setRailReferencePosition(id, endpoint, Point{moved.x(), moved.y()});
              QTimer::singleShot(0, this, [this] { notifyProjectChanged(); });
            }, position.x() <= other.x());
        symbol->setPos(position);
        symbol->setData(0, QString::fromStdString(netId.value()));
        symbol->setData(1, "rail-reference");
        symbol->setData(2, endpoint);
        symbol->setData(3, QString::fromStdString(connectionModel.id.value()));
        scene_->addItem(symbol);
      };
      if (referenceA)
        addReference(0, start, end);
      if (referenceB)
        addReference(1, end, start);
      const std::vector<Point> noWaypoints;
      const auto &waypoints = referenceA || referenceB ? noWaypoints : layout.waypoints;
      bool connectionSelected =
          selectedConnection_ && *selectedConnection_ == connectionModel.id;
      for (int endpoint = 0; endpoint < 2; ++endpoint) {
        bool dangling = endpoint == 0 ? !connectionModel.endpointA&&!connectionModel.blockEndpointA
                                      : !connectionModel.endpointB&&!connectionModel.blockEndpointB;
        if ((dangling || connectionSelected) && !(endpoint == 0 ? referenceA : referenceB)) {
          auto id = connectionModel.id;
          const auto otherPort = endpoint == 0 ? connectionModel.endpointB
                                               : connectionModel.endpointA;
          auto *handle = new EndpointGraphicsItem(
              dangling,
              [this, id, endpoint](QPointF p) { dropEndpoint(id, endpoint, p); },
              [this, otherPort, id](bool active) {
                if (otherPort)
                  highlightCompatiblePorts(*otherPort, active, id);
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
      if (!referenceA && !referenceB) {
        auto &bounds = railBounds[netId];
        bounds = bounds.isNull() ? path.boundingRect() : bounds.united(path.boundingRect());
      }
      auto connectionId = connectionModel.id;
      const auto connectionResult = result.connections.find(connectionModel.id);
      const auto connectionState =
          connectionResult == result.connections.end()
              ? EntityState::Error
              : connectionResult->second.state;
      auto *connection = new ConnectionGraphicsItem(
          path, connectionState, connectionSelected, railSelected,
          [this, connectionId, hasReference = referenceA || referenceB](QPointF point) {
            if (hasReference)
              return;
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
      connection->setData(0,
                          QString::fromStdString(connectionModel.id.value()));
      connection->setData(1, "connection");
      connection->setData(3, QString::fromStdString(netId.value()));
      connection->setZValue(-1);
      scene_->addItem(connection);
      if (connectionSelected)
        connection->setSelected(true);
      if (connectionSelected && !referenceA && !referenceB)
        for (int index = 0; index < static_cast<int>(waypoints.size()); ++index) {
        auto *handle = new WaypointGraphicsItem(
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
    if (!rail.name.empty() && railBounds.contains(railId) && !(activeBlock_&&std::ranges::any_of(service_.project().blocks.at(*activeBlock_).ports,[&](const auto&p){return p.internalRail==railId;}))) {
      const auto railResult = result.rails.find(railId);
      const auto displayedIdentity=resolvedRailIdentity(service_.project(),railId).value_or(rail.name);
      QString tooltip = QString::fromStdString(displayedIdentity);
      if(displayedIdentity!=rail.name)tooltip+=QString("\nRail local : %1").arg(QString::fromStdString(rail.name));
      if (railResult != result.rails.end()) {
        tooltip += QString("\nTension : %1\nPuissance : %2 W")
                       .arg(railResult->second.voltage
                                ? QString("%1 V").arg(
                                      railResult->second.voltage->value, 0, 'g', 8)
                                : QStringLiteral("—"))
                       .arg(railResult->second.power.value, 0, 'g', 8);
      }
      auto *label = new RailLabelGraphicsItem(
          QString::fromStdString(displayedIdentity), tooltip,
          selectedRail_ && *selectedRail_ == railId,
          [this, railId](QPointF position) {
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
      if (selectedRail_ && *selectedRail_ == railId)
        label->setSelected(true);
    }

  updateRailLabelVisibility();

  if (selectedId && items.contains(*selectedId)) {
    items[*selectedId]->setSelected(true);
    showComponentInInspector(*selectedId);
  } else if (inspectedBlock_ && blockItems.contains(*inspectedBlock_)) {
    blockItems[*inspectedBlock_]->setSelected(true); showBlockInInspector(*inspectedBlock_);
  } else if (activeBlock_ && inspectedBlock_ && *activeBlock_==*inspectedBlock_) {
    showBlockInInspector(*inspectedBlock_);
  } else if (inspectedContainer_ &&
             service_.project().schematic.containers().contains(*inspectedContainer_)) {
    showContainerInInspector(*inspectedContainer_);
  } else if (selectedRail_ &&
             service_.project().schematic.nets().contains(*selectedRail_)) {
    showRailInInspector(*selectedRail_);
  } else {
    clearInspector();
  }
  const bool placedObject = placementViewCenter_.has_value();
  // Preserve the viewport at the drop point, including on an empty scene.
  if (placementSceneExtent_) {
    scene_->setSceneRect(placementSceneExtent_->united(scene_->itemsBoundingRect()));
    if (const auto center = std::exchange(placementViewCenter_, std::nullopt))
      view_->centerOn(*center);
  }
  if (const auto pending = std::exchange(entityToReveal_, std::nullopt)) {
    const auto& [id, kind] = *pending;
    const auto sceneItems = scene_->items();
    auto target = std::ranges::find_if(sceneItems, [&](auto* item) {
      return item->isVisible() && item->data(0).toString() == id && item->data(1).toString() == kind
          && item->flags().testFlag(QGraphicsItem::ItemIsSelectable);
    });
    if (target == sceneItems.end() && kind == "rail-label")
      target = std::ranges::find_if(sceneItems, [&](auto* item) {
        return item->data(1).toString() == "connection" && item->data(3).toString() == id;
      });
    if (target != sceneItems.end()) {
      scene_->clearSelection();
      (*target)->setSelected(true);
      view_->ensureVisible(*target);
      if (placedObject) {
        QTimer::singleShot(0, this, [this, id, kind] {
          // Selecting the new card can resize the properties dock.
          const auto selected = scene_->selectedItems();
          if (selected.size() != 1 || selected.front()->data(0).toString() != id ||
              selected.front()->data(1).toString() != kind)
            return;
          const auto center = selected.front()->sceneBoundingRect().center();
          if (!view_->viewport()->rect().contains(view_->mapFromScene(center)))
            view_->centerOn(center);
        });
      }
      if (kind == "rail-label") {
        selectedRail_ = RailId{id.toStdString()};
        selectedConnection_.reset();
        showRailInInspector(*selectedRail_);
      } else {
        updateInspectorFromSelection();
      }
    }
  }
  const auto status = result.status == AnalysisStatus::Incomplete ? "Incomplet"
                      : result.status == AnalysisStatus::Warning  ? "Warning"
                                                                  : "Valide";
  status_->setText(QString("%1 — %2 W — pertes %3 W")
                       .arg(status)
                       .arg(result.totalSourcePower.value)
                       .arg(result.globalLoss.value));
  updateSchematicSelectionActions();
  rebuildModesPanel(bundle.modes);
  rebuildProfilesPanel();
  rebuildBlocksPanel();
  if (scenarioEditorWindow_)
    scenarioEditorWindow_->refresh();
  if (powerAnalysisWindow_ && powerAnalysisWindow_->isVisible())
    powerAnalysisWindow_->refresh();
}

void MainWindow::updateInspectorFromSelection() {
  const auto selected = scene_->selectedItems();
  if(associationBlock_){
    std::optional<BoardAssociationTarget>candidate;
    if(selected.size()==1){const auto kind=selected.front()->data(1).toString();const auto value=selected.front()->data(0).toString().toStdString();if(kind=="component")candidate=ComponentId{value};else if(kind=="container")candidate=ContainerId{value};else if(kind=="block")candidate=BlockId{value};}
    if(candidate){const auto preview=service_.previewBoardAssociation(*associationBlock_,associationReference_,*candidate);if(preview.operation.accepted){associationCandidate_=*candidate;const auto info=service_.describeBoardAssociationTarget(*candidate);QString warning=preview.replacedAssociations.empty()?QString{}:QString(" — remplacera %1 association(s) chevauchante(s)").arg(preview.replacedAssociations.size());associationLabel_->setText(QString("Association de %1 — candidat : %2 · %3%4. Naviguez librement dans les blocs puis validez.").arg(QString::fromStdString(associationReference_),info?QString::fromStdString(info->type):QStringLiteral("Élément"),info?QString::fromStdString(info->path):QString{},warning));associationValidateButton_->setEnabled(true);}else{associationCandidate_.reset();associationLabel_->setText(QString("Association de %1 — %2").arg(QString::fromStdString(associationReference_),firstDiagnostic(preview.operation)));associationValidateButton_->setEnabled(false);}}
  }
  for (auto *item : selected)
    if (item->data(1).toString() == "rail-reference" ||
        item->data(1).toString() == "rail-label") {
      const auto rail = item->data(0).toString();
      selectedRail_ = RailId{rail.toStdString()};
      selectedConnection_.reset();
      for (auto *entry : scene_->items()) {
        if (auto *label = dynamic_cast<RailLabelGraphicsItem *>(entry))
          label->setRailHighlighted(entry->data(0).toString() == rail);
        else if (auto *port = dynamic_cast<HierarchicalPortItem *>(entry))
          port->setRailHighlighted(entry->data(3).toString() == rail);
      }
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
      showContainerInInspector(
          ContainerId{item->data(0).toString().toStdString()});
      return;
    }
  for (auto *item : selected)
    if (item->data(1).toString() == "block") {
      showBlockInInspector(BlockId{item->data(0).toString().toStdString()});
      return;
    }
  for (auto *item : selected)
    if (item->data(1).toString() == "hierarchical-port") {
      showBlockInInspector(BlockId{item->data(2).toString().toStdString()});
      return;
    }
  if (selected.size() != 1 ||
      selected.front()->data(1).toString() != "component") {
    clearInspector();
    return;
  }
  const ComponentId selectedComponent{selected.front()->data(0).toString().toStdString()};
  showComponentInInspector(selectedComponent);
}

void MainWindow::showBlockInInspector(const BlockId&id){
  const auto found=service_.project().blocks.find(id);if(found==service_.project().blocks.end()){clearInspector();return;}
  inspectedComponent_.reset();inspectedContainer_.reset();containerInspectorPanel_->hide();railLabelVisibleEdit_->hide();inspectedRail_.reset();inspectedBlock_=id;const auto&b=found->second;
  inspectorTitle_->setText("Bloc hiérarchique");nameEdit_->setText(QString::fromStdString(b.name));nameEdit_->setEnabled(true);
  enabledEdit_->hide();primaryLabel_->hide();primaryEdit_->hide();secondaryLabel_->hide();secondaryEdit_->hide();efficiencyTable_->hide();lawLabel_->hide();lawExpression_->hide();addEfficiencyPointButton_->hide();removeEfficiencyPointButton_->hide();
  QString text; if(latestAnalysis_&&latestAnalysis_->blocks.contains(id)){const auto&r=latestAnalysis_->blocks.at(id);text=QString("Pin %1 W · Pout %2 W · pertes %3 W · %4\n").arg(r.input.value).arg(r.output.value).arg(r.loss.value).arg(blockSupplySummary(r));}
  text+=QString("%1 composant(s) direct(s), %2 conteneur(s), %3 port(s)\n").arg(b.components.size()).arg(b.containers.size()).arg(b.ports.size());
  for(const auto&p:b.ports){const auto rail=service_.project().schematic.nets().find(p.internalRail);const auto identity=rail==service_.project().schematic.nets().end()?std::optional<std::string>{}:resolvedRailIdentity(service_.project(),p.internalRail);text+=QString("\n%1  %2  → %3").arg(p.direction==PortDirection::Input?"ENTRÉE":"SORTIE",QString::fromStdString(p.name),rail==service_.project().schematic.nets().end()?"?":QString::fromStdString(identity.value_or(rail->second.name)));}
  text+="\n\nDouble-cliquez sur la carte pour ouvrir le bloc. Les ports se déplacent dans la vue interne.";inspectorHint_->setText(text);applyButton_->setEnabled(true);blockInspectorPanel_->show();rebuildBlockInspector();
}

void MainWindow::rebuildBlockInspector(){
  if(!inspectedBlock_||!service_.project().blocks.contains(*inspectedBlock_))return;rebuildingBlockInspector_=true;const auto&id=*inspectedBlock_;const auto&block=service_.project().blocks.at(id);
  const auto* currentPort = blockPortsTable_->item(blockPortsTable_->currentRow(), 0);
  const auto selectedPort = currentPort ? currentPort->data(Qt::UserRole).toString() : QString{};
  blockParentEdit_->clear();blockParentEdit_->addItem("Projet",QString{});for(const auto&[candidateId,candidate]:service_.project().blocks){if(candidateId==id)continue;bool descendant=false;auto parent=candidate.parent;while(parent){if(*parent==id){descendant=true;break;}parent=service_.project().blocks.at(*parent).parent;}if(!descendant)blockParentEdit_->addItem(QString::fromStdString(candidate.name),QString::fromStdString(candidateId.value()));}const auto parentValue=block.parent?QString::fromStdString(block.parent->value()):QString{};blockParentEdit_->setCurrentIndex(std::max(0,blockParentEdit_->findData(parentValue)));
  blockMembersTable_->setRowCount(0);auto addMember=[&](QString name,QString type,QString value,bool checked,bool editable=true){const int row=blockMembersTable_->rowCount();blockMembersTable_->insertRow(row);auto*n=new QTableWidgetItem(name);n->setData(Qt::UserRole,type);n->setData(Qt::UserRole+1,value);blockMembersTable_->setItem(row,0,n);auto*c=new QTableWidgetItem;c->setFlags(editable?(c->flags()|Qt::ItemIsUserCheckable):(c->flags()&~Qt::ItemIsEnabled));c->setCheckState(checked?Qt::Checked:Qt::Unchecked);blockMembersTable_->setItem(row,1,c);};
  for(const auto&[cid,c]:service_.project().schematic.components())addMember(QString::fromStdString(c.name),"component",QString::fromStdString(cid.value()),std::ranges::find(block.components,cid)!=block.components.end());for(const auto&[cid,c]:service_.project().schematic.containers())addMember(QString::fromStdString(c.name),"container",QString::fromStdString(cid.value()),std::ranges::find(block.containers,cid)!=block.containers.end());for(const auto&[childId,child]:service_.project().blocks)if(child.parent==id)addMember(QString("Bloc enfant : %1").arg(QString::fromStdString(child.name)),"child",QString::fromStdString(childId.value()),true,false);
  blockPortsTable_->setRowCount(int(block.ports.size()));for(int row=0;row<int(block.ports.size());++row){const auto&p=block.ports[std::size_t(row)];auto*n=new QTableWidgetItem(QString::fromStdString(p.name));n->setData(Qt::UserRole,QString::fromStdString(p.id.value()));blockPortsTable_->setItem(row,0,n);auto*d=new QTableWidgetItem(p.direction==PortDirection::Input?"Entrée":"Sortie");blockPortsTable_->setItem(row,1,d);const auto rail=service_.project().schematic.nets().find(p.internalRail);const auto identity=rail==service_.project().schematic.nets().end()?std::optional<std::string>{}:resolvedRailIdentity(service_.project(),p.internalRail);auto*r=new QTableWidgetItem(rail==service_.project().schematic.nets().end()?"?":QString::fromStdString(identity.value_or(rail->second.name)));r->setData(Qt::UserRole,QString::fromStdString(p.internalRail.value()));r->setFlags(r->flags()&~Qt::ItemIsEditable);blockPortsTable_->setItem(row,2,r);QString state=p.internalNc&&p.externalNc?"NC interne et externe":p.internalNc?"NC interne":p.externalNc?"NC externe":"OK";if(latestAnalysis_)for(const auto&diag:latestAnalysis_->diagnostics)if(diag.entityId==p.id.value()){state=diag.code=="block.port.unused"?"Inutilisé":diag.code=="block.port.direction"?"Direction incompatible":"Attention";break;}auto*s=new QTableWidgetItem(state);s->setFlags(s->flags()&~Qt::ItemIsEditable);blockPortsTable_->setItem(row,3,s);}
  const auto selected = std::ranges::find(block.ports, selectedPort.toStdString(),
      [](const BlockPort& port) { return port.id.value(); });
  const int row = selected == block.ports.end() ? -1
      : static_cast<int>(std::distance(block.ports.begin(), selected));
  blockPortsTable_->setCurrentCell(row, 0);
  rebuildingBlockInspector_=false;
}

void MainWindow::moveInspectorBlockPort(bool up) {
  if (!inspectedBlock_) return;
  const auto* item = blockPortsTable_->item(blockPortsTable_->currentRow(), 0);
  if (!item) return;
  const auto result = service_.moveBlockPort(
      *inspectedBlock_, BlockPortId{item->data(Qt::UserRole).toString().toStdString()}, up);
  if (!result.accepted) {
    QMessageBox::warning(this, "Port", firstDiagnostic(result));
    return;
  }
  notifyProjectChanged();
}

void MainWindow::addInspectorBlockPort(PortDirection direction){if(!inspectedBlock_)return;QStringList labels;std::vector<RailId> ids;for(const auto&[id,rail]:service_.project().schematic.nets()){labels<<QString::fromStdString(rail.name);ids.push_back(id);}bool ok=false;const auto choice=QInputDialog::getItem(this,"Ajouter un port",direction==PortDirection::Input?"Rail d'entrée":"Rail de sortie",labels,0,false,&ok);if(!ok)return;const int index=labels.indexOf(choice);if(index<0)return;const auto result=service_.addBlockPort(*inspectedBlock_,ids[std::size_t(index)],direction,choice.toStdString());if(!result.accepted)QMessageBox::warning(this,"Port",firstDiagnostic(result));notifyProjectChanged();}
void MainWindow::removeInspectorBlockPort(){if(!inspectedBlock_)return;const int row=blockPortsTable_->currentRow();if(row<0)return;const BlockPortId port{blockPortsTable_->item(row,0)->data(Qt::UserRole).toString().toStdString()};const auto result=service_.deleteBlockPort(*inspectedBlock_,port);if(!result.accepted)QMessageBox::warning(this,"Port",firstDiagnostic(result));notifyProjectChanged();}
void MainWindow::openInspectorBlockPortRail(){const int row=blockPortsTable_->currentRow();if(row<0)return;selectedRail_=RailId{blockPortsTable_->item(row,2)->data(Qt::UserRole).toString().toStdString()};refreshScene();}

void MainWindow::showComponentInInspector(const ComponentId &id) {
  const auto component = service_.project().schematic.components().find(id);
  if (component == service_.project().schematic.components().end()) {
    clearInspector();
    return;
  }
  railLabelVisibleEdit_->hide();
  inspectedRail_.reset();inspectedBlock_.reset();inspectedContainer_.reset();containerInspectorPanel_->hide();blockInspectorPanel_->hide();
  inspectedComponent_ = id;
  const auto &value = component->second;
  inspectorTitle_->setText(componentTypeName(value.spec));
  nameEdit_->setText(QString::fromStdString(value.name));
  enabledEdit_->setText("Actif dans l’état courant");
  enabledEdit_->setChecked(value.enabled);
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
  inspectedContainer_.reset();containerInspectorPanel_->hide();inspectedBlock_.reset();blockInspectorPanel_->hide();
  inspectedRail_ = id;
  const auto &layouts = service_.project().presentation.rails;
  const auto layout = layouts.find(id);
  railLabelVisibleEdit_->setChecked(layout == layouts.end() || layout->second.labelVisible);
  railLabelVisibleEdit_->show();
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
  inspectedContainer_.reset();containerInspectorPanel_->hide();inspectedBlock_.reset();blockInspectorPanel_->hide();
  railLabelVisibleEdit_->hide();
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

void MainWindow::addBlockPortNoConnectAction(QMenu &menu, QGraphicsItem *item) {
  if (!item)
    return;
  const auto kind = item->data(1).toString();
  const bool internal = kind == "hierarchical-port";
  if (!internal && kind != "block-port")
    return;
  const BlockId blockId{item->data(2).toString().toStdString()};
  const BlockPortId portId{item->data(0).toString().toStdString()};
  const auto &project = service_.project();
  const auto block = project.blocks.find(blockId);
  if (block == project.blocks.end())
    return;
  const auto port = std::ranges::find(block->second.ports, portId, &BlockPort::id);
  if (port == block->second.ports.end())
    return;
  const bool marked = internal ? port->internalNc : port->externalNc;
  auto *action = menu.addAction(marked ? "Retirer le marquage NC" : "Marquer comme non connecté (NC)",
                                this, [this, blockId, portId, internal, marked] {
    const auto result = service_.setBlockPortNoConnect(blockId, portId, internal, !marked);
    if (result.accepted)
      notifyProjectChanged();
    else
      QMessageBox::warning(this, "Port de bloc", firstDiagnostic(result));
  });
  action->setEnabled(marked || !blockPortFaceConnected(project, block->second, *port, internal));
  menu.addSeparator();
}

void MainWindow::addRailReferenceActions(QMenu &menu, QGraphicsItem *item) {
  if (!item)
    return;
  const auto kind = item->data(1).toString();
  std::optional<RailId> rail;
  if (kind == "rail-label" || kind == "rail-reference")
    rail = RailId{item->data(0).toString().toStdString()};
  else if (kind == "connection")
    rail = RailId{item->data(3).toString().toStdString()};
  else if (kind == "hierarchical-port" && activeBlock_) {
    const BlockPortId id{item->data(0).toString().toStdString()};
    const auto &ports = service_.project().blocks.at(*activeBlock_).ports;
    const auto port = std::ranges::find(ports, id, &BlockPort::id);
    if (port != ports.end())
      rail = port->internalRail;
  }
  if (!rail)
    return;
  menu.addAction("Reprendre ce rail par renvoi…", this, [this, rail] {
    pendingRailReference_ = rail;
    view_->setFocus();
    statusBar()->showMessage("Cliquez sur le port à raccorder au rail. Échap pour annuler.");
  });
  if (kind == "rail-reference") {
    const ConnectionId connection{item->data(3).toString().toStdString()};
    const int endpoint = item->data(2).toInt();
    menu.addAction("Rétablir le fil", this, [this, connection, endpoint] {
      const auto result = service_.setRailReferencePosition(connection, endpoint, std::nullopt);
      if (result.accepted)
        notifyProjectChanged();
      else
        QMessageBox::warning(this, "Renvoi de rail", firstDiagnostic(result));
    });
  }
  menu.addSeparator();
}

void MainWindow::clearSchematicSelection() {
  if (std::exchange(pendingRailReference_, std::nullopt))
    statusBar()->clearMessage();
  const bool highlighted = selectedRail_.has_value() || selectedConnection_.has_value();
  selectedRail_.reset();
  selectedConnection_.reset();
  scene_->clearSelection();
  clearInspector();
  if (associationBlock_) {
    associationCandidate_.reset();
    associationLabel_->setText(QString("Association de %1 — sélectionnez un composant, un conteneur ou un bloc enfant, puis validez.").arg(QString::fromStdString(associationReference_)));
    associationValidateButton_->setEnabled(false);
  }
  if (highlighted)
    refreshScene();
}

void MainWindow::updateRailLabelVisibility() {
  const QSignalBlocker blocker(scene_);
  const auto &layouts = service_.project().presentation.rails;
  for (auto *item : scene_->items()) {
    if (item->data(1).toString() != "rail-label")
      continue;
    const RailId id{item->data(0).toString().toStdString()};
    const auto layout = layouts.find(id);
    const bool visible = railLabelsVisible_ &&
                         (layout == layouts.end() || layout->second.labelVisible);
    item->setVisible(visible);
    if (visible && selectedRail_ == id)
      item->setSelected(true);
  }
}

void MainWindow::clearInspector() {
  inspectedComponent_.reset();
  inspectedContainer_.reset();
  containerInspectorPanel_->hide();
  inspectedBlock_.reset();
  blockInspectorPanel_->hide();
  railLabelVisibleEdit_->hide();
  inspectedRail_.reset();
  inspectorTitle_->setText("Aucun composant sélectionné");
  nameEdit_->clear();
  enabledEdit_->setChecked(false);
  enabledEdit_->setText("Actif dans l’état courant");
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
  if (inspectedContainer_) {
    applyContainer();
    return;
  }
  if(inspectedBlock_){auto found=service_.project().blocks.find(*inspectedBlock_);if(found==service_.project().blocks.end())return;auto block=found->second;block.name=nameEdit_->text().toStdString();const auto parent=blockParentEdit_->currentData().toString();block.parent=parent.isEmpty()?std::nullopt:std::optional<BlockId>{BlockId{parent.toStdString()}};block.components.clear();block.containers.clear();for(int row=0;row<blockMembersTable_->rowCount();++row){if(blockMembersTable_->item(row,1)->checkState()!=Qt::Checked)continue;const auto type=blockMembersTable_->item(row,0)->data(Qt::UserRole).toString();const auto value=blockMembersTable_->item(row,0)->data(Qt::UserRole+1).toString().toStdString();if(type=="component")block.components.push_back(ComponentId{value});else if(type=="container")block.containers.push_back(ContainerId{value});}for(int row=0;row<blockPortsTable_->rowCount();++row){const BlockPortId pid{blockPortsTable_->item(row,0)->data(Qt::UserRole).toString().toStdString()};auto port=std::ranges::find_if(block.ports,[&](const auto&p){return p.id==pid;});if(port!=block.ports.end()){port->name=blockPortsTable_->item(row,0)->text().toStdString();port->direction=blockPortsTable_->item(row,1)->text().compare("Entrée",Qt::CaseInsensitive)==0?PortDirection::Input:PortDirection::Output;}}const auto result=service_.updateBlock(std::move(block));if(!result.accepted)QMessageBox::warning(this,"Bloc",firstDiagnostic(result));refreshScene();return;}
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
      std::move(component), std::nullopt, enabledEdit_->isChecked());
  if (!result.accepted) {
    QMessageBox::warning(this, "Propriétés", firstDiagnostic(result));
    return;
  }
  refreshScene();
}

void MainWindow::rebuildModesPanel(const std::map<ModeId, PowerW> &powers) {
  const auto powerText = [this](PowerW power) {
    return tr("%1 W").arg(QLocale().toString(power.value, 'g', 6));
  };

  currentModePower_->setText(tr("État courant · %1").arg(
      powerText(latestAnalysis_->totalSourcePower)));
  const QSignalBlocker blocker(modeTable_);
  modeTable_->setRowCount(0);
  int selectedRow = -1;
  for (const auto &[id, mode] : service_.project().modes) {
    const auto row = modeTable_->rowCount();
    modeTable_->insertRow(row);
    auto *name = new QTableWidgetItem(QString::fromStdString(mode.name));
    name->setData(Qt::UserRole, QString::fromStdString(id.value()));
    modeTable_->setItem(row, 0, name);
    const auto power = powers.find(id);
    modeTable_->setItem(row, 1, new QTableWidgetItem(
        power == powers.end() ? QStringLiteral("—")
                              : powerText(power->second)));
    auto *details = new QPushButton(tr("Détails…"), modeTable_);
    details->setObjectName("savedModeDetails");
    connect(details, &QPushButton::clicked, this, [this, id] { showModeDetails(id); });
    modeTable_->setCellWidget(row, 2, details);
    if (selectedMode_ == id)
      selectedRow = row;
  }
  if (selectedRow >= 0)
    modeTable_->selectRow(selectedRow);
  else
    selectedMode_.reset();
  modeActionsButton_->setEnabled(selectedMode_.has_value());
}

void MainWindow::showModeDetails(std::optional<ModeId> id) {
  const auto &project = service_.project();
  const auto mode = id ? project.modes.find(*id) : project.modes.end();
  if (id && mode == project.modes.end())
    return;
  const auto analysis = service_.analyze(id, activeProfile_);
  QDialog dialog(this);
  dialog.setObjectName("modeStateDetails");
  dialog.setWindowTitle(mode == project.modes.end() ? tr("État courant")
                                                   : QString::fromStdString(mode->second.name));
  dialog.resize(650, 500);
  auto *layout = new QVBoxLayout(&dialog);
  auto *search = new QLineEdit(&dialog);
  search->setObjectName("modeDetailsSearch");
  search->setPlaceholderText(tr("Rechercher un élément…"));
  search->setClearButtonEnabled(true);
  layout->addWidget(search);
  auto *tree = new QTreeWidget(&dialog);
  tree->setObjectName("modeDetailsTree");
  tree->setHeaderLabels({tr("Élément"), tr("Commande"), tr("Alimentation")});
  tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
  layout->addWidget(tree, 1);

  // Aggregate command and electrical states separately. OFF members do not
  // contribute to the electrical status of a group.
  enum State { Empty = 0, On = 1, Off = 2, Powered = 4, Unpowered = 8,
               Error = 16, Unknown = 32, UnpoweredNc = 64 };
  const auto setState = [&](QTreeWidgetItem *item, int state) {
    const auto command = state & (On | Off);
    item->setText(1, command == On ? tr("ON") : command == Off ? tr("OFF")
                    : command == (On | Off) ? tr("Mixte") : QStringLiteral("—"));
    QStringList supply;
    switch (state & (Powered | Unpowered)) {
    case Powered: supply << tr("Alimenté"); break;
    case Unpowered: supply << tr("Non alimenté"); break;
    case Powered | Unpowered: supply << tr("Partiellement alimenté"); break;
    }
    if (state & UnpoweredNc)
      supply << tr("Non alimenté (NC)");
    if (state & Error)
      supply << tr("Erreur de calcul");
    if (state & Unknown)
      supply << tr("Indisponible");
    item->setText(2, supply.isEmpty() ? QStringLiteral("—") : supply.join(QStringLiteral(" · ")));
    item->setData(1, Qt::UserRole, state);
  };
  for (const auto &[item, entity] : appendDetailsHierarchy(*tree, project, palette())) {
    if (const auto *componentId = std::get_if<ComponentId>(&entity)) {
      const bool enabled = mode == project.modes.end()
          ? project.schematic.components().at(*componentId).enabled
          : mode->second.states.at(*componentId);
      if (!enabled) {
        setState(item, Off);
        continue;
      }

      int supply = Unknown;
      if (const auto result = analysis.components.find(*componentId); result != analysis.components.end()) {
        switch (result->second.state) {
        case EntityState::Powered: supply = Powered; break;
        case EntityState::Unpowered: supply = result->second.unpoweredByNoConnect ? UnpoweredNc : Unpowered; break;
        case EntityState::Error: supply = Error; break;
        case EntityState::Off: break;
        }
      }
      setState(item, On | supply);
    } else {
      int state = Empty;
      for (int i = 0; i < item->childCount(); ++i)
        state |= item->child(i)->data(1, Qt::UserRole).toInt();
      setState(item, state);
    }
  }

  connectDetailsSearch(search, tree);
  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
  connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  layout->addWidget(buttons);
  dialog.exec();
}

void MainWindow::loadSelectedMode() {
  if (!selectedMode_)
    return;
  const auto result = service_.loadModeIntoCurrentState(*selectedMode_);
  if (!result.accepted)
    QMessageBox::warning(this, tr("Modes"), firstDiagnostic(result));
  else
    notifyProjectChanged();
}

void MainWindow::saveSelectedMode() {
  if (!selectedMode_)
    return;
  const auto id = *selectedMode_;
  const auto &project = service_.project();
  const auto found = project.modes.find(id);
  if (found == project.modes.end())
    return;
  const auto &mode = found->second;
  const auto changed = std::ranges::count_if(project.schematic.components(), [&](const auto &entry) {
    return mode.states.at(entry.first) != entry.second.enabled;
  });
  if (changed == 0) {
    QMessageBox::information(this, tr("Modes"), tr("Le mode correspond déjà à l’état courant."));
    return;
  }

  auto message = tr("Enregistrer l’état courant dans « %1 » ?")
                     .arg(QString::fromStdString(mode.name));
  message += tr("\n%1 état(s) ON/OFF seront mis à jour.").arg(changed);
  const auto scenarios = service_.scenariosUsingMode(id);
  if (!scenarios.empty()) {
    QStringList names;
    for (const auto &scenario : scenarios)
      names << QString::fromStdString(project.scenarios.at(scenario).name);
    message += tr("\n\nScénarios concernés\n• %1").arg(names.join("\n• "));
  }

  QMessageBox confirm(QMessageBox::Question, tr("Enregistrer dans le mode"),
                      message, QMessageBox::Save | QMessageBox::Cancel, this);
  confirm.setTextFormat(Qt::PlainText);
  confirm.setDefaultButton(QMessageBox::Cancel);
  if (confirm.exec() != QMessageBox::Save)
    return;
  const auto result = service_.saveCurrentStateIntoMode(id);
  if (!result.accepted)
    QMessageBox::warning(this, tr("Modes"), firstDiagnostic(result));
  else
    notifyProjectChanged();
}

void MainWindow::createMode() {
  bool accepted = false;
  const auto name =
      QInputDialog::getText(this, "Nouveau mode", "Nom", QLineEdit::Normal,
                            "Nouveau mode", &accepted);
  if (!accepted)
    return;
  const auto id = newId<ModeTag>();
  const auto result = service_.createMode(id, name.toStdString());
  if (!result.accepted) {
    QMessageBox::warning(this, "Modes", firstDiagnostic(result));
    return;
  }
  selectedMode_ = id;
  notifyProjectChanged();
}

void MainWindow::renameMode() {
  if (!selectedMode_)
    return;
  const auto current = service_.project().modes.find(*selectedMode_);
  if (current == service_.project().modes.end())
    return;
  bool accepted = false;
  const auto name =
      QInputDialog::getText(this, "Renommer le mode", "Nom", QLineEdit::Normal,
                            QString::fromStdString(current->second.name), &accepted);
  if (!accepted)
    return;
  const auto result = service_.renameMode(*selectedMode_, name.toStdString());
  if (!result.accepted)
    QMessageBox::warning(this, "Modes", firstDiagnostic(result));
  refreshScene();
}

void MainWindow::deleteMode() {
  if (!selectedMode_)
    return;
  const auto id = *selectedMode_;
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
  selectedMode_.reset();
  refreshScene();
}

void MainWindow::toggleComponent(const ComponentId &id) {
  const auto &component = service_.project().schematic.components().at(id);
  const auto result = service_.setComponentEnabled(id, !component.enabled, std::nullopt);
  if (!result.accepted)
    QMessageBox::warning(this, "Modes", firstDiagnostic(result));
  refreshScene();
}


void MainWindow::rebuildProfilesPanel() {
  const QSignalBlocker blocker(profileTable_);
  profileTable_->setRowCount(1);
  profileTable_->setItem(0, 0, new QTableWidgetItem(tr("Sans profil")));
  int activeRow = 0;
  for (const auto &[id, profile] : service_.project().profiles) {
    const auto row = profileTable_->rowCount();
    profileTable_->insertRow(row);
    auto *name = new QTableWidgetItem(QString::fromStdString(profile.name));
    name->setData(Qt::UserRole, QString::fromStdString(id.value()));
    profileTable_->setItem(row, 0, name);

    auto *details = new QPushButton(tr("Détails…"), profileTable_);
    details->setObjectName("analysisProfileDetails");
    connect(details, &QPushButton::clicked, this, [this, id] { showProfileDetails(id); });
    profileTable_->setCellWidget(row, 1, details);
    if (activeProfile_ == id)
      activeRow = row;
  }
  profileTable_->selectRow(activeRow);
  deleteProfileButton_->setEnabled(activeRow != 0);
}

void MainWindow::showProfileDetails(const ProfileId &id) {
  const auto &project = service_.project();
  const auto found = project.profiles.find(id);
  if (found == project.profiles.end())
    return;
  auto profile = found->second;
  QDialog dialog(this);
  dialog.setObjectName("analysisProfileEditor");
  dialog.setWindowTitle(tr("Détails du profil d’analyse"));
  dialog.resize(850, 540);
  auto *layout = new QVBoxLayout(&dialog);
  auto *form = new QFormLayout;
  auto *name = new QLineEdit(QString::fromStdString(profile.name), &dialog);
  name->setObjectName("analysisProfileName");
  form->addRow(tr("Nom"), name);
  layout->addLayout(form);

  auto *search = new QLineEdit(&dialog);
  search->setObjectName("analysisProfileSearch");
  search->setPlaceholderText(tr("Rechercher un élément…"));
  search->setClearButtonEnabled(true);
  layout->addWidget(search);
  auto *tree = new QTreeWidget(&dialog);
  tree->setObjectName("analysisProfileLimits");
  tree->setHeaderLabels({tr("Élément"), tr("Courant source max. (A)"),
                         tr("Puissance max. (W)"), tr("Pertes max. (W)")});
  tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  for (int column = 1; column < tree->columnCount(); ++column)
    tree->header()->setSectionResizeMode(column, QHeaderView::ResizeToContents);
  tree->setItemDelegate(new ProfileThresholdDelegate(tree));
  tree->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
  layout->addWidget(tree, 1);
  layout->addWidget(new QLabel(tr("Double-cliquez sur une valeur pour la modifier. Une cellule vide désactive la limite."), &dialog));
  connectDetailsSearch(search, tree);

  struct Threshold {
    std::vector<QTreeWidgetItem *> items;
    int column;
    QString initialText;
    std::function<void(std::optional<double>)> assign;
  };
  using ThresholdKey = std::pair<std::optional<DetailEntity>, int>;
  std::map<ThresholdKey, std::size_t> thresholdIndices;
  std::vector<Threshold> thresholds;
  QLocale locale;
  locale.setNumberOptions(QLocale::OmitGroupSeparator | QLocale::RejectGroupSeparator);
  const auto addThreshold = [&](QTreeWidgetItem *item, const ThresholdKey &key,
                                std::optional<double> value,
                                std::function<void(std::optional<double>)> assign) {
    const auto column = key.second;
    const auto [index, inserted] = thresholdIndices.try_emplace(key, thresholds.size());
    if (inserted) {
      const auto text = value ? locale.toString(*value, 'g', 15) : QString{};
      thresholds.push_back({{}, column, text, std::move(assign)});
    }
    auto &threshold = thresholds[index->second];
    threshold.items.push_back(item);
    item->setFlags(item->flags() | Qt::ItemIsEditable);
    item->setData(column, Qt::UserRole, true);
    item->setData(column, Qt::UserRole + 1, int(index->second));
    item->setText(column, threshold.initialText);
  };

  auto *system = new QTreeWidgetItem(tree, {tr("Système")});
  addThreshold(system, {std::nullopt, 2},
               profile.globalLossMax ? std::optional{profile.globalLossMax->value} : std::nullopt,
               [&](const auto value) {
                 profile.globalLossMax = value ? std::optional{PowerW{*value}} : std::nullopt;
               });
  for (const auto &[item, entity] : appendDetailsHierarchy(*tree, project, palette())) {
    std::visit([&](const auto &entityId) {
      using Id = std::decay_t<decltype(entityId)>;
      const auto add = [&](int column, auto &limits) {
        const auto limit = limits.find(entityId);
        using Value = typename std::decay_t<decltype(limits)>::mapped_type;
        addThreshold(item, {entity, column},
                     limit == limits.end() ? std::nullopt : std::optional{limit->second.value},
                     [&limits, entityId](const auto value) {
                       if (value)
                         limits.insert_or_assign(entityId, Value{*value});
                       else
                         limits.erase(entityId);
                     });
      };
      if constexpr (std::is_same_v<Id, ComponentId>) {
        if (std::holds_alternative<SourceSpec>(project.schematic.components().at(entityId).spec)) {
          add(1, profile.sourceCurrentMax);
          add(2, profile.sourcePowerMax);
        }
        add(3, profile.componentLossMax);
      } else if constexpr (std::is_same_v<Id, ContainerId>) {
        add(3, profile.containerLossMax);
      } else {
        add(3, profile.blockLossMax);
      }
    }, entity);
  }
  for (const auto &row : thresholds)
    for (auto *item : row.items)
      for (int column = 1; column < tree->columnCount(); ++column)
        if (!item->data(column, Qt::UserRole).toBool())
          item->setText(column, QStringLiteral("—"));

  // A block can also be listed under a results container. Both rows edit
  // the same threshold, keyed by its stable entity identifier.
  connect(tree, &QTreeWidget::itemChanged, &dialog, [tree, &thresholds](QTreeWidgetItem *item, int column) {
    if (!item->data(column, Qt::UserRole).toBool())
      return;
    const auto &threshold = thresholds.at(item->data(column, Qt::UserRole + 1).toInt());
    const QSignalBlocker blocker(tree);
    for (auto *alias : threshold.items)
      alias->setText(column, item->text(column));
  });

  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
  layout->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
    if (name->text().trimmed().isEmpty()) {
      QMessageBox::warning(&dialog, tr("Profil d’analyse"), tr("Saisissez un nom pour le profil."));
      name->setFocus();
      return;
    }
    auto candidate = profile;
    // Parse all changed values before applying edits to the local draft.
    std::vector<std::pair<std::size_t, std::optional<double>>> changes;
    for (std::size_t i = 0; i < thresholds.size(); ++i) {
      const auto &threshold = thresholds[i];
      auto *item = threshold.items.front();
      const auto text = item->text(threshold.column).trimmed();
      if (text == threshold.initialText)
        continue;
      if (text.isEmpty()) {
        changes.emplace_back(i, std::nullopt);
        continue;
      }
      bool valid = false;
      auto value = locale.toDouble(text, &valid);
      if (!valid)
        value = text.toDouble(&valid);
      if (!valid || !std::isfinite(value) || value < 0) {
        search->clear();
        tree->setCurrentItem(item, threshold.column);
        tree->scrollToItem(item);
        QMessageBox::warning(&dialog, tr("Profil d’analyse"),
                             tr("Saisissez une limite positive ou nulle, ou laissez la cellule vide."));
        return;
      }
      changes.emplace_back(i, value);
    }
    profile.name = name->text().trimmed().toStdString();
    for (const auto &[index, value] : changes)
      thresholds[index].assign(value);
    const auto result = service_.updateProfile(profile);
    if (!result.accepted) {
      profile = std::move(candidate);
      QMessageBox::warning(&dialog, tr("Profil d’analyse"), firstDiagnostic(result));
      return;
    }
    dialog.accept();
  });
  if (dialog.exec() == QDialog::Accepted)
    notifyProjectChanged();
}

void MainWindow::createProfile() {
  bool accepted = false;
  const auto name = QInputDialog::getText(this, tr("Nouveau profil"), tr("Nom"),
                                         QLineEdit::Normal, tr("Nouveau profil"), &accepted).trimmed();
  if (!accepted || name.isEmpty())
    return;
  const auto id = newId<ProfileTag>();
  const auto result = service_.createProfile(id, name.toStdString());
  if (!result.accepted) {
    QMessageBox::warning(this, tr("Profils"), firstDiagnostic(result));
    return;
  }
  activeProfile_ = id;
  notifyProjectChanged();
}

void MainWindow::deleteProfile() {
  if (!activeProfile_)
    return;
  const auto id = *activeProfile_;
  const auto found = service_.project().profiles.find(id);
  if (found == service_.project().profiles.end())
    return;
  if (QMessageBox::question(this, tr("Supprimer le profil"),
          tr("Supprimer le profil « %1 » ?").arg(QString::fromStdString(found->second.name)),
          QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
    return;

  const auto result = service_.deleteProfile(id);
  if (!result.accepted) {
    QMessageBox::warning(this, tr("Profils"), firstDiagnostic(result));
    return;
  }
  activeProfile_.reset();
  notifyProjectChanged();
}

void MainWindow::createContainer() {
  std::vector<ComponentId> members;
  std::vector<ContainerId> children;
  std::vector<BlockId> blocks;
  for (auto *item : scene_->selectedItems()) {
    if (item->data(1).toString() == "component")
      members.emplace_back(item->data(0).toString().toStdString());
    else if (item->data(1).toString() == "container")
      children.emplace_back(item->data(0).toString().toStdString());
    else if (item->data(1).toString() == "block")
      blocks.emplace_back(item->data(0).toString().toStdString());
  }
  if (members.empty() && children.empty() && blocks.empty()) {
    QMessageBox::information(
        this, "Conteneur",
        "Sélectionnez au moins un composant, un bloc ou un conteneur.");
    return;
  }
  bool accepted = false;
  auto name = QInputDialog::getText(this, "Nouveau conteneur", "Nom",
                                    QLineEdit::Normal, "Conteneur", &accepted);
  if (!accepted)
    return;
  Container container{
      newId<ContainerTag>(), name.toStdString(), {}, std::move(members), std::move(blocks)};
  auto id = container.id;
  auto result =
      service_.createContainer(std::move(container), std::move(children), 0.0,
                               activeBlock_);
  if (!result.accepted) {
    QMessageBox::warning(this, "Conteneur", firstDiagnostic(result));
    return;
  }
  inspectedComponent_.reset();
  inspectedBlock_.reset();
  railLabelVisibleEdit_->hide();
  inspectedRail_.reset();
  inspectedContainer_ = id;
  refreshScene();
}

void MainWindow::showContainerInInspector(const ContainerId &id) {
  const auto found = service_.project().schematic.containers().find(id);
  if (found == service_.project().schematic.containers().end()) {
    clearInspector();
    return;
  }
  const QSignalBlocker membersBlocker(containerMembers_);
  const QSignalBlocker enabledBlocker(containerEnabled_);
  inspectedComponent_.reset();
  inspectedBlock_.reset();
  railLabelVisibleEdit_->hide();
  inspectedRail_.reset();
  inspectedContainer_ = id;
  blockInspectorPanel_->hide();
  containerInspectorPanel_->show();
  inspectorTitle_->setText("CONTENEUR");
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
  inspectorHint_->clear();
  applyButton_->setEnabled(true);
  containerMembers_->setRowCount(0);
  containerParent_->clear();
  containerParent_->addItem("Aucun", QString{});
  containerResult_->clear();
  const auto &container = found->second;
  for (const auto &[id, parent] : service_.project().schematic.containers())
    if (id != *inspectedContainer_)
      containerParent_->addItem(QString::fromStdString(parent.name),
                                QString::fromStdString(id.value()));
  if (container.parent) {
    auto index = containerParent_->findData(
        QString::fromStdString(container.parent->value()));
    if (index >= 0)
      containerParent_->setCurrentIndex(index);
  }
  auto layout =
      service_.project().presentation.containers.find(*inspectedContainer_);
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
  for (const auto &[id, block] : service_.project().blocks) {
    if (block.parent != activeBlock_)
      continue;
    const auto row = containerMembers_->rowCount();
    containerMembers_->insertRow(row);
    auto *name = new QTableWidgetItem(QString("Bloc · %1").arg(QString::fromStdString(block.name)));
    name->setFlags(name->flags() & ~Qt::ItemIsEditable);
    auto *member = new QTableWidgetItem;
    member->setData(Qt::UserRole, QString::fromStdString(id.value()));
    member->setData(Qt::UserRole + 1, true);
    member->setFlags((member->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsEditable);
    member->setCheckState(std::ranges::find(container.blocks, id) != container.blocks.end()
                              ? Qt::Checked : Qt::Unchecked);
    containerMembers_->setItem(row, 0, name);
    containerMembers_->setItem(row, 1, member);
  }
  const auto descendants = containerResultMembers(service_.project(), *inspectedContainer_);
  int onCount = 0;
  for (auto id : descendants) {
    const auto &component = service_.project().schematic.components().at(id);
    if (component.enabled)
      ++onCount;
  }
  containerEnabled_->setCheckState(
      onCount == 0                                      ? Qt::Unchecked
      : onCount == static_cast<int>(descendants.size()) ? Qt::Checked
                                                        : Qt::PartiallyChecked);
  if (latestAnalysis_) {
    const auto values = latestAnalysis_->containers.find(*inspectedContainer_);
    if (values != latestAnalysis_->containers.end())
      containerResult_->setText(QString("Pin %1 W — Pout %2 W — pertes %3 W")
                                    .arg(values->second.input.value, 0, 'g', 6)
                                    .arg(values->second.output.value, 0, 'g', 6)
                                    .arg(values->second.loss.value, 0, 'g', 6));
  }
}

void MainWindow::applyContainer() {
  if (!inspectedContainer_)
    return;
  auto container =
      service_.project().schematic.containers().at(*inspectedContainer_);
  container.name = nameEdit_->text().toStdString();
  auto parent = containerParent_->currentData().toString();
  container.parent =
      parent.isEmpty()
          ? std::optional<ContainerId>{}
          : std::optional<ContainerId>{ContainerId{parent.toStdString()}};
  container.components.clear();
  container.blocks.clear();
  for (int row = 0; row < containerMembers_->rowCount(); ++row) {
    const auto *item = containerMembers_->item(row, 1);
    if (!item || item->checkState() != Qt::Checked)
      continue;
    const auto id = item->data(Qt::UserRole).toString().toStdString();
    if (item->data(Qt::UserRole + 1).toBool())
      container.blocks.emplace_back(id);
    else
      container.components.emplace_back(id);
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
  if (!inspectedContainer_)
    return;
  auto result = service_.deleteContainer(*inspectedContainer_);
  if (!result.accepted) {
    QMessageBox::warning(this, "Conteneur", firstDiagnostic(result));
    return;
  }
  inspectedContainer_.reset();
  refreshScene();
}

void MainWindow::promoteContainerToBlock() {
  if (!inspectedContainer_) return;
  const auto name = QString::fromStdString(
      service_.project().schematic.containers().at(*inspectedContainer_).name);
  if (QMessageBox::question(this, "Convertir en bloc",
                            QString("Convertir « %1 » en bloc hiérarchique et créer automatiquement ses ports ?").arg(name))
      != QMessageBox::Yes) return;
  const auto result = service_.promoteContainerToBlock(*inspectedContainer_, activeBlock_);
  if (!result.operation.accepted) {
    QMessageBox::warning(this, "Conversion en bloc", firstDiagnostic(result.operation));
    return;
  }
  inspectedContainer_.reset();
  openBlockView(result.blockId);
  statusBar()->showMessage(QString("Bloc créé avec %1 port(s)").arg(result.createdPorts.size()), 4000);
  notifyProjectChanged();
}

void MainWindow::promoteSelectedRailToBlockPort(PortDirection direction) {
  if (!activeBlock_ || !selectedRail_) return;
  const auto& rail = service_.project().schematic.nets().at(*selectedRail_);
  bool accepted = false;
  const auto name = QInputDialog::getText(this, "Port de bloc", "Nom du port",
                                          QLineEdit::Normal,
                                          QString::fromStdString(rail.name), &accepted);
  if (!accepted || name.trimmed().isEmpty()) return;
  const auto result = service_.addBlockPort(*activeBlock_, *selectedRail_, direction,
                                            name.trimmed().toStdString());
  if (!result.accepted) QMessageBox::warning(this, "Port de bloc", firstDiagnostic(result));
  else notifyProjectChanged();
}

void MainWindow::removeSelectedRailBlockPort() {
  if (!activeBlock_ || !selectedRail_) return;
  const auto& ports = service_.project().blocks.at(*activeBlock_).ports;
  const auto found = std::ranges::find_if(ports, [&](const auto& port) { return port.internalRail == *selectedRail_; });
  if (found == ports.end()) {
    QMessageBox::information(this, "Port de bloc", "Ce rail n’est pas publié comme port.");
    return;
  }
  if (QMessageBox::question(this, "Retirer le port", "Retirer ce port de la frontière du bloc ?") != QMessageBox::Yes) return;
  const auto result = service_.deleteBlockPort(*activeBlock_, found->id);
  if (!result.accepted) QMessageBox::warning(this, "Port de bloc", firstDiagnostic(result));
  else notifyProjectChanged();
}

void MainWindow::renameSelectedRailBlockPort() {
  if (!activeBlock_ || !selectedRail_) return;
  const auto& ports = service_.project().blocks.at(*activeBlock_).ports;
  const auto found = std::ranges::find_if(ports, [&](const auto& port) { return port.internalRail == *selectedRail_; });
  if (found == ports.end()) {
    QMessageBox::information(this, "Port de bloc", "Ce rail n’est pas publié comme port.");
    return;
  }
  bool accepted = false;
  const auto name = QInputDialog::getText(this, "Renommer le port", "Nom",
                                          QLineEdit::Normal,
                                          QString::fromStdString(found->name), &accepted);
  if (!accepted || name.trimmed().isEmpty()) return;
  auto port = *found; port.name = name.trimmed().toStdString();
  const auto result = service_.updateBlockPort(*activeBlock_, std::move(port));
  if (!result.accepted) QMessageBox::warning(this, "Port de bloc", firstDiagnostic(result));
  else notifyProjectChanged();
}

void MainWindow::synchronizeActiveBlockPorts() {
  std::optional<BlockId> block = activeBlock_;
  if (blockTree_ && blockTree_->currentItem()) {
    const auto value = blockTree_->currentItem()->data(0, Qt::UserRole).toString();
    if (!value.isEmpty()) block = BlockId{value.toStdString()};
  }
  if (!block) {
    QMessageBox::information(this, "Ports de bloc", "Sélectionnez ou ouvrez un bloc.");
    return;
  }
  const auto answer = QMessageBox::question(
      this, "Synchroniser les ports",
      "Ajouter les ports manquants ? Choisissez Oui pour retirer aussi les ports devenus inutiles, Non pour les conserver.",
      QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, QMessageBox::No);
  if (answer == QMessageBox::Cancel) return;
  const auto result = service_.synchronizeBlockPorts(*block, answer == QMessageBox::Yes);
  if (!result.accepted) QMessageBox::warning(this, "Ports de bloc", firstDiagnostic(result));
  else notifyProjectChanged();
}

void MainWindow::rebuildBlocksPanel(){if(!blockTree_)return;const auto projectName=service_.project().name.empty()?QStringLiteral("Projet"):QString::fromStdString(service_.project().name);if(schematicTabs_&&schematicTabs_->count()>0)schematicTabs_->setTabText(0,projectName);const QSignalBlocker blocker(blockTree_);blockTree_->clear();auto*root=new QTreeWidgetItem(blockTree_,{projectName});std::map<BlockId,QTreeWidgetItem*>items;std::function<QTreeWidgetItem*(BlockId)>add=[&](BlockId id){if(items.contains(id))return items.at(id);const auto&block=service_.project().blocks.at(id);auto*parent=block.parent?add(*block.parent):root;auto*item=new QTreeWidgetItem(parent,{QString::fromStdString(block.name)});item->setData(0,Qt::UserRole,QString::fromStdString(id.value()));if(block.board)item->setText(0,item->text(0)+QStringLiteral("  [ODB++]"));items[id]=item;return item;};for(const auto&[id,block]:service_.project().blocks){Q_UNUSED(block);add(id);}root->setExpanded(true);}

void MainWindow::createEmptyBlock() {
  bool accepted = false;
  const auto name = QInputDialog::getText(this, "Créer un bloc vide", "Nom du bloc",
                                         QLineEdit::Normal, {}, &accepted).trimmed();
  if (!accepted || name.isEmpty())
    return;

  const HierarchicalBlock block{newId<BlockTag>(), name.toStdString(), activeBlock_};
  auto preview = std::make_unique<BlockCardItem>(
      ComponentCardContent{name, "BLOC", themedIcon(":/icons/resources/block.svg", palette()).pixmap(32, 32),
                           CardVisualState::Off},
      std::vector<BlockCardPort>{}, nullptr, nullptr);
  beginObjectPlacement(std::move(preview), [this, block](Point position) {
    const auto result = service_.createBlock(block, position);
    if (result.accepted)
      entityToReveal_ = std::pair{QString::fromStdString(block.id.value()), QStringLiteral("block")};
    return result;
  });
}

void MainWindow::createBlock(){const auto name=QInputDialog::getText(this,"Nouveau bloc","Nom du bloc").trimmed();if(name.isEmpty())return;std::vector<ComponentId>components;std::vector<ContainerId>containers;std::vector<BlockId>children;for(auto*item:scene_->selectedItems()){const auto kind=item->data(1).toString();const auto id=item->data(0).toString().toStdString();if(kind=="component")components.emplace_back(id);else if(kind=="container")containers.emplace_back(id);else if(kind=="block")children.emplace_back(id);}const auto result=service_.createBlockFromSelection(name.toStdString(),activeBlock_,std::move(components),std::move(containers),std::move(children));if(!result.operation.accepted){QMessageBox::warning(this,"Bloc",firstDiagnostic(result.operation));return;}openBlockView(result.blockId);notifyProjectChanged();QTimer::singleShot(250,this,[this]{view_->fitContent();});statusBar()->showMessage(QString("Bloc créé avec %1 port(s)").arg(result.createdPorts.size()),4000);}

void MainWindow::importOdbForSelectedBlock(){
  QString value=inspectedBlock_?QString::fromStdString(inspectedBlock_->value()):QString{};
  if(value.isEmpty()&&blockTree_&&blockTree_->currentItem())
    value=blockTree_->currentItem()->data(0,Qt::UserRole).toString();
  if(value.isEmpty()){
    QMessageBox::information(this,"ODB++","Sélectionnez d'abord un bloc.");
    return;
  }
  const BlockId id{value.toStdString()};
  const auto path=QFileDialog::getOpenFileName(
      this,"Importer une archive ODB++",{},
      "Archives ZIP (*.zip);;Tous les fichiers (*)");
  if(path.isEmpty())return;

  auto*progress=new QProgressDialog(
      QString("Lecture et analyse de %1…\nCette opération peut prendre du temps pour une carte complexe.")
          .arg(QFileInfo(path).fileName()),QString{},0,100,this);
  progress->setWindowTitle("Import ODB++ en cours");
  progress->setWindowModality(Qt::WindowModal);
  progress->setCancelButton(nullptr);
  progress->setMinimumDuration(0);
  progress->setAutoClose(false);
  progress->setAutoReset(false);
  progress->setValue(0);
  progress->show();

  auto*watcher=new QFutureWatcher<persistence::OdbImportResult>(this);
  connect(watcher,&QFutureWatcher<persistence::OdbImportResult>::finished,this,
          [this,watcher,progress,id]{
    progress->close();
    progress->deleteLater();
    auto imported=watcher->result();
    watcher->deleteLater();
    if(!imported.board){
      QMessageBox::warning(this,"Import ODB++",imported.error);
      return;
    }
    if(!service_.project().blocks.contains(id)){
      QMessageBox::warning(this,"Import ODB++",
                           "Le bloc cible n'existe plus. La carte n'a pas été attachée.");
      return;
    }
    const auto archiveHash=QString::fromStdString(imported.board->sourceSha256);
    QString archiveError;
    if (!projectArchives_->store(archiveHash, imported.archiveBytes, &archiveError)) {
      QMessageBox::warning(this, "Import ODB++", archiveError);
      return;
    }
    const auto componentCount=imported.board->components.size();
    const auto layerCount=imported.board->layers.size();
    const auto result=service_.replaceBlockBoard(id,std::move(*imported.board));
    if(!result.operation.accepted){
      QMessageBox::warning(this,"Import ODB++",firstDiagnostic(result.operation));
      return;
    }
    QStringList changes;
    if(!result.addedReferences.empty())
      changes<<QString("%1 référence(s) ajoutée(s)").arg(result.addedReferences.size());
    if(!result.removedReferences.empty())
      changes<<QString("%1 référence(s) supprimée(s)").arg(result.removedReferences.size());
    if(!result.modifiedReferences.empty())
      changes<<QString("%1 référence(s) modifiée(s)").arg(result.modifiedReferences.size());
    if(!result.removedAssociations.empty())
      changes<<QString("%1 association(s) perdue(s)").arg(result.removedAssociations.size());
    QString message=QString("%1 composants et %2 couches importés.")
                        .arg(componentCount).arg(layerCount);
    if(!changes.isEmpty())message+="\n\nRéimport :\n• "+changes.join("\n• ");
    if(!imported.warnings.isEmpty())
      message+="\n\nÀ vérifier :\n• "+imported.warnings.join("\n• ");
    QMessageBox::information(this,"Import ODB++",message);
    notifyProjectChanged();
    openBoardView(id);
  });
  watcher->setFuture(QtConcurrent::run([path,progress]{
    const auto update=[progress](const QString&stage,int percent){
      QMetaObject::invokeMethod(progress,[progress,stage,percent]{
        progress->setLabelText(stage);
        progress->setValue(percent);
      },Qt::QueuedConnection);
    };
    return persistence::OdbImporter::readArchive(path,update);
  }));
}
void MainWindow::cleanSelectedBlockBoard(){QString value=inspectedBlock_?QString::fromStdString(inspectedBlock_->value()):QString{};if(value.isEmpty()&&blockTree_&&blockTree_->currentItem())value=blockTree_->currentItem()->data(0,Qt::UserRole).toString();const BlockId id{value.toStdString()};if(value.isEmpty()||!service_.project().blocks.contains(id)||!service_.project().blocks.at(id).board){QMessageBox::information(this,"ODB++","Le bloc sélectionné ne possède pas de carte.");return;}openBoardView(id);boardViewWindow_->openConfiguration();}

void MainWindow::removeOdbFromSelectedBlock(){
  QString value=inspectedBlock_?QString::fromStdString(inspectedBlock_->value()):QString{};
  if(value.isEmpty()&&blockTree_&&blockTree_->currentItem())
    value=blockTree_->currentItem()->data(0,Qt::UserRole).toString();
  const BlockId id{value.toStdString()};
  const auto blockIt=service_.project().blocks.find(id);
  if(value.isEmpty()||blockIt==service_.project().blocks.end()||!blockIt->second.board){
    QMessageBox::information(this,"ODB++","Le bloc sélectionné ne possède pas de carte.");
    return;
  }
  const auto&board=*blockIt->second.board;
  const auto source=board.sourceFileName.empty()?QStringLiteral("la carte importée"):QString::fromStdString(board.sourceFileName);
  const auto question=QString(
      "Détacher %1 du bloc « %2 » ?\n\n"
      "%3 référence(s), %4 couche(s) et %5 association(s) seront retirées du projet.\n"
      "Les composants et les connexions du power budget ne seront pas modifiés.")
      .arg(source,QString::fromStdString(blockIt->second.name))
      .arg(board.components.size()).arg(board.layers.size())
      .arg(board.associations.size());
  if(QMessageBox::warning(this,"Détacher la carte ODB++",question,
                          QMessageBox::Yes|QMessageBox::No,
                          QMessageBox::No)!=QMessageBox::Yes)
    return;
  const auto result=service_.setBlockBoard(id,std::nullopt);
  if(!result.accepted){
    QMessageBox::warning(this,"ODB++",firstDiagnostic(result));
    return;
  }
  if(associationBlock_&&*associationBlock_==id){
    associationBlock_.reset();associationCandidate_.reset();
    associationReference_.clear();associationBanner_->hide();
  }
  notifyProjectChanged();
  if(boardViewWindow_&&!boardViewWindow_->activeBlock())boardViewWindow_->hide();
}

void MainWindow::openBoardView(std::optional<BlockId> preferred) {
  if (!preferred) {
    preferred = inspectedBlock_;
    if (!preferred && blockTree_ && blockTree_->currentItem()) {
      const auto value = blockTree_->currentItem()->data(0, Qt::UserRole).toString();
      if (!value.isEmpty()) preferred = BlockId{value.toStdString()};
    }
  }
  if (!boardViewWindow_)
    boardViewWindow_ = new BoardViewWindow(
        service_, [this](BlockId block, std::string reference) { beginBoardAssociation(block, std::move(reference)); },
        [this] { notifyProjectChanged(); }, this, projectArchives_);
  boardViewWindow_->refresh(preferred);
  if (!boardViewWindow_->activeBlock()) {
    QMessageBox::information(this, "ODB++", "Aucun bloc ne possède de carte ODB++.");
    return;
  }
  boardViewWindow_->show();
  boardViewWindow_->raise();
  boardViewWindow_->activateWindow();
  // Fit once the window and its splitter have their visible dimensions.
  QTimer::singleShot(0, boardViewWindow_, &BoardViewWindow::fitBoard);
}

void MainWindow::beginBoardAssociation(BlockId block,std::string reference){associationBlock_=block;associationReference_=std::move(reference);associationCandidate_.reset();associationLabel_->setText(QString("Association de %1 — sélectionnez un composant, un conteneur ou un bloc enfant, puis validez.").arg(QString::fromStdString(associationReference_)));associationValidateButton_->setEnabled(false);associationBanner_->show();openBlockView(block);raise();activateWindow();}

void MainWindow::finishBoardAssociation(bool validate){if(!associationBlock_)return;const auto block=*associationBlock_;const auto reference=associationReference_;if(validate){if(!associationCandidate_)return;const auto preview=service_.previewBoardAssociation(block,reference,*associationCandidate_);if(!preview.operation.accepted){QMessageBox::warning(this,"Association",firstDiagnostic(preview.operation));return;}bool replace=true;if(!preview.replacedAssociations.empty()){QStringList values;for(const auto&value:preview.replacedAssociations)values<<QString::fromStdString(value);replace=QMessageBox::question(this,"Remplacer les associations ?","Les associations suivantes seront remplacées :\n• "+values.join("\n• ")+"\n\nContinuer ?")==QMessageBox::Yes;}if(!replace)return;const auto result=service_.associateBoardTarget(block,reference,*associationCandidate_,true);if(!result.operation.accepted){QMessageBox::warning(this,"Association",firstDiagnostic(result.operation));return;}notifyProjectChanged();}associationBlock_.reset();associationCandidate_.reset();associationReference_.clear();associationBanner_->hide();if(boardViewWindow_){boardViewWindow_->refresh(block,QString::fromStdString(reference));boardViewWindow_->show();boardViewWindow_->raise();boardViewWindow_->activateWindow();}}

void MainWindow::calculate() { refreshScene(); }

void MainWindow::notifyProjectChanged() {
  if (placeObject_)
    cancelObjectPlacement();
  refreshScene();
  if (boardViewWindow_ && boardViewWindow_->isVisible())
    boardViewWindow_->refresh();
  if (scenarioEditorWindow_)
    scenarioEditorWindow_->refresh();
  if (powerAnalysisWindow_ && powerAnalysisWindow_->isVisible())
    powerAnalysisWindow_->refresh();
}

void MainWindow::openScenarioEditor() {
  scenarioEditorWindow_->refresh();
  scenarioEditorWindow_->show();
  scenarioEditorWindow_->raise();
  scenarioEditorWindow_->activateWindow();
  scenarioWindowAction_->setChecked(true);
}

void MainWindow::openPowerAnalysis(std::optional<ScenarioId> scenario,
                                   std::optional<ProfileId> profile) {
  powerAnalysisWindow_->refresh(scenario, profile);
  powerAnalysisWindow_->show();
  powerAnalysisWindow_->raise();
  powerAnalysisWindow_->activateWindow();
  analysisWindowAction_->setChecked(true);
}

void MainWindow::fitDiagram() { view_->fitContent(); }
void MainWindow::resetDiagramZoom() { view_->resetZoom(); }

void MainWindow::rememberRecentFile(const QString &file) {
  const QString normalized = QFileInfo(file).absoluteFilePath();
  if (normalized.isEmpty())
    return;
  QSettings settings;
  auto files = settings.value("recentProjects").toStringList();
  files.removeAll(normalized);
  files.prepend(normalized);
  while (files.size() > 10)
    files.removeLast();
  settings.setValue("recentProjects", files);
  settings.setValue("recentProject", normalized);
  rebuildRecentFilesMenu();
}

void MainWindow::rebuildRecentFilesMenu() {
  recentFilesMenu_->clear();
  QSettings settings;
  auto files = settings.value("recentProjects").toStringList();
  const auto legacy = settings.value("recentProject").toString();
  if (!legacy.isEmpty() && !files.contains(legacy))
    files.prepend(legacy);
  QStringList existing;
  for (const auto &file : files) {
    const QString normalized = QFileInfo(file).absoluteFilePath();
    if (normalized.endsWith(".pbt", Qt::CaseInsensitive) && QFileInfo::exists(normalized) && !existing.contains(normalized))
      existing.push_back(normalized);
    if (existing.size() == 10)
      break;
  }
  settings.setValue("recentProjects", existing);
  for (int index = 0; index < existing.size(); ++index) {
    const QFileInfo info(existing[index]);
    const QString text = QString("&%1 %2 — %3")
                             .arg(index + 1)
                             .arg(info.fileName(), info.absolutePath());
    recentFilesMenu_->addAction(text, this,
                                [this, file = existing[index]] {
                                  openRecent(file);
                                });
  }
  if (!existing.isEmpty()) {
    recentFilesMenu_->addSeparator();
    recentFilesMenu_->addAction("Effacer la liste", this, [this] {
      QSettings settings;
      settings.remove("recentProjects");
      settings.remove("recentProject");
      rebuildRecentFilesMenu();
    });
  }
  recentFilesMenu_->setEnabled(!existing.isEmpty());
}

void MainWindow::openRecent(const QString &file) {
  autosave();
  loadProjectFile(file, true);
}

bool MainWindow::confirmProjectReplacement() {
  if (!service_.isModified())
    return true;

  const auto choice = QMessageBox::warning(
      this, "Modifications non sauvegardées",
      "Le projet contient des modifications non sauvegardées. "
      "Voulez-vous les sauvegarder avant de créer un nouveau projet ?",
      QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
      QMessageBox::Save);
  if (choice == QMessageBox::Cancel)
    return false;
  if (choice == QMessageBox::Save) {
    save();
    return !service_.isModified();
  }
  if (!currentFile_.isEmpty())
    discardAutosave(currentFile_);
  return true;
}

void MainWindow::newProject() {
  if (!confirmProjectReplacement())
    return;

  ++projectLoadGeneration_;
  domain::Project project;
  project.name = "Nouveau projet";
  if (boardViewWindow_) boardViewWindow_->close();
  pendingRailReference_.reset();
  if (placeObject_)
    cancelObjectPlacement();
  placementSceneExtent_.reset();
  placementViewCenter_.reset();
  scene_->setSceneRect(QRectF{});
  service_.replaceProject(std::move(project), false);
  currentFile_.clear();
  lastAutosaveSerial_ = service_.changeSerial();
  inspectedComponent_.reset();
  railLabelVisibleEdit_->hide();
  inspectedRail_.reset();
  selectedConnection_.reset();
  selectedRail_.reset();
  selectedMode_.reset();
  activeProfile_.reset();
  inspectedContainer_.reset();
  activeBlock_.reset();
  while (schematicTabs_->count() > 1) schematicTabs_->removeTab(1);
  schematicTabs_->setCurrentIndex(0);
  latestAnalysis_.reset();
  view_->resetZoom();
  scenarioEditorWindow_->refresh();
  powerAnalysisWindow_->refresh();
  refreshScene();
  setWindowTitle("Power Budget Tool V2");
  statusBar()->showMessage("Nouveau projet créé", 3000);
}

void MainWindow::save() {
  if (currentFile_.isEmpty())
    saveAs();
  else
    saveToFile(currentFile_);
}

void MainWindow::saveAs() {
  QFileDialog dialog(this, "Enregistrer sous");
  dialog.setObjectName("saveProjectAsDialog");
  dialog.setAcceptMode(QFileDialog::AcceptSave);
  dialog.setNameFilter("Power Budget (*.pbt)");
  dialog.setDefaultSuffix("pbt");
  if (!currentFile_.isEmpty())
    dialog.selectFile(currentFile_);
  if (dialog.exec() != QDialog::Accepted)
    return;
  const auto path = dialog.selectedFiles().value(0);
  if (!path.endsWith(".pbt", Qt::CaseInsensitive)) {
    QMessageBox::warning(this, "Sauvegarde", "Choisissez un nom de fichier avec l’extension .pbt.");
    return;
  }
  saveToFile(path);
}

void MainWindow::saveToFile(const QString &path) {
  const auto destination = QFileInfo(path).absoluteFilePath();
  std::optional<Project> namedProject;
  if (isDefaultProjectName(service_.project().name)) {
    namedProject = service_.project();
    namedProject->name = projectNameFromFile(destination).toStdString();
  }
  const auto &project = namedProject ? *namedProject : service_.project();
  QString error;
  if (!persistence::ProjectBundle::save(project, *projectArchives_, destination, &error)) {
    QMessageBox::critical(this, "Sauvegarde", error);
    return;
  }
  if (namedProject) {
    service_.mutate([&](Project &current) {
      current.name = namedProject->name;
      return OperationResult{};
    });
  }
  if (!currentFile_.isEmpty() && QFileInfo(currentFile_).absoluteFilePath() != destination)
    discardAutosave(currentFile_);
  currentFile_ = destination;
  discardAutosave(currentFile_);
  service_.markSaved();
  lastAutosaveSerial_ = service_.changeSerial();
  rememberRecentFile(currentFile_);
  rebuildBlocksPanel();
  setWindowTitle("Power Budget Tool V2");
  statusBar()->showMessage("Projet sauvegardé", 3000);
}

void MainWindow::open() {
  autosave();
  const auto file = QFileDialog::getOpenFileName(this, "Ouvrir", {},
                                                 "Power Budget (*.pbt)");
  if (file.isEmpty())
    return;
  loadProjectFile(file, true);
}

void MainWindow::saveUiState() {
  QSettings settings;
  settings.setValue("ui/layout/v1/main/geometry", saveGeometry());
  settings.setValue("ui/layout/v1/main/state", saveState(1));
  settings.setValue("ui/layout/v1/scenarios/visible",
                    scenarioEditorWindow_->isVisible());
  settings.setValue("ui/layout/v1/analysis/visible",
                    powerAnalysisWindow_->isVisible());
  settings.setValue("ui/layout/v2/main/savedModesHeader",
                    modeTable_->horizontalHeader()->saveState());
  settings.setValue("ui/layout/v1/main/efficiencyHeader",
                    efficiencyTable_->horizontalHeader()->saveState());
  settings.setValue("ui/layout/v1/main/containerMembersHeader",
                    containerMembers_->horizontalHeader()->saveState());
  scenarioEditorWindow_->saveUiState();
  powerAnalysisWindow_->saveUiState();
}

void MainWindow::restoreUiState() {
  QSettings settings;
  if (const auto geometry = settings.value("ui/layout/v1/main/geometry").toByteArray();
      !geometry.isEmpty())
    restoreGeometry(geometry);
  ensureWindowOnAvailableScreen(this);
  if (const auto state = settings.value("ui/layout/v1/main/state").toByteArray();
      !state.isEmpty())
    restoreState(state, 1);
  const auto restoreHeader = [&settings](QTableWidget *table,
                                          const QString &key) {
    const auto state = settings.value(key).toByteArray();
    if (!state.isEmpty())
      table->horizontalHeader()->restoreState(state);
  };
  restoreHeader(modeTable_, "ui/layout/v2/main/savedModesHeader");
  restoreHeader(efficiencyTable_, "ui/layout/v1/main/efficiencyHeader");
  restoreHeader(containerMembers_,
                "ui/layout/v1/main/containerMembersHeader");
  powerAnalysisWindow_->restoreUiState();
  if (settings.value("ui/layout/v1/scenarios/visible", false).toBool())
    openScenarioEditor();
  if (settings.value("ui/layout/v1/analysis/visible", false).toBool())
    openPowerAnalysis();
}

void MainWindow::resetUiState() {
  QSettings settings;
  settings.remove("ui/layout/v1");
  showNormal();
  resize(1200, 720);
  for (auto *dock : managedDocks_)
    dock->show();
  addDockWidget(Qt::LeftDockWidgetArea, managedDocks_[1]);
  addDockWidget(Qt::RightDockWidgetArea, managedDocks_[0]);
  addDockWidget(Qt::RightDockWidgetArea, managedDocks_[2]);
  addDockWidget(Qt::RightDockWidgetArea, managedDocks_[3]);
  tabifyDockWidget(managedDocks_[0], managedDocks_[2]);
  tabifyDockWidget(managedDocks_[0], managedDocks_[3]);
  managedDocks_[0]->raise();
  scenarioEditorWindow_->resetUiState();
  powerAnalysisWindow_->resetUiState();
  scenarioEditorWindow_->hide();
  powerAnalysisWindow_->hide();
  scenarioWindowAction_->setChecked(false);
  analysisWindowAction_->setChecked(false);
}

void MainWindow::autosave() {
  setWindowTitle(
      QString("Power Budget Tool V2%1").arg(service_.isModified() ? " *" : ""));
  if (currentFile_.isEmpty() || !service_.isModified() ||
      lastAutosaveSerial_ == service_.changeSerial())
    return;
  const auto path = QFileInfo(currentFile_).absoluteFilePath();
  const auto serial = service_.changeSerial();
  if (const auto previous = autosaveJobs_.value(path)) {
    if (previous->serial == serial) return;
    const std::lock_guard lock(previous->commitMutex);
    previous->canceled = true;
  }

  auto job = std::make_shared<AutosaveJob>();
  job->serial = serial;
  auto* watcher = new QFutureWatcher<QString>(this);
  watcher->setObjectName("projectAutosaveWatcher");
  job->watcher = watcher;
  autosaveJobs_.insert(path, job);
  connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, job, path] {
    const auto error = watcher->result();
    watcher->deleteLater();
    if (autosaveJobs_.value(path) != job) return;
    autosaveJobs_.remove(path);
    if (QFileInfo(currentFile_).absoluteFilePath() == path) {
      if (error.isEmpty()) {
        lastAutosaveSerial_ = job->serial;
        statusBar()->showMessage("Sauvegarde automatique effectuée", 2000);
      } else {
        closingAfterAutosave_ = false;
        statusBar()->showMessage("Échec de la sauvegarde automatique : " + error, 5000);
      }
    }
    if (closingAfterAutosave_ && autosaveJobs_.isEmpty()) close();
  });
  watcher->setFuture(QtConcurrent::run(
      [project = service_.project(), archives = projectArchives_, path, job] {
    QString error;
    if (!persistence::ProjectBundle::save(project, *archives,
            persistence::ProjectBundle::autosavePath(path), &error, [job](QSaveFile& file) {
              const std::lock_guard lock(job->commitMutex);
              return !job->canceled && file.commit();
            }) && error.isEmpty())
      error = "Le fichier de récupération n’a pas pu être publié.";
    return error;
  }));
}

void MainWindow::discardAutosave(const QString &path) {
  if (const auto job = autosaveJobs_.take(QFileInfo(path).absoluteFilePath())) {
    const std::lock_guard lock(job->commitMutex);
    job->canceled = true;
  }
  persistence::ProjectBundle::discardAutosave(path);
}

bool MainWindow::loadProjectFile(const QString &file, bool offerRecovery) {
  if (const auto pending = autosaveJobs_.value(QFileInfo(file).absoluteFilePath())) {
    connect(pending->watcher, &QFutureWatcher<QString>::finished, this,
            [this, file, offerRecovery] { loadProjectFile(file, offerRecovery); },
            Qt::SingleShotConnection);
    return false;
  }
  QString path = file;
  bool recovered = false;
  if (offerRecovery && persistence::ProjectBundle::hasAutosave(file)) {
    const auto choice = QMessageBox::question(
        this, "Récupération disponible",
        "Une sauvegarde automatique plus récente ou non validée existe. "
        "Voulez-vous la récupérer ?",
        QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel,
        QMessageBox::Yes);
    if (choice == QMessageBox::Cancel)
      return false;
    if (choice == QMessageBox::Yes) {
      path = persistence::ProjectBundle::autosavePath(file);
      recovered = true;
    } else
      discardAutosave(file);
  }
  const auto generation = ++projectLoadGeneration_;
  const auto serial = service_.changeSerial();
  auto archives = std::make_shared<persistence::ProjectArchives>();
  auto* watcher = new QFutureWatcher<persistence::LoadResult>(this);
  statusBar()->showMessage("Ouverture du projet…");
  connect(watcher, &QFutureWatcher<persistence::LoadResult>::finished, this,
          [this, watcher, generation, serial, file, recovered, archives] {
    auto result = watcher->future().takeResult();
    watcher->deleteLater();
    if (generation != projectLoadGeneration_) return;
    if (serial != service_.changeSerial()) {
      statusBar()->showMessage("Ouverture annulée : le projet courant a été modifié.", 5000);
      return;
    }
    finishProjectLoad(file, recovered, std::move(result), archives);
  });
  watcher->setFuture(QtConcurrent::run([path, archives] {
    return persistence::ProjectBundle::load(path, *archives);
  }));
  return true;
}

void MainWindow::finishProjectLoad(const QString& file, bool recovered,
                                   persistence::LoadResult result,
                                   std::shared_ptr<persistence::ProjectArchives> archives) {
  statusBar()->clearMessage();
  if (!result.project) {
    QMessageBox::critical(this, recovered ? "Récupération" : "Ouverture",
                          result.error);
    return;
  }
  if (isDefaultProjectName(result.project->name))
    result.project->name = projectNameFromFile(file).toStdString();
  if (boardViewWindow_) {
    boardViewWindow_->close();
    delete std::exchange(boardViewWindow_, nullptr);
  }
  projectArchives_ = std::move(archives);
  pendingRailReference_.reset();
  if (placeObject_)
    cancelObjectPlacement();
  placementSceneExtent_.reset();
  placementViewCenter_.reset();
  scene_->setSceneRect(QRectF{});
  const auto repaired = result.removedOrphanConnections;
  service_.replaceProject(std::move(*result.project), recovered || repaired > 0);
  currentFile_ = file;
  lastAutosaveSerial_ = (recovered || repaired > 0) ? 0 : service_.changeSerial();
  rememberRecentFile(file);
  inspectedComponent_.reset();
  railLabelVisibleEdit_->hide();
  inspectedRail_.reset();
  selectedConnection_.reset();
  selectedRail_.reset();
  selectedMode_.reset();
  activeProfile_.reset();
  inspectedContainer_.reset();
  activeBlock_.reset();
  while (schematicTabs_->count() > 1) schematicTabs_->removeTab(1);
  schematicTabs_->setCurrentIndex(0);
  view_->resetZoom();
  scenarioEditorWindow_->refresh();
  refreshScene();
  if (repaired > 0) {
    auto message = repaired == 1
        ? QStringLiteral("Une connexion sans raccord a été supprimée.")
        : QString("Connexions sans raccord supprimées (%1).").arg(repaired);
    if (recovered)
      message.prepend("Sauvegarde automatique récupérée. ");
    message += " Enregistrez le projet pour conserver la réparation.";
    statusBar()->showMessage(message, 15000);
  } else if (recovered) {
    statusBar()->showMessage(
        "Sauvegarde automatique récupérée — sauvegardez pour la valider", 8000);
  }
}

void MainWindow::recoverAutosaveAtStartup() {
  QSettings settings;
  QString file = settings.value("recentProject").toString();
  if (file.isEmpty())
    file = settings.value("recentProjects").toStringList().value(0);
  if (!file.isEmpty() && persistence::ProjectBundle::hasAutosave(file))
    loadProjectFile(file, true);
}

void MainWindow::closeEvent(QCloseEvent *event) {
  autosave();
  if (!autosaveJobs_.isEmpty()) {
    closingAfterAutosave_ = true;
    event->ignore();
    return;
  }
  closingAfterAutosave_ = false;
  ++projectLoadGeneration_;
  saveUiState();
  QMainWindow::closeEvent(event);
}

void MainWindow::changeEvent(QEvent *event) {
  QMainWindow::changeEvent(event);
  if (event->type() != QEvent::PaletteChange)
    return;
  for (auto *action : themedActions_) {
    const auto path = action->property("pbtIconPath").toString();
    if (!path.isEmpty())
      action->setIcon(themedIcon(path, palette()));
  }
  if (recalculationTimer_)
    refreshScene();
}

bool MainWindow::eventFilter(QObject *object, QEvent *event) {
  if (pendingRailReference_ && event->type() == QEvent::MouseButtonPress &&
      object == view_->viewport()) {
    auto *mouse = static_cast<QMouseEvent *>(event);
    if (mouse->button() == Qt::LeftButton && !mouse->modifiers()) {
      for (auto *item : view_->items(mouse->position().toPoint())) {
        if (item->data(1).toString() != "port")
          continue;
        const PortId id{item->data(0).toString().toStdString()};
        const auto port = service_.project().schematic.ports().find(id);
        if (port == service_.project().schematic.ports().end())
          break;
        auto position = item->scenePos();
        position.rx() += port->second.direction == PortDirection::Input ? -46 : 46;
        const auto result = service_.connectViaRailReference(
            *pendingRailReference_, id, {position.x(), position.y()});
        if (result.accepted) {
          statusBar()->clearMessage();
          if (std::exchange(pendingRailReference_, std::nullopt))
      statusBar()->clearMessage();
          notifyProjectChanged();
        } else {
          QMessageBox::warning(this, "Renvoi de rail", firstDiagnostic(result));
        }
        return true;
      }
    }
  }
  if (object == scenarioEditorWindow_)
    scenarioWindowAction_->setChecked(event->type() == QEvent::Show ||
                                      (event->type() != QEvent::Hide &&
                                       scenarioEditorWindow_->isVisible()));
  if (object == powerAnalysisWindow_)
    analysisWindowAction_->setChecked(event->type() == QEvent::Show ||
                                      (event->type() != QEvent::Hide &&
                                       powerAnalysisWindow_->isVisible()));
  return QMainWindow::eventFilter(object, event);
}

} // namespace pbt::presentation
