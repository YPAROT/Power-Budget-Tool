// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "presentation/power_analysis_window.h"
#include <set>
#include "domain/display_labels.h"
#include "persistence/xlsx_exporter.h"
#include "presentation/navigable_graphics_view.h"
#include "presentation/ui_state.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QFileDialog>
#include <QFutureWatcher>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsTextItem>
#include <QGraphicsView>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QSettings>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent>
#include <algorithm>
#include <cmath>
#include <ranges>

namespace pbt::presentation {
namespace {
using namespace domain;
QString statusName(AnalysisStatus s) {
  return s == AnalysisStatus::Incomplete ? "Incomplet"
         : s == AnalysisStatus::Warning  ? "Warning"
                                         : "Valide";
}
bool isPort(PowerSeriesEntity entity) {
  return entity == PowerSeriesEntity::Port || entity == PowerSeriesEntity::BlockPort;
}
QString portGroupName(PortDirection direction) {
  return direction == PortDirection::Input ? "Entrées" : "Sorties";
}
QString portDisplayName(const std::string &name) {
  if (name == "input") return "Entrée";
  if (name == "output") return "Sortie";
  return QString::fromStdString(name);
}
QString seriesUnit(PowerSeriesMetric metric) {
  return metric == PowerSeriesMetric::Current ? "A" : "W";
}
QString metricName(PowerSeriesMetric m) {
  if (m == PowerSeriesMetric::Current) return "Courant";
  return m == PowerSeriesMetric::Input    ? "Pin"
         : m == PowerSeriesMetric::Output ? "Pout"
         : m == PowerSeriesMetric::Loss   ? "Pertes"
                                          : "Puissance";
}
QString limitMetricName(LimitMetric m) {
  switch (m) {
  case LimitMetric::SystemPower:
    return "Puissance système";
  case LimitMetric::SourcePower:
    return "Puissance source";
  case LimitMetric::SourceCurrent:
    return "Courant source";
  case LimitMetric::ComponentLoss:
    return "Pertes composant";
  case LimitMetric::ContainerLoss:
    return "Pertes conteneur";
  case LimitMetric::BlockLoss:
    return "Pertes bloc";
  }
  return "Mesure";
}
QString limitUnit(LimitMetric m) {
  return m == LimitMetric::SourceCurrent ? "A" : "W";
}
Qt::PenStyle metricStyle(PowerSeriesMetric m) {
  if (m == PowerSeriesMetric::Current) return Qt::DashLine;
  return m == PowerSeriesMetric::Output ? Qt::DashDotLine
         : m == PowerSeriesMetric::Loss ? Qt::DotLine
                                        : Qt::SolidLine;
}
double niceCeiling(double v) {
  if (!std::isfinite(v) || v <= 0)
    return 1;
  const double p = std::pow(10.0, std::floor(std::log10(v))), n = v / p;
  return (n <= 1 ? 1 : n <= 2 ? 2 : n <= 5 ? 5 : 10) * p;
}
double niceStep(double value) {
  if (!std::isfinite(value) || value <= 0)
    return 1;
  const double power = std::pow(10.0, std::floor(std::log10(value)));
  const double normalized = value / power;
  return (normalized <= 1 ? 1 : normalized <= 2 ? 2 : normalized <= 5 ? 5 : 10) *
         power;
}
QPen cosmeticPen(const QColor &color, qreal width = 1,
                 Qt::PenStyle style = Qt::SolidLine) {
  QPen pen(color, width, style);
  pen.setCosmetic(true);
  return pen;
}
QGraphicsTextItem *addFixedText(QGraphicsScene *scene, const QString &text,
                                QPointF position,
                                const QColor &color = QColor{}) {
  auto *item = scene->addText(text);
  item->setFlag(QGraphicsItem::ItemIgnoresTransformations);
  if (color.isValid())
    item->setDefaultTextColor(color);
  item->setPos(position);
  item->setAcceptedMouseButtons(Qt::NoButton);
  return item;
}
QString legendPrefix(PowerSeriesMetric metric) {
  if (metric == PowerSeriesMetric::Current) return QStringLiteral("— —");
  return metric == PowerSeriesMetric::Output ? QStringLiteral("— · —")
         : metric == PowerSeriesMetric::Loss ? QStringLiteral("·····")
                                              : QStringLiteral("━━━━");
}
RgbColor defaultColor(const PowerEntityKey &key) {
  const auto token = QString::number(int(key.entity)) + "|" +
                     QString::fromStdString(key.entityId);
  quint32 hash = 2166136261u;
  for (auto c : token)
    hash = (hash ^ c.unicode()) * 16777619u;
  const auto color = QColor::fromHsv(int(hash % 360), 170, 190);
  return {color.red(), color.green(), color.blue()};
}
QColor toColor(RgbColor c) { return {c.red, c.green, c.blue}; }
QIcon colorIcon(RgbColor color) {
  QPixmap pixmap(14, 14);
  pixmap.fill(Qt::transparent);
  QPainter painter(&pixmap);
  painter.setPen(QColor("#606060"));
  painter.setBrush(toColor(color));
  painter.drawRect(0, 0, 13, 13);
  return QIcon(pixmap);
}
} // namespace

PowerAnalysisWindow::PowerAnalysisWindow(application::ProjectService &service,
                                         QWidget *parent,
                                         std::function<void(std::string)> revealInSchematic)
    : QMainWindow(parent), service_(service) {
  setWindowFlag(Qt::Window, true);
  setObjectName("powerAnalysisWindow");
  setWindowTitle("Analyse de puissance");
  setAttribute(Qt::WA_QuitOnClose, false);
  resize(1250, 760);
  auto *central = new QWidget(this);
  auto *root = new QVBoxLayout(central);
  setCentralWidget(central);
  auto *selectors = new QHBoxLayout;
  scenarioSelector_ = new QComboBox(this);
  scenarioSelector_->setObjectName("analysisScenarioSelector");
  profileSelector_ = new QComboBox(this);
  profileSelector_->setObjectName("analysisProfileSelector");
  snapshotSelector_ = new QComboBox(this);
  auto *createSnapshotButton = new QPushButton("Créer instantané", this);
  auto *deleteSnapshotButton = new QPushButton("Supprimer instantané", this);
  auto *exportButton = new QPushButton("Exporter XLSX…", this);
  selectors->addWidget(new QLabel("Scénario", this));
  selectors->addWidget(scenarioSelector_, 1);
  selectors->addWidget(new QLabel("Profil", this));
  selectors->addWidget(profileSelector_, 1);
  selectors->addWidget(new QLabel("Référence", this));
  selectors->addWidget(snapshotSelector_, 1);
  selectors->addWidget(createSnapshotButton);
  selectors->addWidget(deleteSnapshotButton);
  selectors->addWidget(exportButton);
  root->addLayout(selectors);
  splitter_ = new QSplitter(Qt::Horizontal, central);
  splitter_->setObjectName("analysisSplitter");
  auto *choicesPanel = new QWidget(splitter_);
  auto *choices = new QVBoxLayout(choicesPanel);
  auto *treeTools = new QHBoxLayout;
  entitySearch_ = new QLineEdit(choicesPanel);
  entitySearch_->setObjectName("analysisEntitySearch");
  entitySearch_->setPlaceholderText("Rechercher un objet…");
  auto *expandButton = new QPushButton("Tout développer", choicesPanel);
  expandButton->setObjectName("analysisExpandAllButton");
  auto *collapseButton = new QPushButton("Tout replier", choicesPanel);
  collapseButton->setObjectName("analysisCollapseAllButton");
  auto *revealButton = new QPushButton("Développer jusqu’à la sélection", choicesPanel);
  revealButton->setObjectName("analysisRevealButton");
  auto *schematicButton = new QPushButton("Révéler dans le schéma", choicesPanel);
  schematicButton->setObjectName("analysisRevealInSchematicButton");
  schematicButton->setEnabled(false);
  treeTools->addWidget(entitySearch_, 1);
  treeTools->addWidget(expandButton);
  treeTools->addWidget(collapseButton);
  treeTools->addWidget(revealButton);
  treeTools->addWidget(schematicButton);
  choices->addLayout(treeTools);
  auto *entityFilters = new QHBoxLayout;
  showComponents_ = new QCheckBox("Composants", choicesPanel);
  showContainers_ = new QCheckBox("Blocs / conteneurs", choicesPanel);
  showPorts_ = new QCheckBox("Ports", choicesPanel);
  for (auto *filter : {showComponents_, showContainers_, showPorts_}) {
    filter->setChecked(true);
    entityFilters->addWidget(filter);
  }
  choices->addLayout(entityFilters);
  entityTree_ = new QTreeWidget(choicesPanel);
  entityTree_->setObjectName("analysisEntityTree");
  entityTree_->setColumnCount(2);
  entityTree_->setHeaderLabels({"Objet", "Couleur"});
  entityTree_->header()->setSectionResizeMode(0, QHeaderView::Interactive);
  entityTree_->header()->setSectionResizeMode(1, QHeaderView::Interactive);
  entityTree_->header()->setStretchLastSection(false);
  entityTree_->setColumnWidth(0, 230);
  entityTree_->setColumnWidth(1, 70);
  entityTree_->setIconSize({14, 14});
  entityTree_->setMinimumWidth(310);
  choices->addWidget(entityTree_, 1);
  auto *measures = new QGroupBox("Mesures des blocs, conteneurs et composants", this);
  auto *measureLayout = new QHBoxLayout(measures);
  inputMeasure_ = new QCheckBox("Pin", measures);
  outputMeasure_ = new QCheckBox("Pout", measures);
  lossMeasure_ = new QCheckBox("Pertes", measures);
  measureLayout->addWidget(inputMeasure_);
  measureLayout->addWidget(outputMeasure_);
  measureLayout->addWidget(lossMeasure_);
  choices->addWidget(measures);
  auto *portMeasures = new QGroupBox("Mesures des ports", this);
  auto *portLayout = new QHBoxLayout(portMeasures);
  portPowerMeasure_ = new QCheckBox("Puissance (W)", portMeasures);
  portCurrentMeasure_ = new QCheckBox("Courant (A)", portMeasures);
  portPowerMeasure_->setObjectName("analysisPortPower");
  portCurrentMeasure_->setObjectName("analysisPortCurrent");
  portLayout->addWidget(portPowerMeasure_);
  portLayout->addWidget(portCurrentMeasure_);
  choices->addWidget(portMeasures);
  auto *chartPanel = new QWidget(splitter_);
  auto *chartLayout = new QHBoxLayout(chartPanel);
  chartLayout->setContentsMargins(0, 0, 0, 0);
  chartSplitter_ = new QSplitter(Qt::Horizontal, chartPanel);
  chartSplitter_->setObjectName("analysisChartSplitter");
  chartScene_ = new QGraphicsScene(this);
  chartView_ = new NavigableGraphicsView(
      chartScene_, NavigableGraphicsView::Mode::HorizontalTimeline,
      chartSplitter_);
  chartView_->setObjectName("powerChartView");
  chartView_->setRenderHint(QPainter::Antialiasing);
  legend_ = new QListWidget(chartSplitter_);
  legend_->setObjectName("powerChartLegend");
  legend_->setMinimumWidth(140);
  legend_->setMaximumWidth(420);
  legend_->setSelectionMode(QAbstractItemView::NoSelection);
  chartSplitter_->addWidget(chartView_);
  chartSplitter_->addWidget(legend_);
  chartSplitter_->setStretchFactor(0, 1);
  chartSplitter_->setStretchFactor(1, 0);
  chartSplitter_->setSizes({700, 220});
  chartLayout->addWidget(chartSplitter_);
  splitter_->addWidget(choicesPanel);
  splitter_->addWidget(chartPanel);
  splitter_->setStretchFactor(0, 0);
  splitter_->setStretchFactor(1, 1);
  splitter_->setSizes({330, 900});
  root->addWidget(splitter_, 1);
  violations_ = new QLabel(this);
  violations_->setObjectName("analysisIssues");
  violations_->setTextFormat(Qt::RichText);
  violations_->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::LinksAccessibleByKeyboard);
  canRevealInSchematic_ = bool(revealInSchematic);
  connect(violations_, &QLabel::linkActivated, this, [this, revealInSchematic](const QString& link) {
    bool ok = false;
    const auto index = link.toULongLong(&ok);
    if (revealInSchematic && ok && index < issueTargets_.size())
      revealInSchematic(issueTargets_[index]);
  });
  violations_->setWordWrap(true);
  root->addWidget(violations_);
  trends_ = new QLabel(this);
  trends_->setWordWrap(true);
  root->addWidget(trends_);
  chartView_->setViewportChangedCallback([this](QRectF) {
    if (!rebuildingChart_ && !fitOnNextChart_)
      rebuildChart();
  });
  auto *viewMenu = menuBar()->addMenu("Affichage");
  viewMenu->addAction("Afficher toute la durée", chartView_,
                      &NavigableGraphicsView::fitContent);
  connect(
      scenarioSelector_, &QComboBox::currentIndexChanged, this, [this](int i) {
        if (rebuilding_)
          return;
        scenario_ =
            i < 0
                ? std::nullopt
                : std::optional<ScenarioId>{ScenarioId{
                      scenarioSelector_->itemData(i).toString().toStdString()}};
        fitOnNextChart_ = true;
        rebuildEntities();
        rebuildMeasures();
        rebuildChart();
        rebuildTrends();
      });
  connect(
      profileSelector_, &QComboBox::currentIndexChanged, this, [this](int i) {
        if (rebuilding_)
          return;
        profile_ =
            i <= 0
                ? std::nullopt
                : std::optional<ProfileId>{ProfileId{
                      profileSelector_->itemData(i).toString().toStdString()}};
        scheduleCalculation();
      });
  connect(
      snapshotSelector_, &QComboBox::currentIndexChanged, this, [this](int i) {
        if (rebuilding_)
          return;
        snapshot_ =
            i <= 0
                ? std::nullopt
                : std::optional<SnapshotId>{SnapshotId{
                      snapshotSelector_->itemData(i).toString().toStdString()}};
        rebuildTrends();
      });
  connect(entityTree_, &QTreeWidget::itemChanged, this,
          [this](auto *item, int column) { changeEntity(item, column); });
  connect(entityTree_, &QTreeWidget::itemClicked, this,
          [this](auto *item, int column) {
            if (column != 1 || !scenario_ || !itemKeys_.contains(item))
              return;
            auto style = styleFor(itemKeys_.at(item));
            const auto chosen = QColorDialog::getColor(
                toColor(style.color), this, "Couleur de l'objet");
            if (!chosen.isValid())
              return;
            style.color = {chosen.red(), chosen.green(), chosen.blue()};
            service_.setPowerEntityStyle(*scenario_, itemKeys_.at(item), style);
            rebuildEntities();
            rebuildChart();
          });
  connect(entitySearch_, &QLineEdit::textChanged, this,
          [this] { applyEntityFilters(); });
  for (auto *filter : {showComponents_, showContainers_, showPorts_})
    connect(filter, &QCheckBox::toggled, this,
            [this] { applyEntityFilters(); });
  connect(expandButton, &QPushButton::clicked, entityTree_,
          &QTreeWidget::expandAll);
  connect(collapseButton, &QPushButton::clicked, this, [this] {
    entityTree_->collapseAll();
    if (entityTree_->topLevelItemCount())
      entityTree_->topLevelItem(0)->setExpanded(true);
  });
  connect(revealButton, &QPushButton::clicked, this,
          [this] { revealCurrentEntity(); });
  const auto selectedComponent = [this]() -> std::optional<ComponentId> {
    const auto item = itemKeys_.find(entityTree_->currentItem());
    if (item == itemKeys_.end()) return std::nullopt;
    const auto& key = item->second;
    if (key.entity == PowerSeriesEntity::Port)
      return service_.project().schematic.ports().at(PortId{key.entityId}).owner;
    if (key.entity != PowerSeriesEntity::Component && key.entity != PowerSeriesEntity::Source)
      return std::nullopt;
    return ComponentId{key.entityId};
  };
  connect(entityTree_, &QTreeWidget::currentItemChanged, this,
          [schematicButton, selectedComponent, available = bool(revealInSchematic)] {
    schematicButton->setEnabled(available && selectedComponent().has_value());
  });
  connect(schematicButton, &QPushButton::clicked, this,
          [selectedComponent, reveal = std::move(revealInSchematic)] {
    if (const auto id = selectedComponent(); id && reveal) reveal(id->value());
  });
  connect(inputMeasure_, &QCheckBox::toggled, this,
          [this](bool v) { changeMeasure(PowerSeriesMetric::Input, v); });
  connect(outputMeasure_, &QCheckBox::toggled, this,
          [this](bool v) { changeMeasure(PowerSeriesMetric::Output, v); });
  connect(lossMeasure_, &QCheckBox::toggled, this,
          [this](bool v) { changeMeasure(PowerSeriesMetric::Loss, v); });
  connect(portPowerMeasure_, &QCheckBox::toggled, this,
          [this](bool v) { changeMeasure(PowerSeriesMetric::Power, v); });
  connect(portCurrentMeasure_, &QCheckBox::toggled, this,
          [this](bool v) { changeMeasure(PowerSeriesMetric::Current, v); });
  connect(createSnapshotButton, &QPushButton::clicked, this,
          [this] { createSnapshot(); });
  connect(deleteSnapshotButton, &QPushButton::clicked, this,
          [this] { deleteSnapshot(); });
  connect(exportButton, &QPushButton::clicked, this, [this] { exportXlsx(); });
  calculationTimer_ = new QTimer(this);
  calculationTimer_->setSingleShot(true);
  calculationTimer_->setInterval(80);
  connect(calculationTimer_, &QTimer::timeout, this,
          [this] { startCalculation(); });
}

