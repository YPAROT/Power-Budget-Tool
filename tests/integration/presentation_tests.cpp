// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include <QtTest>

#include <algorithm>

#include "presentation/main_window.h"
#include "presentation/board_view_window.h"
#include "presentation/component_card_item.h"
#include "presentation/container_frame_item.h"
#include "presentation/help_window.h"
#include "presentation/navigable_graphics_view.h"
#include "presentation/power_analysis_window.h"
#include "presentation/scenario_editor_window.h"
#include "presentation/schematic_items.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsScene>
#include <QGraphicsTextItem>
#include <QGraphicsView>
#include <QHeaderView>
#include <QImage>
#include <QLabel>
#include <QLineF>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QSettings>
#include <QScreen>
#include <QTemporaryDir>
#include <QTabBar>
#include <QTableWidget>
#include <QTreeWidget>
#include <QTextBrowser>
#include <QWheelEvent>

#include <cmath>

using namespace pbt::application;
using namespace pbt::domain;
using namespace pbt::presentation;

class PresentationTests : public QObject {
  Q_OBJECT

private slots:
  void initTestCase();
  void init();
  void mainWindowCompletesBackgroundCalculation();
  void fileMenuExposesNewProjectAction();
  void projectNameIsSharedByRootTabAndBlockTree();
  void profileEditorExposesBlockLossLimits();
  void containerEditorLivesInPropertiesInspector();
  void analysisTreeUsesCompactResizableColorColumn();
  void analysisTreeMirrorsBlocksContainersAndSearches();
  void analysisTreeDeduplicatesRailsAcrossBlockPorts();
  void auxiliaryWindowsAreUniqueAndIndependent();
  void graphicsViewsUseTheExpectedZoomAxes();
  void recentFilesMigrateAndDiscardMissingEntries();
  void workspaceRestoresDockVisibility();
  void componentCardsKeepStableGeometryAndElideLongNames();
  void componentCardsUseSharedIconsAndDistinctStates();
  void blockCardsAdaptToPortsAndExposeStableAnchors();
  void containerHeadersStayCompactAndExposeWarnings();
  void containerHeaderKeepsFrameInteraction();
  void temporalLabelsAndPensStayInvariantDuringZoom();
  void schematicItemsSeparateStateSelectionAndInteraction();
  void helpMenuOpensSearchableContextualManual();
  void odbBoardViewFiltersAndSynchronizesFaces();
};