void PowerAnalysisWindow::refresh(std::optional<ScenarioId> scenario,
                                  std::optional<ProfileId> profile) {
  if (scenario && service_.project().scenarios.contains(*scenario))
    scenario_ = scenario;
  if (profile && service_.project().profiles.contains(*profile))
    profile_ = profile;
  if (scenario_ && !service_.project().scenarios.contains(*scenario_))
    scenario_.reset();
  if (profile_ && !service_.project().profiles.contains(*profile_))
    profile_.reset();
  rebuildSelectors();
  rebuildEntities();
  rebuildMeasures();
  scheduleCalculation();
}
void PowerAnalysisWindow::rebuildSelectors() {
  rebuilding_ = true;
  scenarioSelector_->clear();
  for (const auto &[id, s] : service_.project().scenarios) {
    scenarioSelector_->addItem(QString::fromStdString(s.name),
                               QString::fromStdString(id.value()));
    if (!scenario_)
      scenario_ = id;
  }
  if (scenario_) {
    const int i =
        scenarioSelector_->findData(QString::fromStdString(scenario_->value()));
    if (i >= 0)
      scenarioSelector_->setCurrentIndex(i);
  }
  profileSelector_->clear();
  profileSelector_->addItem("Sans profil", QString{});
  for (const auto &[id, p] : service_.project().profiles)
    profileSelector_->addItem(QString::fromStdString(p.name),
                              QString::fromStdString(id.value()));
  if (profile_) {
    const int i =
        profileSelector_->findData(QString::fromStdString(profile_->value()));
    if (i >= 0)
      profileSelector_->setCurrentIndex(i);
  }
  snapshotSelector_->clear();
  snapshotSelector_->addItem("Aucune référence", QString{});
  for (const auto &value : service_.project().snapshots)
    snapshotSelector_->addItem(
        QString("%1 — %2").arg(QString::fromStdString(value.name),
                               QString::fromStdString(value.timestamp)),
        QString::fromStdString(value.id.value()));
  if (snapshot_) {
    const int i =
        snapshotSelector_->findData(QString::fromStdString(snapshot_->value()));
    if (i >= 0)
      snapshotSelector_->setCurrentIndex(i);
    else
      snapshot_.reset();
  }
  rebuilding_ = false;
}
PowerEntityStyle
PowerAnalysisWindow::styleFor(const PowerEntityKey &key) const {
  if (scenario_) {
    const auto layout =
        service_.project().presentation.scenarioCharts.find(*scenario_);
    if (layout != service_.project().presentation.scenarioCharts.end()) {
      const auto found = layout->second.entities.find(key);
      if (found != layout->second.entities.end())
        return found->second;
    }
  }
  return {key.entity == PowerSeriesEntity::System, defaultColor(key)};
}
void PowerAnalysisWindow::rebuildEntities() {
  rebuilding_ = true;
  entityTree_->clear();
  itemKeys_.clear();
  if (!scenario_) {
    rebuilding_ = false;
    return;
  }
  auto group = [&](QTreeWidgetItem *parent, QString title, QString kind = {}) {
    auto *item = parent ? new QTreeWidgetItem(parent, {title})
                        : new QTreeWidgetItem(entityTree_, {title});
    item->setFlags(item->flags() & ~Qt::ItemIsUserCheckable);
    item->setData(0, Qt::UserRole, kind);
    return item;
  };
  auto add = [&](QTreeWidgetItem *parent, PowerEntityKey key, QString name,
                 QString kind) {
    auto *item = new QTreeWidgetItem(parent, {name});
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    const auto style = styleFor(key);
    item->setCheckState(0, style.visible ? Qt::Checked : Qt::Unchecked);
    item->setIcon(1, colorIcon(style.color));
    item->setToolTip(1, "Cliquer pour modifier la couleur");
    item->setData(0, Qt::UserRole, kind);
    item->setToolTip(0, entityPath(key));
    itemKeys_[item] = std::move(key);
    return item;
  };
  const auto projectTitle = service_.project().name.empty()
                                ? QStringLiteral("Projet")
                                : QString::fromStdString(service_.project().name);
  auto *project = group(nullptr, projectTitle, "project");
  project->setExpanded(true);
  add(project, {PowerSeriesEntity::System, ""}, "Puissance totale", "system");

  const auto &schematic = service_.project().schematic;
  std::map<PortId, RailId> railByPort;
  for (const auto &[id, rail] : schematic.nets())
    for (const auto &connection : rail.connections)
      for (const auto &port : {connection.endpointA, connection.endpointB})
        if (port) railByPort.emplace(*port, id);

  std::map<std::pair<QTreeWidgetItem *, PortDirection>, QTreeWidgetItem *> portGroups;
  const auto addPort = [&](QTreeWidgetItem *owner, PowerEntityKey key,
                           const std::string &name, PortDirection direction,
                           std::optional<RailId> rail) {
    auto &parent = portGroups[{owner, direction}];
    if (!parent) parent = group(owner, portGroupName(direction), "ports");
    auto *item = add(parent, std::move(key), portDisplayName(name), "port");
    if (rail)
      if (const auto label = resolvedRailIdentity(service_.project(), *rail))
        item->setToolTip(0, item->toolTip(0) + "\nRail : " + QString::fromStdString(*label));
  };
  std::map<BlockId, QTreeWidgetItem *> blockItems;
  std::function<QTreeWidgetItem *(BlockId)> addBlock =
      [&](BlockId id) -> QTreeWidgetItem * {
    if(blockItems.contains(id))return blockItems.at(id);
    const auto&block=service_.project().blocks.at(id);
    auto*parent=block.parent?addBlock(*block.parent):project;
    auto*item=add(parent,{PowerSeriesEntity::Block,id.value()},QString::fromStdString(block.name),"block");
    for (const auto &port : block.ports)
      addPort(item, {PowerSeriesEntity::BlockPort, port.id.value()}, port.name,
              port.direction, port.internalRail);
    item->setExpanded(false);blockItems[id]=item;return item;
  };
  for(const auto&[id,block]:service_.project().blocks){(void)block;addBlock(id);}
  std::map<ContainerId,BlockId> containerBlocks;
  std::map<ComponentId,BlockId> componentBlocks;
  for(const auto&[blockId,block]:service_.project().blocks){for(auto id:block.containers)containerBlocks[id]=blockId;for(auto id:block.components)componentBlocks[id]=blockId;}
  std::map<ContainerId, QTreeWidgetItem *> containerItems;
  std::function<QTreeWidgetItem *(ContainerId)> addContainer =
      [&](ContainerId id) -> QTreeWidgetItem * {
    if (containerItems.contains(id))
      return containerItems.at(id);
    const auto &container = schematic.containers().at(id);
    auto *parent = container.parent ? addContainer(*container.parent)
                     : containerBlocks.contains(id) ? blockItems.at(containerBlocks.at(id))
                                                    : project;
    auto *item = add(parent, {PowerSeriesEntity::Container, id.value()},
                     QString::fromStdString(container.name), "container");
    item->setExpanded(false);
    containerItems[id] = item;
    return item;
  };
  for (const auto &[id, container] : schematic.containers()) {
    (void)container;
    addContainer(id);
  }
  std::map<ComponentId, ContainerId> owners;
  for (const auto &[containerId, container] : schematic.containers())
    for (const auto componentId : container.components)
      owners[componentId] = containerId;
  std::map<std::optional<BlockId>,QTreeWidgetItem*> uncontained;
  for (const auto &[id, component] : schematic.components()) {
    QTreeWidgetItem *parent = nullptr;
    if (owners.contains(id))
      parent = containerItems.at(owners.at(id));
    else {
      const std::optional<BlockId> scope=componentBlocks.contains(id)?std::optional<BlockId>{componentBlocks.at(id)}:std::nullopt;
      if (!uncontained.contains(scope))
        uncontained[scope]=group(scope?blockItems.at(*scope):project, "Hors container", "components");
      parent = uncontained.at(scope);
    }
    const auto type = std::holds_alternative<SourceSpec>(component.spec)
                          ? PowerSeriesEntity::Source
                          : PowerSeriesEntity::Component;
    auto *item = add(parent, {type, id.value()}, QString::fromStdString(component.name),
                     "component");
    for (const auto &id : {component.input, component.output}) {
      if (!id) continue;
      const auto &port = schematic.ports().at(*id);
      const auto rail = railByPort.find(*id);
      addPort(item, {PowerSeriesEntity::Port, id->value()}, port.name, port.direction,
              rail == railByPort.end() ? std::nullopt : std::optional{rail->second});
    }
  }

  for(const auto&[scope,item]:uncontained){(void)scope;item->setExpanded(false);}
  applyEntityFilters();
  rebuilding_ = false;
}