void PresentationTests::odbBoardViewFiltersAndSynchronizesFaces(){ProjectService service;auto load=makeLoad("Charge",{1});QVERIFY(service.addComponent(load,{0,0}).accepted);auto mode=newId<ModeTag>();QVERIFY(service.createMode(mode,"Mode thermique").accepted);HierarchicalBlock block{newId<BlockTag>(),"Carte"};block.components={load.id};BoardAttachment board;PhysicalComponent top;top.reference="U1";top.side="TOP";top.positionXmm=10;top.positionYmm=10;PhysicalComponent bottom;bottom.reference="U2";bottom.side="BOTTOM";bottom.positionXmm=80;bottom.positionYmm=10;PhysicalComponent hidden;hidden.reference="U3";hidden.side="TOP";hidden.included=false;board.components={top,bottom,hidden};board.profile={{0,0},{100,0},{100,50},{0,50}};board.profileContours={board.profile};BoardLayer topLayer;topLayer.name="WIR1";topLayer.order=6;topLayer.type=BoardLayerType::Signal;topLayer.thicknessMm=0.035;topLayer.material="Copper";topLayer.copperIndex=1;topLayer.position=BoardLayerPosition::Top;BoardLayer innerLayer;innerLayer.name="WIR2";innerLayer.order=7;innerLayer.type=BoardLayerType::PowerGround;innerLayer.thicknessMm=0.035;innerLayer.material="Copper";innerLayer.globalCopperFill=0.25;innerLayer.boardAreaMm2=5000;innerLayer.copperAreaMm2=1250;innerLayer.copperContours={{{5,5},{15,5},{15,15},{5,15}}};innerLayer.copperIndex=2;innerLayer.position=BoardLayerPosition::Internal;BoardLayer bottomLayer;bottomLayer.name="WIR3";bottomLayer.order=8;bottomLayer.type=BoardLayerType::Signal;bottomLayer.thicknessMm=0.035;bottomLayer.material="Copper";bottomLayer.copperIndex=3;bottomLayer.position=BoardLayerPosition::Bottom;bottomLayer.copperContours={{{70,5},{80,5},{80,15},{70,15}}};board.layers={topLayer,innerLayer,bottomLayer};board.renderFeatures.push_back({BoardRenderKind::CopperTrack,"","",{{5,5},{15,5},{15,6},{5,6}},true,"WIR2"});board.associations.push_back({load.id,"U1"});block.board=board;QVERIFY(service.createBlock(block).accepted);BoardViewWindow window(service,[](BlockId,std::string){},[]{});window.refresh(block.id);window.show();QCoreApplication::processEvents();auto*table=window.findChild<QTableWidget*>("odbComponentsTable");auto*view=window.findChild<NavigableGraphicsView*>("odbBoardGraphicsView");auto*selector=window.findChild<QComboBox*>("odbThermalAnalysisSelector");auto*layerSelector=window.findChild<QComboBox*>("odbLayerSelector");auto*legend=window.findChild<QWidget*>("odbThermalLegend");QVERIFY(table);QVERIFY(view);QVERIFY(selector);QVERIFY(layerSelector);QVERIFY(legend);QCOMPARE(layerSelector->count(),3);QVERIFY(layerSelector->itemText(0).contains("Couche 1"));QVERIFY(layerSelector->itemText(1).contains("WIR2"));QCOMPARE(table->rowCount(),1);QCOMPARE(table->item(0,0)->text(),QString("U1"));QAction*tracksAction=nullptr;QAction*padsAction=nullptr;QAction*copperDensityAction=nullptr;QAction*thermalAction=nullptr;for(auto*action:window.findChildren<QAction*>()){if(action->text()=="Pistes")tracksAction=action;if(action->text()=="Pads")padsAction=action;if(action->text()=="Cuivre")copperDensityAction=action;if(action->text()=="Vue dissipative")thermalAction=action;}QVERIFY(tracksAction);QVERIFY(!padsAction);QVERIFY(copperDensityAction);QVERIFY(thermalAction);const double initialScale=view->transform().m11();const QPointF local(view->viewport()->rect().center());QWheelEvent wheel(local,view->mapToGlobal(local.toPoint()),{},{0,120},Qt::NoButton,Qt::NoModifier,Qt::NoScrollPhase,false);QApplication::sendEvent(view->viewport(),&wheel);QVERIFY(view->transform().m11()>initialScale);const auto zoomed=view->transform().m11();thermalAction->trigger();QCoreApplication::processEvents();QVERIFY(legend->isVisible());QCOMPARE(view->transform().m11(),zoomed);bool associatedTooltip=false;for(auto*item:view->scene()->items())if(item->data(0).toString()=="U1"&&item->data(1).toString()=="component-shape")associatedTooltip=item->toolTip().contains("mW/mm²")&&item->toolTip().contains("Puissance");QVERIFY(associatedTooltip);layerSelector->setCurrentIndex(1);QCoreApplication::processEvents();QCOMPARE(table->rowCount(),0);QVERIFY(!thermalAction->isEnabled());QVERIFY(!legend->isVisible());tracksAction->setChecked(true);copperDensityAction->setChecked(true);QCoreApplication::processEvents();QVERIFY(std::ranges::any_of(view->scene()->items(),[](auto*item){return item->data(1).toString()=="copper-track"&&item->data(4).toString()=="WIR2";}));QVERIFY(std::ranges::any_of(view->scene()->items(),[](auto*item){return item->data(1).toString()=="copper";}));QVERIFY(std::ranges::none_of(view->scene()->items(),[](auto*item){return item->data(1).toString()=="component-shape";}));layerSelector->setCurrentIndex(2);QCoreApplication::processEvents();QCOMPARE(table->rowCount(),1);QCOMPARE(table->item(0,0)->text(),QString("U2"));QVERIFY(thermalAction->isEnabled());QVERIFY(std::ranges::none_of(view->scene()->items(),[](auto*item){return item->data(1).toString()=="copper-track"&&item->data(4).toString()=="WIR2";}));QGraphicsItem*bottomCopper=nullptr;for(auto*item:view->scene()->items())if(item->data(1).toString()=="copper")bottomCopper=item;QVERIFY(bottomCopper);QVERIFY(std::abs(bottomCopper->sceneBoundingRect().left()-20.0)<1e-6);QVERIFY(std::abs(bottomCopper->sceneBoundingRect().right()-30.0)<1e-6);}

void PresentationTests::initTestCase() {
  QCoreApplication::setOrganizationName("PowerBudgetToolTests");
  QCoreApplication::setApplicationName("PresentationTests");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                     QDir::tempPath() + "/pbt-presentation-tests");
  QSettings{}.clear();
}

void PresentationTests::init() { QSettings{}.clear(); }

void PresentationTests::blockCardsAdaptToPortsAndExposeStableAnchors(){const auto in1=newId<BlockPortTag>(),in2=newId<BlockPortTag>(),out=newId<BlockPortTag>();std::vector<BlockCardPort> ports{{in1,"Very long input rail name",PortDirection::Input},{in2,"Second input",PortDirection::Input},{out,"Output",PortDirection::Output}};BlockCardItem card({"A long hierarchical block name","BLOC • 2/3 ON • 2/3 alimentés",{},CardVisualState::Partial,1.0,0.8,0.2},ports,[](QPointF){},[]{});QVERIFY(card.rect().width()>=300);QVERIFY(card.rect().height()>120);QVERIFY(card.portAnchor(in1).y()>120);QCOMPARE(card.portAnchor(in1).x(),0.0);QCOMPARE(card.portAnchor(out).x(),card.rect().width());QVERIFY(card.portAnchor(in2).y()>card.portAnchor(in1).y());BlockCardItem empty({"Empty","BLOC • 0/0 ON • 0/0 alimentés",{},CardVisualState::Off,0.0,0.0,0.0},{},[](QPointF){},[]{});QCOMPARE(empty.rect().height(),120.0);HierarchicalPortItem input(PortDirection::Input,"IN","R",[](QPointF){}),output(PortDirection::Output,"OUT","R",[](QPointF){});QVERIFY(input.boundingRect().center().x()<0);QVERIFY(output.boundingRect().center().x()>0);}