void PowerAnalysisWindow::applyEntityFilters() {
  if (!entityTree_)
    return;
  const auto query = entitySearch_->text().trimmed();
  std::function<bool(QTreeWidgetItem *)> visit = [&](QTreeWidgetItem *item) {
    bool childVisible = false;
    for (int index = 0; index < item->childCount(); ++index)
      childVisible = visit(item->child(index)) || childVisible;
    const auto kind = item->data(0, Qt::UserRole).toString();
    bool typeVisible = true;
    if (kind == "component" || kind == "components")
      typeVisible = showComponents_->isChecked();
    else if (kind == "container" || kind == "block")
      typeVisible = showContainers_->isChecked();
    else if (kind == "port" || kind == "ports")
      typeVisible = showPorts_->isChecked();
    const bool matches = query.isEmpty() ||
                         item->text(0).contains(query, Qt::CaseInsensitive) ||
                         item->toolTip(0).contains(query, Qt::CaseInsensitive);
    const bool visible = typeVisible && (query.isEmpty() || matches || childVisible);
    item->setHidden(!visible);
    if (!query.isEmpty() && childVisible)
      item->setExpanded(true);
    return visible;
  };
  for (int index = 0; index < entityTree_->topLevelItemCount(); ++index)
    visit(entityTree_->topLevelItem(index));
}

void PowerAnalysisWindow::revealCurrentEntity() {
  auto *item = entityTree_->currentItem();
  if (!item)
    return;
  item->setHidden(false);
  for (auto *parent = item->parent(); parent; parent = parent->parent()) {
    parent->setHidden(false);
    parent->setExpanded(true);
  }
  entityTree_->scrollToItem(item, QAbstractItemView::PositionAtCenter);
}
void PowerAnalysisWindow::rebuildMeasures() {
  rebuilding_ = true;
  const QSignalBlocker a(inputMeasure_), b(outputMeasure_), c(lossMeasure_), d(portPowerMeasure_), e(portCurrentMeasure_);
  ScenarioChartLayout layout;
  if (scenario_) {
    const auto found =
        service_.project().presentation.scenarioCharts.find(*scenario_);
    if (found != service_.project().presentation.scenarioCharts.end())
      layout = found->second;
  }
  inputMeasure_->setChecked(layout.showInput);
  outputMeasure_->setChecked(layout.showOutput);
  lossMeasure_->setChecked(layout.showLoss);
  portPowerMeasure_->setChecked(layout.showPortPower);
  portCurrentMeasure_->setChecked(layout.showPortCurrent);
  const bool enabled = scenario_.has_value();
  inputMeasure_->setEnabled(enabled);
  outputMeasure_->setEnabled(enabled);
  lossMeasure_->setEnabled(enabled);
  portPowerMeasure_->setEnabled(enabled);
  portCurrentMeasure_->setEnabled(enabled);
  rebuilding_ = false;
}
void PowerAnalysisWindow::changeEntity(QTreeWidgetItem *item, int column) {
  if (rebuilding_ || column != 0 || !scenario_ || !itemKeys_.contains(item))
    return;
  auto style = styleFor(itemKeys_.at(item));
  style.visible = item->checkState(0) == Qt::Checked;
  const auto result =
      service_.setPowerEntityStyle(*scenario_, itemKeys_.at(item), style);
  if (!result.accepted)
    QMessageBox::warning(
        this, "Analyse",
        QString::fromStdString(result.diagnostics.front().message));
  rebuildChart();
  rebuildTrends();
}

void PowerAnalysisWindow::scheduleCalculation() {
  ++calculationGeneration_;
  scenarioResults_.clear();
  calculationTimer_->start();
  chartScene_->clear();
  chartScene_->addText("Calcul…");
}