void PresentationTests::projectNameIsSharedByRootTabAndBlockTree() {
  MainWindow window;
  auto *tabs = window.findChild<QTabBar *>("schematicTabs");
  auto *tree = window.findChild<QTreeWidget *>("blocksTree");
  QVERIFY(tabs);
  QVERIFY(tree);
  QTRY_COMPARE(tree->topLevelItemCount(), 1);
  QCOMPARE(tabs->tabText(0), QString("Nouveau projet"));
  QCOMPARE(tree->topLevelItem(0)->text(0), tabs->tabText(0));
}

void PresentationTests::profileEditorExposesBlockLossLimits() {
  MainWindow window;
  auto *table = window.findChild<QTableWidget *>("blockProfileTable");
  QVERIFY(table);
  QCOMPARE(table->columnCount(), 2);
  QCOMPARE(table->horizontalHeaderItem(0)->text(), QStringLiteral("Bloc"));
  QCOMPARE(table->horizontalHeaderItem(1)->text(),
           QStringLiteral("Pertes max. (W)"));
}

void PresentationTests::containerEditorLivesInPropertiesInspector() {
  MainWindow window;
  auto *properties = window.findChild<QDockWidget *>("propertiesDock");
  auto *containerPanel =
      window.findChild<QWidget *>("containerInspectorPanel");
  QVERIFY(properties);
  QVERIFY(containerPanel);
  QCOMPARE(containerPanel->parentWidget(), properties->widget());
  QVERIFY(!window.findChild<QDockWidget *>("containersDock"));
  QVERIFY(containerPanel->findChild<QTableWidget *>(
      "containerInspectorMembers"));
}

void PresentationTests::mainWindowCompletesBackgroundCalculation() {
  MainWindow window;
  window.show();
  auto *status = window.findChild<QLabel *>("calculationStatus");
  QVERIFY(status);
  QTRY_VERIFY_WITH_TIMEOUT(status->text() != QStringLiteral("Calcul…"), 5000);
  QVERIFY(status->text().contains(QStringLiteral("Valide")));
}

void PresentationTests::fileMenuExposesNewProjectAction() {
  MainWindow window;
  auto *action = window.findChild<QAction *>("newProjectAction");
  QVERIFY(action);
  QCOMPARE(action->text(), QStringLiteral("Nouveau projet"));
  QCOMPARE(action->shortcut(), QKeySequence::New);
  QVERIFY(action->isEnabled());

  action->trigger();
  QCOMPARE(window.windowTitle(), QStringLiteral("Power Budget Tool V2"));
}

void PresentationTests::analysisTreeUsesCompactResizableColorColumn() {
  ProjectService service;
  auto source = makeSource("Source", {12});
  auto load = makeLoad("Charge", {3});
  const auto sourceOutput = *source.output;
  const auto loadInput = *load.input;
  QVERIFY(service.addComponent(source, {0, 0}).accepted);
  QVERIFY(service.addComponent(load, {200, 0}).accepted);
  QVERIFY(service.dropConnection(sourceOutput, loadInput, {200, 0}).accepted);
  const auto mode = newId<ModeTag>();
  QVERIFY(service.createMode(mode, "Nominal").accepted);
  const auto scenario = newId<ScenarioTag>();
  QVERIFY(service.createScenario(scenario, "Mission").accepted);
  QVERIFY(service.addScenarioSegment(scenario, mode, {10}).accepted);

  PowerAnalysisWindow window(service);
  window.refresh(scenario);
  window.show();

  auto *tree = window.findChild<QTreeWidget *>("analysisEntityTree");
  QVERIFY(tree);
  QCOMPARE(tree->header()->sectionResizeMode(0), QHeaderView::Interactive);
  QCOMPARE(tree->header()->sectionResizeMode(1), QHeaderView::Interactive);

  QTreeWidgetItem *coloredItem = nullptr;
  for (int groupIndex = 0; groupIndex < tree->topLevelItemCount();
       ++groupIndex) {
    auto *group = tree->topLevelItem(groupIndex);
    for (int childIndex = 0; childIndex < group->childCount(); ++childIndex)
      if (!group->child(childIndex)->icon(1).isNull()) {
        coloredItem = group->child(childIndex);
        break;
      }
    if (coloredItem)
      break;
  }
  QVERIFY(coloredItem);
  QCOMPARE(coloredItem->icon(1).actualSize({64, 64}), QSize(14, 14));

  const int initialWidth = tree->columnWidth(0);
  tree->setColumnWidth(0, initialWidth + 40);
  QCOMPARE(tree->columnWidth(0), initialWidth + 40);

  auto *chart = window.findChild<QGraphicsView *>("powerChartView");
  QVERIFY(chart);
  QTRY_VERIFY_WITH_TIMEOUT(chart->scene()->items().size() > 2, 5000);
}