void PowerAnalysisWindow::startCalculation() {
  const auto generation = calculationGeneration_;
  auto project = makeCalculationSnapshot(service_.project());
  const auto profile = profile_;
  auto *watcher = new QFutureWatcher<std::vector<ScenarioResult>>(this);
  connect(watcher, &QFutureWatcher<std::vector<ScenarioResult>>::finished, this,
          [this, watcher, generation] {
            auto results = watcher->result();
            watcher->deleteLater();
            if (generation != calculationGeneration_)
              return;
            scenarioResults_ = std::move(results);
            rebuildChart();
            rebuildTrends();
          });
  watcher->setFuture(QtConcurrent::run([project = std::move(project), profile] {
    return Calculator{}.calculateScenarios(project, profile);
  }));
}
void PowerAnalysisWindow::changeMeasure(PowerSeriesMetric metric,
                                        bool visible) {
  if (rebuilding_ || !scenario_)
    return;
  const auto result =
      service_.setPowerMetricVisible(*scenario_, metric, visible);
  if (!result.accepted)
    QMessageBox::warning(
        this, "Analyse",
        QString::fromStdString(result.diagnostics.front().message));
  rebuildChart();
  rebuildTrends();
}

std::vector<PowerSeriesKey> PowerAnalysisWindow::visibleSeries() const {
  std::vector<PowerSeriesKey> result;
  for (const auto &[item, entity] : itemKeys_)
    if (item->checkState(0) == Qt::Checked) {
      if (isPort(entity.entity)) {
        if (portPowerMeasure_->isChecked())
          result.push_back({entity.entity, entity.entityId, PowerSeriesMetric::Power});
        if (portCurrentMeasure_->isChecked())
          result.push_back({entity.entity, entity.entityId, PowerSeriesMetric::Current});
      } else if (entity.entity == PowerSeriesEntity::Component ||
          entity.entity == PowerSeriesEntity::Container ||
          entity.entity == PowerSeriesEntity::Block) {
        if (inputMeasure_->isChecked())
          result.push_back(
              {entity.entity, entity.entityId, PowerSeriesMetric::Input});
        if (outputMeasure_->isChecked())
          result.push_back(
              {entity.entity, entity.entityId, PowerSeriesMetric::Output});
        if (lossMeasure_->isChecked())
          result.push_back(
              {entity.entity, entity.entityId, PowerSeriesMetric::Loss});
      } else
        result.push_back(
            {entity.entity, entity.entityId, PowerSeriesMetric::Power});
    }
  return result;
}
QString PowerAnalysisWindow::seriesName(const PowerSeriesKey &key) const {
  if (key.entity == PowerSeriesEntity::System)
    return "Puissance totale système";
  if (key.entity == PowerSeriesEntity::Source ||
      key.entity == PowerSeriesEntity::Component) {
    const auto found = service_.project().schematic.components().find(
        ComponentId{key.entityId});
    return found == service_.project().schematic.components().end()
               ? "Composant absent"
               : QString("%1 — %2").arg(entityPath({key.entity,key.entityId}),metricName(key.metric));
  }
  if (key.entity == PowerSeriesEntity::Container) {
    const auto found = service_.project().schematic.containers().find(
        ContainerId{key.entityId});
    return found == service_.project().schematic.containers().end()
               ? "Conteneur absent"
               : QString("%1 — %2").arg(entityPath({key.entity,key.entityId}),metricName(key.metric));
  }
  if(key.entity==PowerSeriesEntity::Block){
    const auto found=service_.project().blocks.find(BlockId{key.entityId});
    return found==service_.project().blocks.end()?"Bloc absent":QString("%1 — %2").arg(entityPath({key.entity,key.entityId}),metricName(key.metric));
  }
  return QString("%1 — %2").arg(entityPath({key.entity, key.entityId}), metricName(key.metric));
}

QString PowerAnalysisWindow::entityPath(const PowerEntityKey&key)const{
  const auto projectName=service_.project().name.empty()?QStringLiteral("Projet"):QString::fromStdString(service_.project().name);
  auto blockPath=[&](BlockId id){QStringList parts;std::optional<BlockId>current=id;while(current&&service_.project().blocks.contains(*current)){const auto&block=service_.project().blocks.at(*current);parts.prepend(QString::fromStdString(block.name));current=block.parent;}parts.prepend(projectName);return parts;};
  if(key.entity==PowerSeriesEntity::Block)return blockPath(BlockId{key.entityId}).join(" / ");
  if(key.entity==PowerSeriesEntity::Container){const auto id=ContainerId{key.entityId};QStringList parts;std::optional<ContainerId>current=id;while(current&&service_.project().schematic.containers().contains(*current)){const auto&container=service_.project().schematic.containers().at(*current);parts.prepend(QString::fromStdString(container.name));current=container.parent;}for(const auto&[blockId,block]:service_.project().blocks)if(std::ranges::find(block.containers,id)!=block.containers.end()){auto prefix=blockPath(blockId);for(const auto&part:parts)prefix<<part;return prefix.join(" / ");}parts.prepend(projectName);return parts.join(" / ");}
  if(key.entity==PowerSeriesEntity::Component||key.entity==PowerSeriesEntity::Source){const auto id=ComponentId{key.entityId};const auto found=service_.project().schematic.components().find(id);if(found==service_.project().schematic.components().end())return QStringLiteral("Composant absent");for(const auto&[containerId,container]:service_.project().schematic.containers())if(std::ranges::find(container.components,id)!=container.components.end())return entityPath({PowerSeriesEntity::Container,containerId.value()})+" / "+QString::fromStdString(found->second.name);for(const auto&[blockId,block]:service_.project().blocks)if(std::ranges::find(block.components,id)!=block.components.end())return blockPath(blockId).join(" / ")+" / "+QString::fromStdString(found->second.name);return projectName+" / "+QString::fromStdString(found->second.name);}
  const auto portPath = [](const QString &owner, const auto &port) {
    return owner + " / " + portGroupName(port.direction) + " / " + portDisplayName(port.name);
  };
  if (key.entity == PowerSeriesEntity::Port) {
    const auto &port = service_.project().schematic.ports().at(PortId{key.entityId});
    return portPath(entityPath({PowerSeriesEntity::Component, port.owner.value()}), port);
  }
  if (key.entity == PowerSeriesEntity::BlockPort)
    for (const auto &[id, block] : service_.project().blocks)
      for (const auto &port : block.ports)
        if (port.id.value() == key.entityId) return portPath(blockPath(id).join(" / "), port);

  return projectName;
}
double PowerAnalysisWindow::seriesValue(const PowerSeriesKey &key,
                                        const AnalysisResult &analysis) const {
  if (key.entity == PowerSeriesEntity::System)
    return analysis.totalSourcePower.value;
  if (key.entity == PowerSeriesEntity::Source)
    return analysis.components.at(ComponentId{key.entityId}).output.value;
  if (key.entity == PowerSeriesEntity::Component) {
    const auto &v = analysis.components.at(ComponentId{key.entityId});
    return key.metric == PowerSeriesMetric::Input    ? v.input.value
           : key.metric == PowerSeriesMetric::Output ? v.output.value
                                                     : v.loss.value;
  }
  if (key.entity == PowerSeriesEntity::Container) {
    const auto &v = analysis.containers.at(ContainerId{key.entityId});
    return key.metric == PowerSeriesMetric::Input    ? v.input.value
           : key.metric == PowerSeriesMetric::Output ? v.output.value
                                                     : v.loss.value;
  }
  if(key.entity==PowerSeriesEntity::Block){const auto&v=analysis.blocks.at(BlockId{key.entityId});return key.metric==PowerSeriesMetric::Input?v.input.value:key.metric==PowerSeriesMetric::Output?v.output.value:v.loss.value;}
  const auto &flow = key.entity == PowerSeriesEntity::Port
                        ? analysis.ports.at(PortId{key.entityId})
                        : analysis.blockPorts.at(BlockPortId{key.entityId});
  return key.metric == PowerSeriesMetric::Current ? flow.current.value : flow.power.value;
}
std::optional<double>
PowerAnalysisWindow::seriesLimit(const PowerSeriesKey &key) const {
  if (!profile_)
    return {};
  const auto &p = service_.project().profiles.at(*profile_);
  if (key.entity == PowerSeriesEntity::System)
    return p.globalLossMax ? std::optional<double>{p.globalLossMax->value}
                           : std::nullopt;
  if (key.entity == PowerSeriesEntity::Source) {
    const auto f = p.sourcePowerMax.find(ComponentId{key.entityId});
    if (f != p.sourcePowerMax.end())
      return f->second.value;
  }
  if (key.entity == PowerSeriesEntity::Port) {
    const auto &port = service_.project().schematic.ports().at(PortId{key.entityId});
    if (port.direction == PortDirection::Output) {
      if (key.metric == PowerSeriesMetric::Current) {
        if (const auto limit = p.sourceCurrentMax.find(port.owner); limit != p.sourceCurrentMax.end())
          return limit->second.value;
      } else if (const auto limit = p.sourcePowerMax.find(port.owner); limit != p.sourcePowerMax.end())
        return limit->second.value;
    }
  }
  if (key.entity == PowerSeriesEntity::Component &&
      key.metric == PowerSeriesMetric::Loss) {
    const auto f = p.componentLossMax.find(ComponentId{key.entityId});
    if (f != p.componentLossMax.end())
      return f->second.value;
  }
  if (key.entity == PowerSeriesEntity::Container &&
      key.metric == PowerSeriesMetric::Loss) {
    const auto f = p.containerLossMax.find(ContainerId{key.entityId});
    if (f != p.containerLossMax.end())
      return f->second.value;
  }
  if(key.entity==PowerSeriesEntity::Block&&key.metric==PowerSeriesMetric::Loss){const auto f=p.blockLossMax.find(BlockId{key.entityId});if(f!=p.blockLossMax.end())return f->second.value;}
  return {};
}