void PresentationTests::analysisTreeMirrorsBlocksContainersAndSearches() {
  ProjectService service;
  auto source=makeSource("Source",{12}),converter=makeDcDcConverter("Convertisseur",{5},{{{0},{0.9}}}),load=makeLoad("Charge interne",{2});
  const auto sourceId=source.id,converterId=converter.id,loadId=load.id;
  QVERIFY(service.addComponent(source,{0,0}).accepted);QVERIFY(service.addComponent(converter,{100,0}).accepted);QVERIFY(service.addComponent(load,{200,0}).accepted);
  Container parent{newId<ContainerTag>(),"Alimentation",{}, {converterId}};QVERIFY(service.createContainer(parent).accepted);
  Container child{newId<ContainerTag>(),"Charges",parent.id,{loadId}};QVERIFY(service.createContainer(child).accepted);
  HierarchicalBlock block{newId<BlockTag>(),"Carte FPGA"};block.components={converterId,loadId};block.containers={parent.id};QVERIFY(service.createBlock(block).accepted);
  const auto mode=newId<ModeTag>();QVERIFY(service.createMode(mode,"Nominal").accepted);const auto scenario=newId<ScenarioTag>();QVERIFY(service.createScenario(scenario,"Mission").accepted);QVERIFY(service.addScenarioSegment(scenario,mode,{1}).accepted);
  PowerAnalysisWindow window(service);window.refresh(scenario);auto*tree=window.findChild<QTreeWidget*>("analysisEntityTree");QVERIFY(tree);QCOMPARE(tree->topLevelItemCount(),1);
  auto find=[&](const QString&text){const auto matches=tree->findItems(text,Qt::MatchExactly|Qt::MatchRecursive);return matches.isEmpty()?static_cast<QTreeWidgetItem*>(nullptr):matches.front();};
  auto*blockItem=find("Carte FPGA");auto*parentItem=find("Alimentation");auto*childItem=find("Charges");auto*loadItem=find("Charge interne");QVERIFY(blockItem);QVERIFY(parentItem);QVERIFY(childItem);QVERIFY(loadItem);QCOMPARE(parentItem->parent(),blockItem);QCOMPARE(childItem->parent(),parentItem);QCOMPARE(loadItem->parent(),childItem);QVERIFY(!blockItem->isExpanded());
  auto*search=window.findChild<QLineEdit*>("analysisEntitySearch");QVERIFY(search);search->setText("Charge interne");QVERIFY(!loadItem->isHidden());QVERIFY(childItem->isExpanded());QCOMPARE(tree->findItems("Convertisseur",Qt::MatchExactly|Qt::MatchRecursive).size(),1);
  Q_UNUSED(sourceId);
}

void PresentationTests::analysisTreeDeduplicatesRailsAcrossBlockPorts() {
  ProjectService service;
  auto source = makeSource("Source", {12});
  auto load = makeLoad("Charge", {2});
  QVERIFY(service.addComponent(source, {0, 0}).accepted);
  QVERIFY(service.addComponent(load, {200, 0}).accepted);
  QVERIFY(service.dropConnection(*source.output, *load.input, {100, 0}).accepted);
  const auto created = service.createBlockFromSelection(
      "Carte", std::nullopt, {load.id}, {}, {});
  QVERIFY(created.operation.accepted);
  QCOMPARE(service.project().schematic.nets().size(), size_t(2));
  const auto mode = newId<ModeTag>();
  const auto scenario = newId<ScenarioTag>();
  QVERIFY(service.createMode(mode, "Nominal").accepted);
  QVERIFY(service.createScenario(scenario, "Mission").accepted);
  QVERIFY(service.addScenarioSegment(scenario, mode, {1}).accepted);

  PowerAnalysisWindow window(service);
  window.refresh(scenario);
  auto *tree = window.findChild<QTreeWidget *>("analysisEntityTree");
  QVERIFY(tree);
  QTreeWidgetItem *rails = nullptr;
  std::function<void(QTreeWidgetItem *)> locate = [&](QTreeWidgetItem *item) {
    if (item->text(0) == "Rails") rails = item;
    for (int index = 0; index < item->childCount(); ++index)
      locate(item->child(index));
  };
  locate(tree->invisibleRootItem());
  QVERIFY(rails);
  QCOMPARE(rails->childCount(), 1);
  QCOMPARE(rails->child(0)->text(0), QString("12V"));
}