void PowerAnalysisWindow::rebuildChart() {
  QScopedValueRollback rebuilding(rebuildingChart_, true);
  chartScene_->clear();
  legend_->clear();
  violations_->clear();
  issueTargets_.clear();
  if (!scenario_) {
    addFixedText(chartScene_, "Aucun scénario", {10, 10});
    return;
  }
  const auto &results = scenarioResults_;
  const auto found = std::ranges::find_if(
      results, [&](const auto &r) { return r.scenario == *scenario_; });
  if (found == results.end()) {
    addFixedText(chartScene_, "Calcul…", {10, 10});
    return;
  }
  const auto visible = visibleSeries();
  const bool showCurrent = std::ranges::any_of(visible, [](const auto &key) {
    return key.metric == PowerSeriesMetric::Current;
  });
  const bool showPower = visible.empty() || std::ranges::any_of(visible, [](const auto &key) {
    return key.metric != PowerSeriesMetric::Current;
  });
  const bool dualAxis = showPower && showCurrent;
  double duration = 0, maxPower = 0, maxCurrent = 0;
  const auto maximum = [&](PowerSeriesMetric metric) -> double & {
    return metric == PowerSeriesMetric::Current ? maxCurrent : maxPower;
  };
  for (const auto &segment : found->segments) {
    duration += segment.duration.value;
    for (const auto &key : visible)
      maximum(key.metric) = std::max(maximum(key.metric), seriesValue(key, segment.analysis));
  }
  for (const auto &key : visible)
    if (const auto limit = seriesLimit(key))
      maximum(key.metric) = std::max(maximum(key.metric), *limit);
  const double powerMax = niceCeiling(maxPower), currentMax = niceCeiling(maxCurrent);
  const double left = 65, top = 25, bottom = 365,
               width = std::max(800.0, duration * 4.0), height = bottom - top;
  chartScene_->setSceneRect(0, 0, left + width + (dualAxis ? 75 : 20), bottom + 45);
  const double scale = std::max(0.0001, chartView_->transform().m11());
  const QRectF viewportRect = chartView_->visibleSceneRect();
  const double axisX = fitOnNextChart_
                           ? left
                           : std::clamp(viewportRect.left() + 55.0 / scale, left,
                                        left + width);
  chartScene_->addLine(axisX, top, axisX, bottom,
                       cosmeticPen(Qt::black));
  chartScene_->addLine(left, bottom, left + width, bottom,
                       cosmeticPen(Qt::black));
  const double rightAxis = fitOnNextChart_
                               ? left + width
                               : std::clamp(viewportRect.right() - 65.0 / scale, axisX, left + width);
  if (dualAxis)
    chartScene_->addLine(rightAxis, top, rightAxis, bottom, cosmeticPen(Qt::black));
  const auto leftUnit = showPower ? PowerSeriesMetric::Power : PowerSeriesMetric::Current;
  const double leftMax = showPower ? powerMax : currentMax;
  for (int tick = 0; tick <= 5; ++tick) {
    const double value = leftMax * tick / 5.0, y = bottom - height * tick / 5.0;
    chartScene_->addLine(axisX - 4.0 / scale, y, left + width, y,
                         cosmeticPen(QColor("#dddddd")));
    addFixedText(chartScene_, QString("%1 %2").arg(value, 0, 'g', 5).arg(seriesUnit(leftUnit)),
                 {axisX - 55.0 / scale, y - 10});
    if (dualAxis)
      addFixedText(chartScene_, QString("%1 A").arg(currentMax * tick / 5.0, 0, 'g', 5),
                   {rightAxis + 5.0 / scale, y - 10});
  }
  double visibleStart = 0;
  double visibleEnd = duration;
  if (!fitOnNextChart_ && duration > 0) {
    visibleStart = std::clamp((viewportRect.left() - left) * duration / width, 0.0,
                              duration);
    visibleEnd = std::clamp((viewportRect.right() - left) * duration / width, 0.0,
                            duration);
    if (visibleEnd <= visibleStart)
      visibleEnd = duration;
  }
  const double tickStep = niceStep((visibleEnd - visibleStart) / 5.0);
  for (double time = std::ceil(visibleStart / tickStep) * tickStep;
       time <= visibleEnd + tickStep * 0.001; time += tickStep) {
    const double x = left + (duration ? width * time / duration : 0);
    chartScene_->addLine(x, bottom, x, bottom + 4,
                         cosmeticPen(Qt::black));
    addFixedText(chartScene_, QString("%1 s").arg(time, 0, 'g', 5),
                 {x - 15.0 / scale, bottom + 5});
  }
  for (const auto &key : visible) {
    const QColor color = toColor(styleFor({key.entity, key.entityId}).color);
    const double yMax = key.metric == PowerSeriesMetric::Current ? currentMax : powerMax;
    const auto unit = seriesUnit(key.metric);
    QPainterPath path;
    double time = 0;
    bool first = true;
    for (const auto &segment : found->segments) {
      const double value = seriesValue(key, segment.analysis),
                   x1 = left + (duration ? width * time / duration : 0),
                   x2 = left + (duration
                                    ? width * (time + segment.duration.value) /
                                          duration
                                    : 0),
                   y = bottom - height * value / yMax;
      if (first) {
        path.moveTo(x1, y);
        first = false;
      } else
        path.lineTo(x1, y);
      path.lineTo(x2, y);
      const auto mode = service_.project().modes.find(segment.mode);
      const auto modeName = mode == service_.project().modes.end()
                                ? QString("Mode absent")
                                : QString::fromStdString(mode->second.name);
      auto *hit =
          chartScene_->addRect(x1, y - 5, std::max(2.0, x2 - x1), 10,
                               QPen(Qt::NoPen), QBrush(QColor(0, 0, 0, 1)));
      hit->setToolTip(
          QString("%1\nMode : %2\n%3–%4 s\nValeur : %5 %6\nStatut : %7")
              .arg(seriesName(key), modeName)
              .arg(time, 0, 'g', 8)
              .arg(time + segment.duration.value, 0, 'g', 8)
              .arg(value, 0, 'g', 8)
              .arg(unit)
              .arg(statusName(segment.analysis.status)));
      time += segment.duration.value;
    }
    chartScene_->addPath(path, cosmeticPen(color, 2, metricStyle(key.metric)));
    if (const auto limit = seriesLimit(key)) {
      const double y = bottom - height * (*limit) / yMax;
      chartScene_->addLine(left, y, left + width, y,
                           cosmeticPen(color, 1.5, Qt::DashLine));
      addFixedText(chartScene_,
                   QString("%1 — limite %2 %3")
                       .arg(seriesName(key))
                       .arg(*limit, 0, 'g', 8).arg(unit),
                   {axisX + 5.0 / scale, y - 20}, color);
    }
    auto *legendItem = new QListWidgetItem(
        colorIcon(styleFor({key.entity, key.entityId}).color),
        QStringLiteral("%1  %2").arg(legendPrefix(key.metric), seriesName(key)),
        legend_);
    legendItem->setForeground(color);
    if (const auto limit = seriesLimit(key))
      legendItem->setToolTip(
          QStringLiteral("Limite : %1 %2").arg(*limit, 0, 'g', 8).arg(unit));
  }
  const auto& project = service_.project();
  const auto hasSchematicTarget = [&](const std::string& id) {
    if (id.empty() || !canRevealInSchematic_) return false;
    if (project.schematic.components().contains(ComponentId{id}) ||
        project.schematic.containers().contains(ContainerId{id}) ||
        project.blocks.contains(BlockId{id}) || project.schematic.nets().contains(RailId{id}))
      return true;
    for (const auto& [blockId, block] : project.blocks)
      if (std::ranges::any_of(block.ports, [&](const auto& port) { return port.id.value() == id; }))
        return true;
    for (const auto& [railId, rail] : project.schematic.nets())
      if (std::ranges::any_of(rail.connections, [&](const auto& edge) { return edge.id.value() == id; }))
        return true;
    return false;
  };
  const auto addIssue = [&](QStringList& list, const QString& text, const std::string& id) {
    list << text.toHtmlEscaped();
    if (!hasSchematicTarget(id)) return;
    list.back() = QString("<a href=\"%1\">%2</a>").arg(issueTargets_.size()).arg(list.back());
    issueTargets_.push_back(id);
  };
  QStringList diagnostics, warnings;
  std::set<std::pair<QString, std::string>> seenDiagnostics, seenWarnings;
  for (const auto& segment : found->segments)
    for (const auto& diagnostic : segment.analysis.diagnostics) {
      auto message = QString::fromStdString(diagnostic.message);
      if (const auto component = project.schematic.components().find(ComponentId{diagnostic.entityId});
          component != project.schematic.components().end())
        message = QString::fromStdString(component->second.name) + " — " + message;
      if (seenDiagnostics.emplace(message, diagnostic.entityId).second)
        addIssue(diagnostics, message, diagnostic.entityId);
    }
  for (const auto &segment : found->segments)
    for (const auto &violation : segment.analysis.limitViolations) {
      const auto entity = QString::fromStdString(entityDisplayName(
          service_.project(), violation.entity, violation.entityId));
      const auto unit = limitUnit(violation.metric);
      const auto message = QString("%1 — %2 : %3 %4 > %5 %4")
                      .arg(entity, limitMetricName(violation.metric))
                      .arg(violation.actual, 0, 'g', 8)
                      .arg(unit)
                      .arg(violation.limit, 0, 'g', 8);
      if (seenWarnings.emplace(message, violation.entityId).second)
        addIssue(warnings, message, violation.entityId);
    }
  const auto thresholds = warnings.isEmpty()
                           ? "Aucun dépassement de seuil."
                           : "Dépassements<br>• " + warnings.join("<br>• ");
  violations_->setText(diagnostics.isEmpty() ? thresholds
      : "Diagnostics<br>• " + diagnostics.join("<br>• ") + "<br>" + thresholds);
  if (fitOnNextChart_) {
    fitOnNextChart_ = false;
    chartView_->fitContent();
  }
}