void PresentationTests::auxiliaryWindowsAreUniqueAndIndependent() {
  MainWindow window;
  window.show();
  auto *scenarioAction =
      window.findChild<QAction *>("showScenarioEditorAction");
  auto *analysisAction =
      window.findChild<QAction *>("showPowerAnalysisAction");
  QVERIFY(scenarioAction);
  QVERIFY(analysisAction);

  scenarioAction->trigger();
  auto *scenarioWindow = dynamic_cast<ScenarioEditorWindow *>(
      window.findChild<QWidget *>("scenarioEditorWindow"));
  QVERIFY(scenarioWindow);
  QVERIFY(scenarioWindow->isWindow());
  QVERIFY(scenarioWindow->isVisible());
  QVERIFY(scenarioWindow->findChild<QComboBox *>("scenarioProfileSelector"));
  scenarioWindow->close();
  QVERIFY(!scenarioWindow->isVisible());
  scenarioAction->trigger();
  QCOMPARE(window.findChildren<QWidget *>("scenarioEditorWindow").size(), 1);

  analysisAction->trigger();
  auto *analysisWindow = dynamic_cast<PowerAnalysisWindow *>(
      window.findChild<QWidget *>("powerAnalysisWindow"));
  QVERIFY(analysisWindow);
  QVERIFY(analysisWindow->isWindow());
  QVERIFY(analysisWindow->isVisible());
  QCOMPARE(window.findChildren<QWidget *>("powerAnalysisWindow").size(), 1);
}

void PresentationTests::graphicsViewsUseTheExpectedZoomAxes() {
  QGraphicsScene diagramScene;
  diagramScene.addRect(0, 0, 1000, 500);
  NavigableGraphicsView diagram(&diagramScene,
                                NavigableGraphicsView::Mode::Diagram);
  diagram.resize(500, 300);
  diagram.show();
  const QPointF local(200, 120);
  const QPointF diagramAnchor = diagram.mapToScene(local.toPoint());
  QWheelEvent diagramWheel(local, diagram.mapToGlobal(local.toPoint()), {},
                           {0, 120}, Qt::NoButton, Qt::NoModifier,
                           Qt::NoScrollPhase, false);
  QApplication::sendEvent(diagram.viewport(), &diagramWheel);
  QVERIFY(diagram.transform().m11() > 1.0);
  QCOMPARE(diagram.transform().m11(), diagram.transform().m22());
  QVERIFY(QLineF(diagramAnchor, diagram.mapToScene(local.toPoint())).length() <
          2.0);

  QGraphicsScene timelineScene;
  timelineScene.addRect(0, 0, 2000, 300);
  NavigableGraphicsView timeline(
      &timelineScene, NavigableGraphicsView::Mode::HorizontalTimeline);
  timeline.resize(500, 300);
  timeline.show();
  int viewportChanges = 0;
  timeline.setViewportChangedCallback(
      [&](QRectF) { ++viewportChanges; });
  const double timelineAnchor = timeline.mapToScene(local.toPoint()).x();
  QWheelEvent timelineWheel(local, timeline.mapToGlobal(local.toPoint()), {},
                            {0, 120}, Qt::NoButton, Qt::NoModifier,
                            Qt::NoScrollPhase, false);
  QApplication::sendEvent(timeline.viewport(), &timelineWheel);
  QVERIFY(timeline.transform().m11() > 1.0);
  QCOMPARE(timeline.transform().m22(), 1.0);
  QVERIFY(std::abs(timelineAnchor - timeline.mapToScene(local.toPoint()).x()) <
          2.0);
  QVERIFY(viewportChanges > 1);
  timeline.fitContent();
  QCOMPARE(timeline.transform().m22(), 1.0);
}

void PresentationTests::recentFilesMigrateAndDiscardMissingEntries() {
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString existing = directory.filePath("project.pbt.json");
  QFile file(existing);
  QVERIFY(file.open(QIODevice::WriteOnly));
  file.write("{}");
  file.close();
  {
    QSettings settings;
    settings.setValue("recentProject", existing);
    settings.setValue("recentProjects",
                      QStringList{directory.filePath("missing.pbt.json")});
    settings.sync();
  }
  QVERIFY(QFileInfo::exists(existing));
  QCOMPARE(QSettings{}.value("recentProject").toString(), existing);

  MainWindow window;
  auto *menu = window.findChild<QMenu *>("recentFilesMenu");
  QVERIFY(menu);
  QVERIFY(menu->isEnabled());
  QVERIFY(menu->actions().front()->text().contains("project.pbt.json"));
  QCOMPARE(QSettings{}.value("recentProjects").toStringList(),
           QStringList{QFileInfo(existing).absoluteFilePath()});
}