void PowerAnalysisWindow::exportXlsx() {
  if (!scenario_)
    return;
  QString path = QFileDialog::getSaveFileName(this, "Exporter l'analyse", {},
                                              "Classeur Excel (*.xlsx)");
  if (path.isEmpty())
    return;
  if (!path.endsWith(".xlsx", Qt::CaseInsensitive))
    path += ".xlsx";
  const auto &results = scenarioResults_;
  const auto found = std::ranges::find_if(
      results, [&](const auto &r) { return r.scenario == *scenario_; });
  if (found == results.end()) {
    addFixedText(chartScene_, "Calcul…", {10, 10});
    return;
  }
  const auto visible = visibleSeries();
  persistence::XlsxSheet summary{"Résumé"};
  const auto &scenario = service_.project().scenarios.at(*scenario_);
  summary.rows = {
      {{QString("Projet"), QString::fromStdString(service_.project().name)}},
      {{QString("Scénario"), QString::fromStdString(scenario.name)}},
      {{QString("Profil"),
        profile_ ? QString::fromStdString(
                       service_.project().profiles.at(*profile_).name)
                 : QString("Sans profil")}},
      {{QString("Durée totale (s)"), 0.0}},
      {{QString("Énergie nominale (J)"), found->nominalEnergyJ}},
      {{QString("Énergie avec marge (J)"), found->marginEnergyJ}},
      {{QString("Statut"), statusName(found->status)}}};
  double totalDuration = 0;
  for (const auto &segment : found->segments)
    totalDuration += segment.duration.value;
  summary.rows[3][1] = totalDuration;
  summary.rows.push_back({QString{}});
  summary.rows.push_back({QString("Dépassements")});
  summary.rows.push_back({QString("Entité"), QString("Mesure"),
                          QString("Valeur"), QString("Limite"),
                          QString("Unité")});
  for (const auto &segment : found->segments)
    for (const auto &v : segment.analysis.limitViolations)
      summary.rows.push_back(
          {QString::fromStdString(
               entityDisplayName(service_.project(), v.entity, v.entityId)),
           limitMetricName(v.metric), v.actual, v.limit, limitUnit(v.metric)});
  persistence::XlsxSheet data{"Données"};
  std::vector<persistence::XlsxCell> header{
      QString("Début (s)"), QString("Fin (s)"), QString("Durée (s)"),
      QString("Mode"), QString("Statut")};
  for (const auto &key : visible) {
    header.push_back(seriesName(key) + " (" + seriesUnit(key.metric) + ")");
    header.push_back(seriesName(key) + " — limite (" + seriesUnit(key.metric) + ")");
  }
  data.rows.push_back(std::move(header));
  double start = 0;
  for (const auto &segment : found->segments) {
    const auto mode = service_.project().modes.find(segment.mode);
    std::vector<persistence::XlsxCell> row{
        start, start + segment.duration.value, segment.duration.value,
        mode == service_.project().modes.end()
            ? QString("Mode absent")
            : QString::fromStdString(mode->second.name),
        statusName(segment.analysis.status)};
    for (const auto &key : visible) {
      row.push_back(seriesValue(key, segment.analysis));
      if (const auto limit = seriesLimit(key))
        row.push_back(*limit);
      else
        row.push_back(QString{});
    }
    data.rows.push_back(std::move(row));
    start += segment.duration.value;
  }
  persistence::XlsxSheet entities{"Entités"};
  entities.rows.push_back({QString("Type"),QString("UUID"),QString("Chemin hiérarchique"),QString("Mesure")});
  for(const auto&key:visible){QString type;switch(key.entity){case PowerSeriesEntity::System:type="Système";break;case PowerSeriesEntity::Source:type="Source";break;case PowerSeriesEntity::Component:type="Composant";break;case PowerSeriesEntity::Container:type="Conteneur";break;case PowerSeriesEntity::Block:type="Bloc";break;case PowerSeriesEntity::Rail:type="Rail";break;case PowerSeriesEntity::Connection:type="Connexion";break;case PowerSeriesEntity::Port:type="Port de composant";break;case PowerSeriesEntity::BlockPort:type="Port de bloc";break;}entities.rows.push_back({type,QString::fromStdString(key.entityId),entityPath({key.entity,key.entityId}),metricName(key.metric)});}
  QString error;
  if (!persistence::XlsxExporter::save(path, {summary, data,entities}, &error))
    QMessageBox::critical(this, "Export XLSX", error);
}
void PowerAnalysisWindow::rebuildTrends() {
  trends_->clear();
  if (!snapshot_ || !scenario_)
    return;
  const auto snapshot = std::ranges::find_if(
      service_.project().snapshots,
      [&](const auto &value) { return value.id == *snapshot_; });
  if (snapshot == service_.project().snapshots.end())
    return;
  const auto baseline = snapshot->scenarios.find(*scenario_);
  if (baseline == snapshot->scenarios.end()) {
    trends_->setText(
        "Tendance : ce scénario n'existait pas dans l'instantané.");
    return;
  }
  const auto &currentResults = scenarioResults_;
  const auto current =
      std::ranges::find_if(currentResults, [&](const auto &value) {
        return value.scenario == *scenario_;
      });
  if (current == currentResults.end())
    return;
  auto delta = [](double value, double reference) {
    const double absolute = value - reference;
    return reference == 0
               ? QString("%1 (référence nulle)").arg(absolute, 0, 'g', 8)
               : QString("%1 (%2 %)")
                     .arg(absolute, 0, 'g', 8)
                     .arg(100.0 * absolute / std::abs(reference), 0, 'g', 6);
  };
  QStringList lines;
  lines << QString("Énergie nominale : %1 J, référence %2 J, Δ %3")
               .arg(current->nominalEnergyJ, 0, 'g', 8)
               .arg(baseline->second.nominalEnergyJ, 0, 'g', 8)
               .arg(delta(current->nominalEnergyJ,
                          baseline->second.nominalEnergyJ));
  for (const auto &key : visibleSeries()) {
    double currentPeak = 0, baselinePeak = 0;
    bool available = true;
    for (const auto &segment : current->segments)
      currentPeak = std::max(currentPeak, seriesValue(key, segment.analysis));
    for (const auto &segment : baseline->second.segments) {
      try {
        baselinePeak =
            std::max(baselinePeak, seriesValue(key, segment.analysis));
      } catch (const std::out_of_range &) {
        available = false;
        break;
      }
    }
    lines << (available ? QString("%1 : pic %2 %3, référence %4 %3, Δ %5")
                              .arg(seriesName(key))
                              .arg(currentPeak, 0, 'g', 8)
                              .arg(seriesUnit(key.metric))
                              .arg(baselinePeak, 0, 'g', 8)
                              .arg(delta(currentPeak, baselinePeak))
                        : QString("%1 : mesure absente de la référence").arg(seriesName(key)));
  }
  trends_->setText(QString("Comparaison à « %1 » (%2)\n• %3")
                       .arg(QString::fromStdString(snapshot->name),
                            QString::fromStdString(snapshot->timestamp),
                            lines.join("\n• ")));
}