void PresentationTests::workspaceRestoresDockVisibility() {
  {
    MainWindow first;
    first.show();
    auto *modes = first.findChild<QDockWidget *>("modesDock");
    QVERIFY(modes);
    modes->hide();
    first.resize(740, 690);
    first.close();
  }
  QVERIFY(!QSettings{}.value("ui/layout/v1/main/geometry").toByteArray().isEmpty());
  MainWindow restored;
  auto *modes = restored.findChild<QDockWidget *>("modesDock");
  QVERIFY(modes);
  QVERIFY(!modes->toggleViewAction()->isChecked());
  QVERIFY(restored.frameGeometry().intersects(
      QGuiApplication::primaryScreen()->availableGeometry()));
}

void PresentationTests::componentCardsKeepStableGeometryAndElideLongNames() {
  const QString longName = QStringLiteral(
      "Convertisseur alimentation auxiliaire scientifique particulièrement long");
  ComponentCardContent content{longName,
                               QStringLiteral("DC/DC"),
                               {},
                               CardVisualState::Unpowered,
                               0.0,
                               0.0,
                               0.0};
  ComponentCardItem card(content, [](QPointF) {}, [] {});
  QCOMPARE(card.rect(), QRectF(0, 0, 260, 120));
  QCOMPARE(ComponentCardItem::inputAnchor(), QPointF(0, 60));
  QCOMPARE(ComponentCardItem::outputAnchor(), QPointF(260, 60));
  QVERIFY(!ComponentCardItem::nameArea().intersects(
      ComponentCardItem::badgeArea()));
  const auto lines = card.displayedNameLines();
  QVERIFY(lines.size() <= 2);
  QCOMPARE(lines.size(), 2);
  QVERIFY(lines.back().endsWith(QChar(0x2026)));
  QCOMPARE(card.toolTip(), longName);

  for (const auto state : {CardVisualState::Powered, CardVisualState::Partial, CardVisualState::Off,
                           CardVisualState::Unpowered,
                           CardVisualState::Warning, CardVisualState::Error}) {
    content.state = state;
    ComponentCardItem stateCard(content, [](QPointF) {}, [] {});
    QCOMPARE(stateCard.boundingRect(), card.boundingRect());
  }
}