void PowerAnalysisWindow::createSnapshot() {
  bool ok = false;
  const auto name = QInputDialog::getText(this, "Nouvel instantané", "Nom",
                                          QLineEdit::Normal, {}, &ok)
                        .trimmed();
  if (!ok || name.isEmpty())
    return;
  const auto comment = QInputDialog::getMultiLineText(this, "Nouvel instantané",
                                                      "Commentaire", {}, &ok);
  if (!ok)
    return;
  const auto id = newId<SnapshotTag>();
  const auto result = service_.createSnapshot(
      id, name.toStdString(),
      QDateTime::currentDateTimeUtc().toString(Qt::ISODate).toStdString(),
      comment.toStdString(), profile_);
  if (!result.accepted) {
    QMessageBox::warning(
        this, "Instantané",
        QString::fromStdString(result.diagnostics.front().message));
    return;
  }
  snapshot_ = id;
  rebuildSelectors();
  rebuildTrends();
}
void PowerAnalysisWindow::deleteSnapshot() {
  if (!snapshot_)
    return;
  if (QMessageBox::question(
          this, "Supprimer l'instantané",
          "Supprimer définitivement l'instantané sélectionné ?") !=
      QMessageBox::Yes)
    return;
  const auto result = service_.deleteSnapshot(*snapshot_);
  if (!result.accepted) {
    QMessageBox::warning(
        this, "Instantané",
        QString::fromStdString(result.diagnostics.front().message));
    return;
  }
  snapshot_.reset();
  rebuildSelectors();
  rebuildTrends();
}

void PowerAnalysisWindow::restoreUiState() {
  QSettings settings;
  if (const auto geometry = settings.value("ui/layout/v1/analysis/geometry").toByteArray();
      !geometry.isEmpty())
    restoreGeometry(geometry);
  ensureWindowOnAvailableScreen(this);
  if (const auto header = settings.value("ui/layout/v1/analysis/entityHeader").toByteArray();
      !header.isEmpty())
    entityTree_->header()->restoreState(header);
  if (const auto splitter = settings.value("ui/layout/v1/analysis/splitter").toByteArray();
      !splitter.isEmpty())
    splitter_->restoreState(splitter);
  if (const auto splitter =
          settings.value("ui/layout/v1/analysis/chartSplitter").toByteArray();
      !splitter.isEmpty())
    chartSplitter_->restoreState(splitter);
}

void PowerAnalysisWindow::saveUiState() const {
  QSettings settings;
  settings.setValue("ui/layout/v1/analysis/geometry", saveGeometry());
  settings.setValue("ui/layout/v1/analysis/entityHeader",
                    entityTree_->header()->saveState());
  settings.setValue("ui/layout/v1/analysis/splitter", splitter_->saveState());
  settings.setValue("ui/layout/v1/analysis/chartSplitter",
                    chartSplitter_->saveState());
}

void PowerAnalysisWindow::resetUiState() {
  resize(1250, 760);
  entityTree_->setColumnWidth(0, 230);
  entityTree_->setColumnWidth(1, 70);
  splitter_->setSizes({330, 900});
  chartSplitter_->setSizes({700, 220});
  chartView_->fitContent();
}

void PowerAnalysisWindow::closeEvent(QCloseEvent *event) {
  saveUiState();
  hide();
  event->ignore();
}

} // namespace pbt::presentation