void PresentationTests::componentCardsUseSharedIconsAndDistinctStates() {
  const std::vector<Component> components{
      makeSource("Source", {12}),
      makeLoad("Charge", {2}),
      makeLinearConverter("Linear", {5}),
      makeDcDcConverter("DC/DC", {5}, {{{0}, {0.9}}}),
      makeCustomLawComponent("Custom", {5}, "Pout")};
  const QStringList expectedTypes{QStringLiteral("SOURCE"),
                                  QStringLiteral("CHARGE"),
                                  QStringLiteral("CV LINÉAIRE"),
                                  QStringLiteral("DC/DC"),
                                  QStringLiteral("LOI PERSONNALISÉE")};
  for (std::size_t index = 0; index < components.size(); ++index) {
    QCOMPARE(componentTypeName(components[index].spec),
             expectedTypes[static_cast<qsizetype>(index)]);
    QVERIFY(!componentIconPath(components[index].spec).isEmpty());
    QVERIFY(!componentIconPixmap(components[index].spec,
                                 QApplication::palette(), {32, 32})
                 .isNull());
  }

  QList<QImage> renderings;
  for (const auto state : {CardVisualState::Powered, CardVisualState::Partial, CardVisualState::Off,
                           CardVisualState::Unpowered,
                           CardVisualState::Warning, CardVisualState::Error}) {
    QGraphicsScene scene;
    auto *card = new ComponentCardItem(
        {QStringLiteral("Test"), QStringLiteral("DC/DC"),
         componentIconPixmap(components[3].spec, QApplication::palette(),
                             {32, 32}),
         state, state == CardVisualState::Error ? std::nullopt
                                                : std::optional(1.0),
         state == CardVisualState::Error ? std::nullopt
                                        : std::optional(0.9),
         state == CardVisualState::Error ? std::nullopt
                                        : std::optional(0.1)},
        [](QPointF) {}, [] {});
    scene.addItem(card);
    QImage image(260, 120, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    scene.render(&painter, QRectF(0, 0, 260, 120), QRectF(0, 0, 260, 120));
    renderings.push_back(image);
  }
  for (int first = 0; first < renderings.size(); ++first)
    for (int second = first + 1; second < renderings.size(); ++second)
      QVERIFY(renderings[first] != renderings[second]);
}

void PresentationTests::containerHeadersStayCompactAndExposeWarnings() {
  const QRectF bounds(10, 20, 500, 280);
  const QString longName = QStringLiteral(
      "Conteneur alimentation auxiliaire scientifique particulièrement long");
  const auto icon = themedIcon(":/icons/resources/container.svg",
                               QApplication::palette())
                        .pixmap(24, 24);
  ContainerFrameItem normal(
      bounds, {longName, icon, 5.0, 4.0, 1.0, std::nullopt}, [] {});
  ContainerFrameItem warning(bounds, {longName, icon, 5.0, 4.0, 1.0, 0.8},
                             [] {});

  QCOMPARE(normal.rect(), bounds);
  QCOMPARE(warning.rect(), bounds);
  QVERIFY(!normal.hasWarning());
  QVERIFY(warning.hasWarning());
  QVERIFY(normal.headerRect().width() >=
          ContainerFrameItem::MinimumHeaderWidth);
  QVERIFY(normal.headerRect().width() <=
          ContainerFrameItem::MaximumHeaderWidth);
  QVERIFY(warning.headerRect().right() <= bounds.right() - 8);
  QVERIFY(normal.displayedName().endsWith(QChar(0x2026)));
  QCOMPARE(normal.toolTip(), longName);
  QVERIFY(warning.toolTip().contains(QStringLiteral("Pertes : 1 W")));
  QVERIFY(warning.toolTip().contains(QStringLiteral("Limite : 0.8 W")));

  QImage normalImage(520, 300, QImage::Format_ARGB32_Premultiplied);
  QImage warningImage(520, 300, QImage::Format_ARGB32_Premultiplied);
  normalImage.fill(Qt::transparent);
  warningImage.fill(Qt::transparent);
  {
    QGraphicsScene scene;
    scene.addItem(new ContainerFrameItem(
        bounds, {longName, icon, 5.0, 4.0, 1.0, std::nullopt}, [] {}));
    QPainter painter(&normalImage);
    scene.render(&painter, normalImage.rect(), bounds.adjusted(-2, -2, 2, 2));
  }
  {
    QGraphicsScene scene;
    scene.addItem(new ContainerFrameItem(
        bounds, {longName, icon, 5.0, 4.0, 1.0, 0.8}, [] {}));
    QPainter painter(&warningImage);
    scene.render(&painter, warningImage.rect(), bounds.adjusted(-2, -2, 2, 2));
  }
  QVERIFY(normalImage != warningImage);
}

void PresentationTests::containerHeaderKeepsFrameInteraction() {
  bool toggled = false;
  QGraphicsScene scene;
  auto *item = new ContainerFrameItem(
      {0, 0, 320, 220},
      {QStringLiteral("Conteneur"),
       themedIcon(":/icons/resources/container.svg", QApplication::palette())
           .pixmap(24, 24),
       2.0, 1.0, 1.0, std::nullopt},
      [&] { toggled = true; });
  scene.addItem(item);
  QGraphicsView view(&scene);
  view.resize(400, 300);
  view.show();
  const QPoint headerPoint = view.mapFromScene(item->headerRect().center());
  QTest::mouseDClick(view.viewport(), Qt::LeftButton, Qt::NoModifier,
                    headerPoint);
  QVERIFY(toggled);
}

void PresentationTests::temporalLabelsAndPensStayInvariantDuringZoom() {
  QGraphicsScene scene;
  auto *text = scene.addText(QStringLiteral("10 s"));
  text->setFlag(QGraphicsItem::ItemIgnoresTransformations);
  QPen pen(Qt::blue, 2);
  pen.setCosmetic(true);
  auto *line = scene.addLine(0, 30, 1000, 30, pen);
  NavigableGraphicsView view(
      &scene, NavigableGraphicsView::Mode::HorizontalTimeline);
  view.resize(500, 180);
  view.show();
  const QSizeF before =
      text->deviceTransform(view.viewportTransform())
          .mapRect(text->boundingRect())
          .size();
  const QPointF local(220, 80);
  QWheelEvent wheel(local, view.mapToGlobal(local.toPoint()), {}, {0, 240},
                    Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
  QApplication::sendEvent(view.viewport(), &wheel);
  const QSizeF after =
      text->deviceTransform(view.viewportTransform())
          .mapRect(text->boundingRect())
          .size();
  QVERIFY(std::abs(before.width() - after.width()) < 0.01);
  QVERIFY(std::abs(before.height() - after.height()) < 0.01);
  QVERIFY(line->pen().isCosmetic());

  ProjectService service;
  auto load = makeLoad("Charge", {1});
  QVERIFY(service.addComponent(load, {0, 0}).accepted);
  const auto mode = newId<ModeTag>();
  QVERIFY(service.createMode(mode, "Mode de fonctionnement long").accepted);
  const auto scenario = newId<ScenarioTag>();
  QVERIFY(service.createScenario(scenario, "Mission").accepted);
  QVERIFY(service.addScenarioSegment(scenario, mode, {20}).accepted);
  ScenarioEditorWindow editor(service, [] {},
                              [](auto, auto) {}, [] {}, [] {});
  editor.show();
  auto *timeline =
      editor.findChild<QGraphicsView *>("scenarioTimelineView");
  QVERIFY(timeline);
  QTRY_VERIFY_WITH_TIMEOUT(!timeline->scene()->items().empty(), 5000);
  for (auto *item : timeline->scene()->items())
    if (auto *label = dynamic_cast<QGraphicsTextItem *>(item))
      QVERIFY(label->flags().testFlag(
          QGraphicsItem::ItemIgnoresTransformations));

  PowerAnalysisWindow analysis(service);
  analysis.refresh(scenario);
  analysis.show();
  auto *legend = analysis.findChild<QListWidget *>("powerChartLegend");
  auto *chart = analysis.findChild<QGraphicsView *>("powerChartView");
  QVERIFY(legend);
  QVERIFY(chart);
  QTRY_VERIFY_WITH_TIMEOUT(legend->count() > 0, 5000);
  for (auto *item : chart->scene()->items())
    if (auto *label = dynamic_cast<QGraphicsTextItem *>(item))
      QVERIFY(label->flags().testFlag(
          QGraphicsItem::ItemIgnoresTransformations));
}

void PresentationTests::schematicItemsSeparateStateSelectionAndInteraction() {
  QPainterPath path(QPointF(0, 20));
  path.lineTo(180, 20);
  QGraphicsScene poweredScene;
  poweredScene.addItem(new ConnectionGraphicsItem(
      path, EntityState::Powered, false, false, [](QPointF) {}, [](bool) {}));
  QGraphicsScene selectedScene;
  selectedScene.addItem(new ConnectionGraphicsItem(
      path, EntityState::Powered, true, false, [](QPointF) {}, [](bool) {}));
  QImage powered(200, 40, QImage::Format_ARGB32_Premultiplied);
  QImage selected(200, 40, QImage::Format_ARGB32_Premultiplied);
  powered.fill(Qt::transparent);
  selected.fill(Qt::transparent);
  {
    QPainter painter(&powered);
    poweredScene.render(&painter, powered.rect(), {-10, 0, 200, 40});
  }
  {
    QPainter painter(&selected);
    selectedScene.render(&painter, selected.rect(), {-10, 0, 200, 40});
  }
  QVERIFY(powered != selected);

  PortGraphicsItem input(PortDirection::Input, [](QPointF) {}, [](bool) {});
  PortGraphicsItem output(PortDirection::Output, [](QPointF) {}, [](bool) {});
  QVERIFY(input.flags().testFlag(QGraphicsItem::ItemIgnoresTransformations));
  QVERIFY(output.flags().testFlag(QGraphicsItem::ItemIgnoresTransformations));
  input.setCompatible(true);
  QCOMPARE(input.boundingRect(), QRectF(-8, -8, 16, 16));

  EndpointGraphicsItem endpoint(false, [](QPointF) {}, [](bool) {});
  WaypointGraphicsItem waypoint([](QPointF) {}, [] {});
  QVERIFY(endpoint.flags().testFlag(
      QGraphicsItem::ItemIgnoresTransformations));
  QVERIFY(waypoint.flags().testFlag(
      QGraphicsItem::ItemIgnoresTransformations));

  RailLabelGraphicsItem rail(QStringLiteral("5V"),
                             QStringLiteral("5V\nTension : 5 V\nPuissance : 2 W"),
                             true, [](QPointF) {});
  QVERIFY(rail.flags().testFlag(QGraphicsItem::ItemIgnoresTransformations));
  QCOMPARE(rail.toolTip(),
           QStringLiteral("5V\nTension : 5 V\nPuissance : 2 W"));
}

void PresentationTests::helpMenuOpensSearchableContextualManual() {
  QCoreApplication::setApplicationVersion("1.0.0");
  MainWindow window;
  window.show();
  auto *manualAction = window.findChild<QAction *>("userManualAction");
  QVERIFY(manualAction);
  QCOMPARE(manualAction->shortcut(), QKeySequence::HelpContents);
  manualAction->trigger();

  auto *help = window.findChild<HelpWindow *>();
  QVERIFY(help);
  QVERIFY(help->isVisible());
  auto *browser = help->findChild<QTextBrowser *>("helpBrowser");
  auto *search = help->findChild<QLineEdit *>("helpSearch");
  auto *contents = help->findChild<QTreeWidget *>("helpContents");
  QVERIFY(browser);
  QVERIFY(search);
  QVERIFY(contents);
  QVERIFY(contents->topLevelItemCount() >= 10);
  QVERIFY(browser->toPlainText().contains("Schéma électrique"));
  QVERIFY(browser->toPlainText().contains("assistance de systèmes"));
  QVERIFY(!QImage(":/icons/resources/manual-main.png").isNull());
  QVERIFY(!QImage(":/icons/resources/manual-scenarios.png").isNull());
  QVERIFY(!QImage(":/icons/resources/manual-analysis.png").isNull());
  QVERIFY(QFile(":/icons/NOTICE.md").exists());
  QVERIFY(QFile(":/icons/LICENSES/LGPL-3.0.txt").exists());

  help->showSection("analysis");
  QCOMPARE(browser->source().fragment(), QStringLiteral("analysis"));
  search->setText("instantané");
  QVERIFY(QMetaObject::invokeMethod(search, "returnPressed"));
  QVERIFY(browser->textCursor().hasSelection());
}

QTEST_MAIN(PresentationTests)
#include "presentation_tests.moc"
