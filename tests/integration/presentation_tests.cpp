// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include <QtTest>
#include <odbdesign/widgets/stackup_widget.h>

#include <algorithm>

#include "presentation/main_window.h"
#include "persistence/odb_importer.h"
#include "persistence/project_bundle.h"
#include <QtCore/private/qzipwriter_p.h>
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
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QDockWidget>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGraphicsScene>
#include <QGraphicsTextItem>
#include <QGraphicsView>
#include <QHeaderView>
#include <QHelpEvent>
#include <QImage>
#include <QLabel>
#include <QLineF>
#include <QLineEdit>
#include <QInputDialog>
#include <QListWidget>
#include <QMenu>
#include <QSettings>
#include <QPushButton>
#include <QScreen>
#include <QTemporaryDir>
#include <QTabBar>
#include <QTimer>
#include <QMessageBox>
#include <QStatusBar>
#include <QToolTip>
#include <QToolBar>
#include <QToolButton>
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
  void schematicToolbarCreatesEmptyBlocks();
  void newComponentWaitsForPlacement();
  void fileMenuExposesNewProjectAction();
  void savesProjectUnderAnotherFileName();
  void schematicSelectionAndRailLabelVisibility();
  void rendersContainerBlocksAndMarksPortNc();
  void browsesSavedModeWithoutChangingCurrentState();
  void projectNameIsSharedByRootTabAndBlockTree();
  void profileEditorExposesBlockLossLimits();
  void containerEditorLivesInPropertiesInspector();
  void analysisTreeUsesCompactResizableColorColumn();
  void analysisTreeMirrorsBlocksContainersAndSearches();
  void analysisRevealsComponentInNestedBlock();
  void analysisTreeShowsPublishedAndComponentPorts();
  void auxiliaryWindowsAreUniqueAndIndependent();
  void graphicsViewsUseTheExpectedZoomAxes();
  void recentFilesMigrateAndDiscardMissingEntries();
  void backgroundAutosaveCanBeRecoveredAndSuperseded();
  void workspaceRestoresDockVisibility();
  void componentCardsKeepStableGeometryAndElideLongNames();
  void componentCardsUseSharedIconsAndDistinctStates();
  void blockCardsAdaptToPortsAndExposeStableAnchors();
  void blockCardsCombinePartialAndPowerLimitBadges();
  void containerHeadersStayCompactAndExposeWarnings();
  void containerHeaderKeepsFrameInteraction();
  void temporalLabelsAndPensStayInvariantDuringZoom();
  void schematicItemsSeparateStateSelectionAndInteraction();
  void helpMenuOpensSearchableContextualManual();
  void odbDesignSynchronizesBoardAndTable();
  void odbDesignSynchronizesGenericPlacementsAfterReload();
  void duplicatedNestedBoardRemainsIndependentAfterReload();
  void duplicatedBlockRetainsPublishedRailAfterDeletion_data();
  void duplicatedBlockRetainsPublishedRailAfterDeletion();
  void reordersPublishedPortsAndSavesTheirOrder();
};

void PresentationTests::reordersPublishedPortsAndSavesTheirOrder() {
  using namespace pbt::persistence;
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  ProjectService service;
  const HierarchicalBlock block{newId<BlockTag>(), "Carte"};
  QVERIFY(service.createBlock(block).accepted);
  const auto publish = [&](Component component, PortDirection direction, const char* name) {
    const auto port = direction == PortDirection::Input ? component.input : component.output;
    QVERIFY(service.addComponent(component, {0, 0}, block.id).accepted);
    QVERIFY(service.dropConnection(*port, std::nullopt, {100, 0}).accepted);
    const auto& nets = service.project().schematic.nets();
    const auto rail = std::ranges::find_if(nets, [&](const auto& entry) {
      return entry.second.connections.front().endpointA == port;
    });
    QVERIFY(rail != nets.end());
    QVERIFY(service.addBlockPort(block.id, rail->first, direction, name).accepted);
  };
  publish(makeLoad("Charge A", {1}), PortDirection::Input, "VIN_A");
  publish(makeSource("Source locale", {5}), PortDirection::Output, "VOUT");
  publish(makeLoad("Charge B", {2}), PortDirection::Input, "VIN_B");
  const auto ports = service.project().blocks.at(block.id).ports;
  QCOMPARE(ports.size(), size_t(3));
  ProjectArchives archives;
  QString error;
  const auto path = directory.filePath("ordre-des-ports.pbt");
  QVERIFY2(ProjectBundle::save(service.project(), archives, path, &error), qPrintable(error));
  QSettings{}.setValue("recentProjects", QStringList{path});
  MainWindow window;
  window.show();
  auto* recent = window.findChild<QMenu*>("recentFilesMenu");
  auto* view = window.findChild<QGraphicsView*>("schematicView");
  auto* table = window.findChild<QTableWidget*>("blockPortsTable");
  auto* up = window.findChild<QPushButton*>("moveBlockPortUp");
  auto* down = window.findChild<QPushButton*>("moveBlockPortDown");
  QVERIFY(recent && !recent->actions().isEmpty() && view && table && up && down);
  recent->actions().front()->trigger();
  const auto card = [&]() -> BlockCardItem* {
    for (auto* item : view->scene()->items())
      if (auto* blockCard = dynamic_cast<BlockCardItem*>(item)) return blockCard;
    return nullptr;
  };
  QTRY_VERIFY(card());
  QVERIFY(card()->portAnchor(ports[0].id).y() < card()->portAnchor(ports[2].id).y());
  card()->setSelected(true);
  QTRY_COMPARE(table->rowCount(), 3);
  table->setCurrentCell(2, 0);
  up->click();
  QTRY_COMPARE(table->item(0, 0)->text(), QStringLiteral("VIN_B"));
  QCOMPARE(table->item(1, 0)->text(), QStringLiteral("VOUT"));
  QCOMPARE(table->currentRow(), 0);
  QVERIFY(card()->portAnchor(ports[2].id).y() < card()->portAnchor(ports[0].id).y());
  down->click();
  QTRY_COMPARE(table->item(0, 0)->text(), QStringLiteral("VIN_A"));
  up->click();
  QTRY_COMPARE(table->item(0, 0)->text(), QStringLiteral("VIN_B"));
  QAction* save = nullptr;
  for (auto* action : window.findChildren<QAction*>())
    if (action->text() == "Sauvegarder") { save = action; break; }
  QVERIFY(save);
  save->trigger();
  const auto reopened = ProjectBundle::load(path, archives);
  QVERIFY2(reopened.project, qPrintable(reopened.error));
  const auto& saved = reopened.project->blocks.at(block.id).ports;
  QCOMPARE(saved[0].id, ports[2].id);
  QCOMPARE(saved[0].internalRail, ports[2].internalRail);
  QCOMPARE(saved[1].id, ports[1].id);
  QCOMPARE(saved[2].id, ports[0].id);
}

void PresentationTests::duplicatedBlockRetainsPublishedRailAfterDeletion_data() {
  QTest::addColumn<bool>("deleteComponent");
  QTest::newRow("composant interne") << true;
  QTest::newRow("dernière liaison interne") << false;
}

void PresentationTests::duplicatedBlockRetainsPublishedRailAfterDeletion() {
  using namespace pbt::persistence;
  QFETCH(bool, deleteComponent);
  ProjectService service;
  const HierarchicalBlock original{newId<BlockTag>(), "Carte"};
  QVERIFY(service.createBlock(original).accepted);
  const auto source = makeSource("Source locale", {5});
  const auto load = makeLoad("Charge externe", {2});
  QVERIFY(service.addComponent(source, {0, 0}, original.id).accepted);
  QVERIFY(service.addComponent(load, {100, 0}).accepted);
  QVERIFY(service.dropConnection(*source.output, std::nullopt, {100, 0}).accepted);
  const auto originalRail = service.project().schematic.nets().begin()->first;
  QVERIFY(service.addBlockPort(original.id, originalRail, PortDirection::Output, "VOUT").accepted);

  BlockId copy;
  QVERIFY(service.duplicateBlock(original.id, &copy).accepted);
  const auto& copiedBlock = service.project().blocks.at(copy);
  const auto copiedSource = copiedBlock.components.front();
  const auto copiedPort = copiedBlock.ports.front();
  QVERIFY(copiedPort.internalRail != originalRail);
  const auto& connections = service.project().schematic.nets().at(copiedPort.internalRail).connections;
  QCOMPARE(connections.size(), size_t(1));
  const auto copiedConnection = connections.front().id;
  QVERIFY(service.connectToBlockPort(copy, copiedPort.id, *load.input).accepted);
  QCOMPARE(service.analyze().totalSourcePower.value, 2.);
  const auto deletion = deleteComponent ? service.deleteComponent(copiedSource)
                                       : service.deleteConnection(copiedConnection);
  QVERIFY(deletion.accepted);

  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  ProjectArchives archives;
  QString error;
  const auto path = directory.filePath("port-apres-suppression.pbt");
  QVERIFY2(ProjectBundle::save(service.project(), archives, path, &error), qPrintable(error));
  ProjectArchives reopenedArchives;
  auto reopened = ProjectBundle::load(path, reopenedArchives);
  QVERIFY2(reopened.project, qPrintable(reopened.error));
  const auto& project = *reopened.project;
  const auto& rails = project.schematic.nets();
  const auto& block = project.blocks.at(copy);
  QCOMPARE(block.ports.size(), size_t(1));
  QCOMPARE(block.ports.front().id, copiedPort.id);
  QCOMPARE(block.ports.front().internalRail, copiedPort.internalRail);
  QCOMPARE(project.presentation.blockPorts.at(copiedPort.id).position.x, 100.);
  QCOMPARE(project.presentation.blockPorts.at(copiedPort.id).position.y, 0.);
  QVERIFY(rails.contains(copiedPort.internalRail));
  QCOMPARE(rails.at(copiedPort.internalRail).scope, std::optional<BlockId>{copy});
  QVERIFY(rails.at(copiedPort.internalRail).connections.empty());
  QCOMPARE(rails.at(originalRail).connections.size(), size_t(1));
  QVERIFY(std::ranges::any_of(rails, [&](const auto& entry) {
    return !entry.second.scope && std::ranges::any_of(entry.second.connections, [&](const auto& edge) {
      return edge.blockEndpointA == copiedPort.id || edge.blockEndpointB == copiedPort.id;
    });
  }));
  QCOMPARE(project.schematic.components().contains(copiedSource), !deleteComponent);
  service.replaceProject(std::move(*reopened.project));
  QCOMPARE(service.analyze().components.at(load.id).state, EntityState::Unpowered);
}

void PresentationTests::duplicatedNestedBoardRemainsIndependentAfterReload() {
  using namespace pbt::persistence;
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const auto odbPath = directory.filePath("board.zip");
  QZipWriter writer(odbPath);
  writer.addFile("job/misc/info", QByteArray("UNITS=MM\nODB_VERSION_MAJOR=8\nODB_VERSION_MINOR=1\n"));
  writer.addFile("job/matrix/matrix", QByteArray(
      "STEP {\nNAME=pcb\n}\nLAYER {\nROW=1\nNAME=top\nCONTEXT=BOARD\nTYPE=SIGNAL\n}\n"));
  writer.addFile("job/steps/pcb/profile",
      QByteArray("U MM\nS P 0\nOB 0 0 I\nOS 20 0\nOS 20 10\nOS 0 10\nOS 0 0\nOE\nSE\n"));
  writer.addFile("job/steps/pcb/layers/comp_+_top/components",
      QByteArray("CMP 0 5 5 0 N U1 IC ;\nCMP 0 10 5 0 N U2 IC ;\n"));
  writer.addFile("job/steps/pcb/layers/top/features", QByteArray("U MM\n$0 r1000\nP 5 5 0 P 0 0\n"));
  writer.close();
  auto imported = OdbImporter::readArchive(odbPath);
  QVERIFY2(imported.board, qPrintable(imported.error));
  const auto hash = QString::fromStdString(imported.board->sourceSha256);

  ProjectService service;
  const HierarchicalBlock parent{newId<BlockTag>(), "Instrument"};
  const HierarchicalBlock board{newId<BlockTag>(), "Carte", parent.id};
  const HierarchicalBlock child{newId<BlockTag>(), "Module", board.id};
  QVERIFY(service.createBlock(parent).accepted);
  QVERIFY(service.createBlock(board).accepted);
  QVERIFY(service.createBlock(child).accepted);
  const auto source = makeSource("Source", {12});
  const auto load = makeLoad("Charge interne", {3});
  const auto outside = makeLoad("Charge externe", {2});
  QVERIFY(service.addComponent(source, {0, 0}, board.id).accepted);
  QVERIFY(service.addComponent(load, {200, 0}, child.id).accepted);
  QVERIFY(service.addComponent(outside, {400, 0}, parent.id).accepted);
  const Container inner{newId<ContainerTag>(), "Charge", {}, {load.id}};
  const Container outer{newId<ContainerTag>(), "Ensemble"};
  QVERIFY(service.createContainer(inner, {}, 10, child.id).accepted);
  QVERIFY(service.createContainer(outer, {inner.id}, 20, child.id).accepted);
  QVERIFY(service.dropConnection(*load.input, std::nullopt, {100, 0}).accepted);
  const auto childRail = service.project().schematic.nets().begin()->first;
  QVERIFY(service.addBlockPort(child.id, childRail, PortDirection::Input, "VIN").accepted);
  const auto input = service.project().blocks.at(child.id).ports.front().id;
  QVERIFY(service.connectToBlockPort(child.id, input, *source.output).accepted);
  const auto& nets = service.project().schematic.nets();
  const auto boardRailEntry = std::ranges::find_if(nets,
      [&](const auto& entry) { return entry.second.scope == board.id; });
  QVERIFY(boardRailEntry != nets.end());
  const auto boardRail = boardRailEntry->first;
  QVERIFY(service.addBlockPort(board.id, boardRail, PortDirection::Output, "VOUT").accepted);
  const auto output = service.project().blocks.at(board.id).ports.front().id;
  QVERIFY(service.connectToBlockPort(board.id, output, *outside.input).accepted);
  QVERIFY(service.setBlockBoard(board.id, std::move(imported.board)).accepted);
  QVERIFY(service.associateBoardTarget(board.id, "U1", child.id, false).operation.accepted);
  QVERIFY(service.associateBoardTarget(board.id, "U2", source.id, false).operation.accepted);

  BlockId copy;
  const auto duplicated = service.duplicateBlock(board.id, &copy);
  QVERIFY2(duplicated.accepted, duplicated.diagnostics.empty() ? "" : duplicated.diagnostics.front().message.c_str());
  QVERIFY(service.undo());
  QVERIFY(!service.project().blocks.contains(copy));
  QVERIFY(service.redo());
  const auto copiedChild = std::ranges::find_if(service.project().blocks,
      [&](const auto& entry) { return entry.second.parent == copy; });
  QVERIFY(copiedChild != service.project().blocks.end());
  const auto childCopy = copiedChild->first;
  QCOMPARE(copiedChild->second.containers.size(), size_t(1));
  const auto outerCopy = copiedChild->second.containers.front();
  QVERIFY(outerCopy != outer.id);
  const auto& containers = service.project().schematic.containers();
  const auto innerCopy = std::ranges::find_if(containers,
      [&](const auto& entry) { return entry.second.parent == outerCopy; });
  QVERIFY(innerCopy != containers.end() && innerCopy->first != inner.id);
  const auto loadCopy = innerCopy->second.components.front();
  const auto sourceCopy = service.project().blocks.at(copy).components.front();
  const auto outputCopy = service.project().blocks.at(copy).ports.front();
  QVERIFY(childCopy != child.id && loadCopy != load.id && sourceCopy != source.id);
  QVERIFY(outputCopy.id != output && outputCopy.internalRail != boardRail);

  ProjectArchives archives;
  QString error;
  QVERIFY2(archives.store(hash, imported.archiveBytes, &error), qPrintable(error));
  const auto path = directory.filePath("duplication.pbt");
  QVERIFY2(ProjectBundle::save(service.project(), archives, path, &error), qPrintable(error));
  auto restoredArchives = std::make_shared<ProjectArchives>();
  auto restored = ProjectBundle::load(path, *restoredArchives);
  QVERIFY2(restored.project, qPrintable(restored.error));
  QFile savedOdb(restoredArchives->path(hash));
  QVERIFY(savedOdb.open(QIODevice::ReadOnly));
  QCOMPARE(savedOdb.readAll(), imported.archiveBytes);

  ProjectService reopened;
  reopened.replaceProject(std::move(*restored.project));
  const auto& project = reopened.project();
  QCOMPARE(project.blocks.at(copy).parent, std::optional<BlockId>{parent.id});
  QCOMPARE(project.blocks.at(childCopy).parent, std::optional<BlockId>{copy});
  QCOMPARE(project.blocks.at(copy).board->sourceSha256, project.blocks.at(board.id).board->sourceSha256);
  const auto& associations = project.blocks.at(copy).board->associations;
  QCOMPARE(associations.size(), size_t(2));
  QCOMPARE(associations[0].target, BoardAssociationTarget{childCopy});
  QCOMPARE(associations[1].target, BoardAssociationTarget{sourceCopy});
  for (const auto& [railId, rail] : project.schematic.nets()) {
    if (rail.scope != parent.id) continue;
    for (const auto& edge : rail.connections)
      QVERIFY(edge.blockEndpointA != outputCopy.id && edge.blockEndpointB != outputCopy.id);
  }
  const auto analysis = reopened.analyze();
  QCOMPARE(analysis.components.at(source.id).output.value, 5.);
  QCOMPARE(analysis.components.at(sourceCopy).output.value, 3.);
  QCOMPARE(analysis.components.at(loadCopy).state, EntityState::Powered);
  QVERIFY(reopened.setComponentEnabled(loadCopy, false).accepted);
  QVERIFY(reopened.dissociateBoardComponent(copy, "U1").operation.accepted);
  QCOMPARE(reopened.project().blocks.at(board.id).board->associations.size(), size_t(2));
  QCOMPARE(reopened.project().blocks.at(copy).board->associations.size(), size_t(1));
  QCOMPARE(reopened.analyze().components.at(source.id).output.value, 5.);
  QCOMPARE(reopened.analyze().components.at(sourceCopy).output.value, 0.);

  BoardViewWindow view(reopened, [](BlockId, std::string) {}, [] {}, nullptr, restoredArchives);
  auto* table = view.findChild<QTableWidget*>("odbComponentsTable");
  auto* sdk = view.findChild<odbdesign::BoardWidget*>();
  QVERIFY(table && sdk);
  view.show();
  view.refresh(copy);
  QTRY_VERIFY(sdk->currentProduct());
  QCOMPARE(table->rowCount(), 2);
  QCOMPARE(table->item(0, 0)->text(), QStringLiteral("U1"));
  QVERIFY(table->item(0, 4)->text().isEmpty());
  view.refresh(board.id);
  QCOMPARE(table->rowCount(), 2);
  QCOMPARE(table->item(0, 4)->text(), QStringLiteral("Bloc · Module"));
}

void PresentationTests::odbDesignSynchronizesGenericPlacementsAfterReload()
{
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const auto source = directory.filePath("generic.zip");
  QZipWriter writer(source);
  writer.addFile("job/misc/info", QByteArray("UNITS=MM\nODB_VERSION_MAJOR=8\nODB_VERSION_MINOR=1\n"));
  writer.addFile("job/matrix/matrix", QByteArray(
      "STEP {\nNAME=pcb\n}\nLAYER {\nROW=1\nNAME=top\nCONTEXT=BOARD\nTYPE=SIGNAL\n}\n"
      "LAYER {\nROW=2\nNAME=bottom\nCONTEXT=BOARD\nTYPE=SIGNAL\n}\n"));
  writer.addFile("job/steps/pcb/profile",
      QByteArray("U MM\nS P 0\nOB 0 0 I\nOS 20 0\nOS 20 10\nOS 0 10\nOS 0 0\nOE\nSE\n"));
  writer.addFile("job/steps/pcb/layers/comp_+_top/components",
      QByteArray("CMP 0 5 5 0 N G* TEST ;\n\nCMP 0 15 5 0 N G* TEST ;\n"));
  writer.addFile("job/steps/pcb/layers/comp_+_bot/components",
      QByteArray("CMP 0 10 5 0 N G* TEST ;\n"));
  for (const auto& layer : {QStringLiteral("top"), QStringLiteral("bottom")})
    writer.addFile("job/steps/pcb/layers/" + layer + "/features", QByteArray("U MM\n$0 r1000\nP 5 5 0 P 0 0\n"));
  writer.close();

  const auto path = directory.filePath("generic.pbt");
  const auto id = newId<BlockTag>();
  {
    auto imported = pbt::persistence::OdbImporter::readArchive(source);
    QVERIFY2(imported.board, qPrintable(imported.error));
    Project project;
    HierarchicalBlock block{id, "Carte"};
    block.board = std::move(imported.board);
    project.blocks.emplace(id, std::move(block));
    pbt::persistence::ProjectArchives archives;
    QString error;
    QVERIFY2(archives.store(QString::fromStdString(project.blocks.at(id).board->sourceSha256),
                            imported.archiveBytes, &error), qPrintable(error));
    QVERIFY2(pbt::persistence::ProjectBundle::save(project, archives, path, &error), qPrintable(error));
  }
  QVERIFY(QFile::remove(source));
  auto archives = std::make_shared<pbt::persistence::ProjectArchives>();
  auto restored = pbt::persistence::ProjectBundle::load(path, *archives);
  QVERIFY2(restored.project, qPrintable(restored.error));

  ProjectService service;
  service.replaceProject(std::move(*restored.project), false);
  BoardViewWindow window(service, [](BlockId, std::string) {}, [] {}, nullptr, archives);
  window.refresh(id);
  window.show();
  auto* table = window.findChild<QTableWidget*>("odbComponentsTable");
  auto* board = window.findChild<odbdesign::BoardWidget*>();
  auto* layers = window.findChild<QComboBox*>("odbLayerSelector");
  QVERIFY(table && board && layers);
  auto* canvas = board->findChild<QGraphicsView*>();
  QVERIFY(canvas && board->isVisible());
  QCoreApplication::processEvents();

  odbdesign::PlacementId selected;
  connect(board, &odbdesign::BoardWidget::placementSelectionChanged, &window,
          [&](const auto& identity) { selected = identity; });
  const auto verifySelection = [&](int row, const QString& layer, quint64 line, double x) {
    table->selectRow(row);
    QCOMPARE(selected.reference, QStringLiteral("G*"));
    QCOMPARE(selected.layer, layer);
    QCOMPARE(selected.sourceLine, line);

    table->clearSelection();
    QVERIFY(selected.reference.isEmpty());
    const auto position = canvas->mapFromScene(QPointF(x, -5));
    QVERIFY(canvas->viewport()->rect().contains(position));
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, position);
    QCOMPARE(selected.sourceLine, line);
    QCOMPARE(table->selectionModel()->selectedRows().size(), 1);
    QCOMPARE(table->selectionModel()->selectedRows().front().row(), row);
  };
  QCOMPARE(table->rowCount(), 3);
  QCOMPARE(table->item(0, 0)->text(), QStringLiteral("G_UNASSIGNED_1"));
  QCOMPARE(table->item(1, 0)->text(), QStringLiteral("G_UNASSIGNED_2"));
  verifySelection(0, "comp_+_top", 1, 5);
  verifySelection(1, "comp_+_top", 3, 15);

  auto* filter = window.findChild<QLineEdit*>("odbComponentsFilter");
  QVERIFY(filter);
  filter->setText("G_UNASSIGNED_2");
  QVERIFY(table->isRowHidden(0));
  table->horizontalHeader()->setSortIndicator(0, Qt::DescendingOrder);
  QCOMPARE(table->item(1, 0)->text(), QStringLiteral("G_UNASSIGNED_2"));
  QVERIFY(table->isRowHidden(0));
  QVERIFY(!table->isRowHidden(1));
  QTest::keyClick(filter, Qt::Key_Return);
  QCOMPARE(selected.sourceLine, quint64(3));
  filter->clear();
  verifySelection(2, "comp_+_top", 1, 5);
  QCOMPARE(layers->currentIndex(), 0);
  QCOMPARE(table->rowCount(), 3);
  QCOMPARE(table->item(0, 0)->text(), QStringLiteral("G_UNASSIGNED_3"));
  verifySelection(0, "comp_+_bot", 1, 10);
  QCOMPARE(layers->currentIndex(), 1);
  layers->setCurrentIndex(0);
  QCOMPARE(table->horizontalHeader()->sortIndicatorSection(), 0);
  QCOMPARE(table->horizontalHeader()->sortIndicatorOrder(), Qt::DescendingOrder);
  QCOMPARE(table->item(1, 0)->text(), QStringLiteral("G_UNASSIGNED_2"));
}

void PresentationTests::odbDesignSynchronizesBoardAndTable()
{
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const auto path = directory.filePath("board.zip");
  QZipWriter archive(path);
  archive.addFile("job/misc/info", QByteArray("UNITS=MM\nODB_VERSION_MAJOR=8\nODB_VERSION_MINOR=1\n"));
  archive.addFile("job/matrix/matrix", QByteArray(
      "STEP {\nNAME=pcb\n}\nLAYER {\nROW=1\nNAME=top\nCONTEXT=BOARD\nTYPE=SIGNAL\n}\n"
      "LAYER {\nROW=2\nNAME=inner\nCONTEXT=BOARD\nTYPE=SIGNAL\n}\n"
      "LAYER {\nROW=3\nNAME=bottom\nCONTEXT=BOARD\nTYPE=SIGNAL\n}\n"));
  archive.addFile("job/steps/pcb/profile",
      QByteArray("U MM\nS P 0\nOB 0 0 I\nOS 20 0\nOS 20 10\nOS 0 10\nOS 0 0\nOE\nSE\n"));
  archive.addFile("job/steps/pcb/eda/data", QByteArray("LYR top bottom\nPKG SOIC8 0 -2 -1 2 1\n"));
  archive.addFile("job/steps/pcb/layers/comp_+_top/components", QByteArray("CMP 0 5 5 0 N U1 IC ;\n"));
  archive.addFile("job/steps/pcb/layers/comp_+_bot/components", QByteArray("CMP 0 10 5 0 N U2 AMP ;\n"));
  for (const auto& layer : {QStringLiteral("top"), QStringLiteral("bottom")})
    archive.addFile("job/steps/pcb/layers/" + layer + "/features", QByteArray("U MM\n$0 r1000\nP 5 5 0 P 0 0\n"));
  archive.addFile("job/steps/pcb/layers/inner/features", QByteArray("U MM\n$0 unsupported_symbol\nP 5 5 0 P 0 0\n"));
  archive.close();

  auto imported = pbt::persistence::OdbImporter::readArchive(path);
  QVERIFY2(imported.board, qPrintable(imported.error));
  const auto hash = QString::fromStdString(imported.board->sourceSha256);
  ProjectService service;
  auto load = makeLoad("Charge", {1});
  QVERIFY(service.addComponent(load, {0, 0}).accepted);
  HierarchicalBlock block{newId<BlockTag>(), "Carte"};
  block.components = {load.id};
  block.board = std::move(imported.board);
  block.board->associations.push_back({load.id, "U1"});
  QVERIFY(service.createBlock(block).accepted);
  const auto projectPath = directory.filePath("original.pbt");
  const auto movedProject = directory.filePath("moved.pbt");
  {
    pbt::persistence::ProjectArchives importedArchives;
    QString error;
    QVERIFY2(importedArchives.store(hash, imported.archiveBytes, &error), qPrintable(error));
    QVERIFY2(pbt::persistence::ProjectBundle::save(service.project(), importedArchives, projectPath, &error),
             qPrintable(error));
  }
  QVERIFY(QFile::remove(path));
  QVERIFY(QFile::rename(projectPath, movedProject));
  auto archives = std::make_shared<pbt::persistence::ProjectArchives>();
  auto loaded = pbt::persistence::ProjectBundle::load(movedProject, *archives);
  QVERIFY2(loaded.project, qPrintable(loaded.error));
  service.replaceProject(std::move(*loaded.project), false);
  QFile restoredArchive(archives->path(hash));
  QVERIFY(restoredArchive.open(QIODevice::ReadOnly));
  QCOMPARE(restoredArchive.readAll(), imported.archiveBytes);
  restoredArchive.close();

  BoardViewWindow window(service, [](BlockId, std::string) {}, [] {}, nullptr, archives);
  window.refresh(block.id);
  window.show();
  auto* table = window.findChild<QTableWidget*>("odbComponentsTable");
  auto* selector = window.findChild<QComboBox*>("odbLayerSelector");
  auto* board = window.findChild<odbdesign::BoardWidget*>();
  QVERIFY(table);
  QVERIFY(selector);
  QVERIFY(board);
  QVERIFY(board->isVisible());
  QCOMPARE(board->boardColors().background, QColor(Qt::white));
  QCOMPARE(board->boardColors().copper, QColor("#d99b00"));
  QCOMPARE(board->boardColors().componentSelection, QColor("#00c878"));
  QCOMPARE(board->commonCopperOpacity(), 1.0);
  QCOMPARE(board->componentOutlineMode(), odbdesign::BoardWidget::ComponentOutlineMode::Detailed);
  QVERIFY(board->interactions().testFlag(odbdesign::BoardWidget::SelectComponent));
  QVERIFY(!board->interactions().testFlag(odbdesign::BoardWidget::SelectCopper));
  QVERIFY(!board->interactions().testFlag(odbdesign::BoardWidget::MenuSelectCopper));
  QVERIFY(board->isCopperOpacityLinked());
  QVERIFY(!board->currentCopperLayer().isEmpty());
  QCoreApplication::processEvents();

  auto* canvas = board->findChild<QGraphicsView*>();
  QVERIFY(canvas);
  odbdesign::PlacementId selection;
  connect(board, &odbdesign::BoardWidget::placementSelectionChanged, &window,
          [&](const auto& identity) { selection = identity; });
  auto* filter = window.findChild<QLineEdit*>("odbComponentsFilter");
  QVERIFY(filter);
  filter->setText("  u1 ");
  QVERIFY(!table->isRowHidden(0));
  QTest::keyClick(filter, Qt::Key_Return);
  QCOMPARE(selection.reference, QStringLiteral("U1"));
  filter->setText("charge");
  QVERIFY(!table->isRowHidden(0));
  filter->setText("absent");
  QVERIFY(table->isRowHidden(0));
  QVERIFY(table->selectedItems().isEmpty());
  QCOMPARE(selection.reference, QStringLiteral("U1"));
  selector->setCurrentIndex(selector->count() - 1);
  QVERIFY(table->isRowHidden(0));
  filter->setText("u2");
  QVERIFY(table->isRowHidden(0));
  QVERIFY(!table->isRowHidden(1));
  filter->clear();

  for (int face = 0; face < 2; ++face) {
    selector->setCurrentIndex(face == 0 ? selector->count() - 1 : 0);
    QCOMPARE(table->rowCount(), 2);
    const auto reference = face == 0 ? QStringLiteral("U1") : QStringLiteral("U2");
    table->scrollToItem(table->item(face, 0));
    QTest::mouseClick(table->viewport(), Qt::LeftButton, Qt::NoModifier,
                      table->visualItemRect(table->item(face, 0)).center());
    QCOMPARE(selector->currentIndex(), face == 0 ? 0 : selector->count() - 1);
    QCOMPARE(board->isBottomView(), face == 1);
    QCOMPARE(selection.reference, reference);
    QVERIFY(selection.sourceLine > 0);
    table->clearSelection();
    QVERIFY(selection.reference.isEmpty());
    const auto position = canvas->mapFromScene(QPointF(face == 0 ? 5 : 10, -5));
    QVERIFY(canvas->viewport()->rect().contains(position));
    QTest::mouseClick(canvas->viewport(), Qt::LeftButton, Qt::NoModifier, position);
    QCOMPARE(selection.reference, reference);
    QCOMPARE(table->selectedItems().front()->text(), reference);
    board->clearPlacementSelection();
    QVERIFY(table->selectedItems().isEmpty());
  }

  const auto findAction = [&](const QString& name) {
    for (auto* action : window.findChildren<QAction*>())
      if (action->text() == name) return action;
    return static_cast<QAction*>(nullptr);
  };
  auto* thermal = findAction("Vue dissipative");
  auto* physical = findAction("Vue physique");
  auto* legend = window.findChild<QWidget*>("odbThermalLegend");
  QVERIFY(thermal);
  QVERIFY(physical);
  QVERIFY(legend);
  QCOMPARE(selector->count(), 3);
  selector->setCurrentIndex(1);
  QCOMPARE(table->rowCount(), 2);
  QVERIFY(!thermal->isEnabled());
  QCOMPARE(board->currentCopperLayer(), QStringLiteral("inner"));
  selector->setCurrentIndex(0);
  const auto substrate = board->boardColors().substrate;
  QSignalSpy overlays(board, &odbdesign::BoardWidget::placementColorsChanged);
  thermal->trigger();
  QVERIFY(board->isVisible());
  QVERIFY(legend->isVisible());
  QVERIFY(board->currentCopperLayer().isEmpty());
  QVERIFY(table->item(0, 0)->toolTip().contains("Densité"));
  QVERIFY(board->boardColors().substrate != substrate);
  QCOMPARE(overlays.count(), 1);
  const auto hover = [&](QPointF scenePoint) {
    const auto position = canvas->mapFromScene(scenePoint);
    QHelpEvent event(QEvent::ToolTip, position, canvas->viewport()->mapToGlobal(position));
    QApplication::sendEvent(canvas->viewport(), &event);
  };
  hover({5, -5});
  QVERIFY(QToolTip::isVisible());
  QVERIFY(QToolTip::text().contains("U1"));
  QVERIFY(QToolTip::text().contains("Charge"));
  QVERIFY(QToolTip::text().contains("Densité"));
  QVERIFY(selection.reference.isEmpty());
  QVERIFY(table->selectedItems().isEmpty());

  selector->setCurrentIndex(selector->count() - 1);
  hover({10, -5});
  QVERIFY(QToolTip::isVisible());
  QVERIFY(QToolTip::text().contains("U2"));
  QVERIFY(QToolTip::text().contains("Non associé"));
  QVERIFY(table->selectedItems().isEmpty());

  selector->setCurrentIndex(0);
  table->selectRow(0);
  QCOMPARE(selection.reference, QStringLiteral("U1"));
  physical->trigger();
  hover({5, -5});
  QTRY_VERIFY(!QToolTip::isVisible());
  QVERIFY(!legend->isVisible());
  QVERIFY(table->item(0, 0)->toolTip().isEmpty());
  QVERIFY(!board->currentCopperLayer().isEmpty());
  QCOMPARE(board->boardColors().substrate, substrate);
  QCOMPARE(overlays.count(), 4);

  auto* drills = window.findChild<QAction*>("odbDrillsAction");
  auto* diameter = window.findChild<QDoubleSpinBox*>("odbDrillDiameter");
  auto* references = window.findChild<QAction*>("odbReferencesAction");
  auto* exportBoard = window.findChild<QAction*>("odbExportBoardAction");
  QVERIFY(drills);
  QVERIFY(diameter);
  QVERIFY(references);
  QVERIFY(exportBoard);
  QVERIFY(exportBoard->isEnabled());
  QVERIFY(drills->isChecked());
  QCOMPARE(diameter->value(), 0.0);
  QSignalSpy drillVisibility(board, &odbdesign::BoardWidget::drillsVisibilityChanged);
  QSignalSpy drillThreshold(board, &odbdesign::BoardWidget::minimumDrillDiameterChanged);
  diameter->setValue(0.35);
  QVERIFY(!drillThreshold.isEmpty());
  QCOMPARE(drillThreshold.last().front().toDouble(), 0.35);
  drills->setChecked(false);
  QVERIFY(!drillVisibility.isEmpty());
  QVERIFY(!drillVisibility.last().front().toBool());
  QVERIFY(!diameter->isEnabled());
  references->setChecked(false);
  window.close();
  window.refresh(block.id);
  window.show();
  QVERIFY(drills->isChecked());
  QVERIFY(references->isChecked());
  QCOMPARE(diameter->value(), 0.0);

  auto* layers = window.findChild<QAction*>("odbLayersAction");
  QVERIFY(layers);
  QImage beforeEdit;
  QImage afterEdit;
  bool stackupExported = false;
  QString profileArea;
  QString topRate;
  QString innerRate;
  QString innerDiagnostic;
  QTimer waitForCopper;
  waitForCopper.setInterval(10);
  connect(&waitForCopper, &QTimer::timeout, &window, [&] {
    auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
    if (!dialog) return;
    auto* preview = dialog->findChild<odbdesign::StackupWidget*>("odbStackupPreview");
    auto* layerTable = dialog->findChild<QTableWidget*>("odbLayersTable");
    if (!layerTable || !layerTable->item(0, 9) || !layerTable->item(2, 9)
        || layerTable->item(0, 9)->text() == "Calcul…" || layerTable->item(2, 9)->text() == "Calcul…")
      return;
    waitForCopper.stop();
    profileArea = layerTable->item(0, 7)->text();
    topRate = layerTable->item(0, 9)->text();
    innerRate = layerTable->item(2, 9)->text();
    innerDiagnostic = layerTable->item(2, 9)->toolTip();
    if (preview && preview->isVisible() && layerTable && layerTable->rowCount() > 0) {
      beforeEdit = preview->grab().toImage();
      layerTable->item(0, 4)->setText("Cuivre de test");
      layerTable->item(0, 5)->setText("35");
      afterEdit = preview->grab().toImage();
      if (dialog->findChild<QPushButton*>("odbExportStackupButton"))
        stackupExported = preview->exportView(directory.filePath("stackup.svg"));
    }
    dialog->reject();
  });
  QTimer timeout;
  timeout.setSingleShot(true);
  connect(&timeout, &QTimer::timeout, &window, [&] {
    if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) dialog->reject();
  });
  timeout.start(5000);
  waitForCopper.start();
  layers->trigger();
  timeout.stop();
  waitForCopper.stop();
  QCOMPARE(profileArea, QStringLiteral("200.00"));
  QVERIFY(topRate.endsWith(" %"));
  QCOMPARE(innerRate, QStringLiteral("Incomplet"));
  QVERIFY(!innerDiagnostic.isEmpty());
  QVERIFY(!beforeEdit.isNull());
  QVERIFY(!afterEdit.isNull());
  QVERIFY(beforeEdit != afterEdit);
  QVERIFY(stackupExported);
  QVERIFY(QFileInfo(directory.filePath("stackup.svg")).size() > 0);

  QSettings{}.setValue("odbBoardView/palette/copper", QColor("#345678"));
  BoardViewWindow reopened(service, [](BlockId, std::string) {}, [] {}, nullptr, archives);
  reopened.refresh(block.id);
  auto* reopenedBoard = reopened.findChild<odbdesign::BoardWidget*>();
  QVERIFY(reopenedBoard);
  QCOMPARE(reopenedBoard->boardColors().copper, QColor("#345678"));
  auto* colors = reopened.findChild<QAction*>("odbBoardColorsAction");
  QVERIFY(colors);
  QTimer::singleShot(0, &reopened, [&] {
    auto* dialog = reopened.findChild<QDialog*>("odbBoardColorsDialog");
    if (!dialog) return;
    const auto* buttons = dialog->findChild<QDialogButtonBox*>();
    if (buttons) {
      for (auto* button : buttons->buttons())
        if (buttons->buttonRole(button) == QDialogButtonBox::ResetRole) button->click();
      dialog->accept();
    } else {
      dialog->reject();
    }
  });
  colors->trigger();
  QCOMPARE(reopenedBoard->boardColors().copper, QColor("#d99b00"));
  QCOMPARE(QSettings{}.value("odbBoardView/palette/copper").value<QColor>(), QColor("#d99b00"));

  BoardViewWindow unavailable(service, [](BlockId, std::string) {}, [] {});
  unavailable.refresh(block.id);
  unavailable.show();
  auto* message = unavailable.findChild<QLabel*>("odbBoardMessage");
  QVERIFY(message && message->isVisible());
  QVERIFY(message->text().contains("indisponible"));

}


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
  using namespace pbt::persistence;
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const auto path = directory.filePath("profiles.pbt");
  ProjectService service;
  const auto source = makeSource("Source", {12});
  const auto load = makeLoad("Charge", {5});
  QVERIFY(service.addComponent(source, {0, 0}).accepted);
  QVERIFY(service.addComponent(load, {300, 0}).accepted);
  QVERIFY(service.dropConnection(*source.output, *load.input, {}).accepted);
  const auto block = service.createBlockFromSelection("Acquisition", {}, {load.id}, {}, {});
  QVERIFY(block.operation.accepted);
  QVERIFY(service.createContainer({newId<ContainerTag>(), "Groupe", {}, {}, {*block.blockId}}).accepted);
  const auto profile = newId<ProfileTag>();
  QVERIFY(service.createProfile(profile, "Qualification").accepted);
  QString error;
  QVERIFY2(ProjectBundle::save(service.project(), {}, path, &error), qPrintable(error));
  QSettings{}.setValue("recentProjects", QStringList{path});

  MainWindow window;
  window.show();
  auto *recent = window.findChild<QMenu *>("recentFilesMenu");
  auto *table = window.findChild<QTableWidget *>("analysisProfilesTable");
  auto *status = window.findChild<QLabel *>("calculationStatus");
  QVERIFY(recent && !recent->actions().isEmpty() && table && status);
  recent->actions().front()->trigger();
  QTRY_COMPARE(table->rowCount(), 2);
  QCOMPARE(table->item(0, 0)->text(), QStringLiteral("Sans profil"));
  QCOMPARE(table->currentRow(), 0);

  auto *details = qobject_cast<QPushButton *>(table->cellWidget(1, 1));
  QVERIFY(details);
  bool validTree = false;
  QTimer::singleShot(0, &window, [&] {
    auto *dialog = window.findChild<QDialog *>("analysisProfileEditor");
    if (!dialog)
      return;
    auto *tree = dialog->findChild<QTreeWidget *>("analysisProfileLimits");
    auto *buttons = dialog->findChild<QDialogButtonBox *>();
    if (tree && buttons) {
      const auto blocks = tree->findItems("Acquisition", Qt::MatchExactly | Qt::MatchRecursive);
      if (blocks.size() == 2 && blocks.front()->childCount() == 1) {
        blocks.front()->setText(3, "0");
        validTree = blocks.front()->child(0)->text(0) == "Charge" &&
                    blocks.back()->text(3) == "0";
        if (validTree) {
          buttons->button(QDialogButtonBox::Save)->click();
          return;
        }
      }
    }
    dialog->reject();
  });
  details->click();
  QVERIFY(validTree);
  QTRY_VERIFY(status->text().startsWith("Valide"));
  table->selectRow(1);
  QTRY_VERIFY(status->text().startsWith("Warning"));
  table->selectRow(0);
  QTRY_VERIFY(status->text().startsWith("Valide"));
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

void PresentationTests::newComponentWaitsForPlacement() {
  MainWindow window;
  window.show();
  auto *toolbar = window.findChild<QToolBar *>("schematicToolbar");
  auto *view = window.findChild<QGraphicsView *>("schematicView");
  QVERIFY(toolbar && view);
  const auto actions = toolbar->actions();
  const auto addLoad = std::ranges::find_if(actions, [](auto *action) {
    return action->text() == "Ajouter une charge";
  });
  QVERIFY(addLoad != actions.end());

  QTimer answers;
  connect(&answers, &QTimer::timeout, &window, [] {
    if (auto *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget())) {
      if (dialog->inputMode() == QInputDialog::TextInput)
        dialog->setTextValue("Charge à placer");
      dialog->accept();
    }
  });
  answers.start(10);
  (*addLoad)->trigger();
  answers.stop();
  const auto click = view->viewport()->rect().center() + QPoint(-30, 40);
  QTest::mouseMove(view->viewport(), click);
  QVERIFY(view->scene()->items().isEmpty());
  const auto expectedCenter = view->mapToScene(click);
  QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, click);
  QTRY_COMPARE(view->scene()->selectedItems().size(), 1);
  QCOMPARE(view->scene()->selectedItems().front()->data(1).toString(), QStringLiteral("component"));
  QCOMPARE(view->scene()->selectedItems().front()->sceneBoundingRect().center(), expectedCenter);
}

void PresentationTests::schematicToolbarCreatesEmptyBlocks() {
  MainWindow window;
  window.resize(1600, 900);
  window.show();
  auto *properties = window.findChild<QDockWidget *>("propertiesDock");
  auto *profiles = window.findChild<QDockWidget *>("profilesDock");
  QVERIFY(properties && profiles);
  properties->hide();
  profiles->hide();
  auto *toolbar = window.findChild<QToolBar *>("schematicToolbar");
  auto *view = window.findChild<QGraphicsView *>("schematicView");
  auto *tabs = window.findChild<QTabBar *>("schematicTabs");
  auto *duplicate = window.findChild<QAction *>("duplicateSchematicSelectionAction");
  auto *fromSelection = window.findChild<QAction *>("createBlockFromSelectionAction");
  auto *empty = window.findChild<QAction *>("createEmptyBlockAction");
  auto *blocksDock = window.findChild<QDockWidget *>("blocksDock");
  QVERIFY(toolbar && view && tabs && duplicate && fromSelection && empty && blocksDock);
  auto *emptyInDock = blocksDock->findChild<QToolButton *>("createEmptyBlockDockButton");
  QVERIFY(emptyInDock);
  QCOMPARE(emptyInDock->defaultAction(), empty);
  for (auto *action : {duplicate, fromSelection, empty}) {
    QVERIFY(toolbar->actions().contains(action));
    QVERIFY(!action->icon().isNull());
  }
  QVERIFY(!duplicate->isEnabled());
  QVERIFY(!fromSelection->isEnabled());

  const auto create = [&](const QString &name, bool fromDock = false) {
    QTimer::singleShot(0, &window, [&, name] {
      if (auto *dialog = qobject_cast<QInputDialog *>(QApplication::activeModalWidget())) {
        dialog->setTextValue(name);
        dialog->accept();
      }
    });
    if (fromDock)
      emptyInDock->click();
    else
      empty->trigger();
  };
  const auto selectedBlock = [&]() -> QGraphicsItem * {
    const auto selected = view->scene()->selectedItems();
    return selected.size() == 1 && selected.front()->data(1) == "block" ? selected.front() : nullptr;
  };

  const QPoint drop = view->viewport()->rect().center();
  create("À annuler");
  QTest::mouseMove(view->viewport(), drop);
  QVERIFY(view->scene()->items().isEmpty());
  QTest::keyClick(view, Qt::Key_Escape);
  QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, drop);
  QVERIFY(view->scene()->items().isEmpty());

  create("Instrument");
  const auto instrumentDrop = view->viewport()->rect().center();
  const auto expectedCenter = view->mapToScene(instrumentDrop);
  QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, instrumentDrop);
  QTRY_VERIFY(selectedBlock());
  QCOMPARE(selectedBlock()->sceneBoundingRect().center(), expectedCenter);
  QVERIFY(duplicate->isEnabled());
  QVERIFY(fromSelection->isEnabled());
  const auto parentId = selectedBlock()->data(0).toString();
  const auto blockCenter = selectedBlock()->sceneBoundingRect().center();
  QTRY_VERIFY(view->viewport()->rect().contains(view->mapFromScene(blockCenter)));
  const auto point = view->mapFromScene(blockCenter);
  QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, point);
  QTest::mouseDClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, point);
  QTRY_COMPARE(tabs->tabData(tabs->currentIndex()).toString(), parentId);

  create("Sous-bloc", true);
  QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, view->viewport()->rect().center());
  QTRY_VERIFY(selectedBlock() && selectedBlock()->data(0).toString() != parentId);
  QCOMPARE(tabs->tabData(tabs->currentIndex()).toString(), parentId);
  tabs->setCurrentIndex(0);
  QTRY_VERIFY(std::ranges::any_of(view->scene()->items(), [&](const auto *item) {
    return item->data(1) == "block" && item->data(0).toString() == parentId;
  }));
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

void PresentationTests::savesProjectUnderAnotherFileName() {
  using namespace pbt::persistence;
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const auto original = directory.filePath("original.pbt");
  const auto target = directory.filePath("copie.pbt");
  ProjectService service;
  service.bootstrapProject().name = "Instrument";
  QVERIFY(service.addComponent(makeLoad("Charge", {5}), {}).accepted);
  QString error;
  QVERIFY2(ProjectBundle::save(service.project(), {}, original, &error), qPrintable(error));
  QFile originalFile(original);
  QVERIFY(originalFile.open(QIODevice::ReadOnly));
  const auto originalBytes = originalFile.readAll();
  originalFile.close();
  QSettings{}.setValue("recentProjects", QStringList{original});

  MainWindow window;
  window.show();
  auto *recent = window.findChild<QMenu *>("recentFilesMenu");
  auto *saveAs = window.findChild<QAction *>("saveProjectAsAction");
  auto *save = window.findChild<QAction *>("saveProjectAction");
  QVERIFY(recent && !recent->actions().isEmpty() && saveAs && save);
  QCOMPARE(saveAs->shortcut(), QKeySequence(QKeySequence::SaveAs));
  recent->actions().front()->trigger();

  QTimer::singleShot(0, &window, [&] {
    if (auto *dialog = window.findChild<QFileDialog *>("saveProjectAsDialog")) {
      dialog->selectFile(target);
      static_cast<QDialog *>(dialog)->accept();
    }
  });
  saveAs->trigger();
  QVERIFY(QFileInfo::exists(target));
  ProjectArchives archives;
  const auto loaded = ProjectBundle::load(target, archives);
  QVERIFY2(loaded.project, qPrintable(loaded.error));
  QCOMPARE(loaded.project->name, std::string("Instrument"));
  QCOMPARE(loaded.project->schematic.components().size(), std::size_t(1));

  QVERIFY(QFile::rename(target, directory.filePath("archive.pbt")));
  save->trigger();
  QVERIFY(QFileInfo::exists(target));
  QVERIFY(originalFile.open(QIODevice::ReadOnly));
  QCOMPARE(originalFile.readAll(), originalBytes);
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

  const auto find = [&](const QString &name) {
    return tree->findItems(name, Qt::MatchExactly | Qt::MatchRecursive);
  };
  QVERIFY(find("Rails").isEmpty());
  QVERIFY(find("Connexions").isEmpty());
  const auto inputs = find("Entrées");
  const auto outputs = find("Sorties");
  QCOMPARE(inputs.size(), 1);
  QCOMPARE(outputs.size(), 1);
  QCOMPARE(inputs.front()->parent()->text(0), QString("Charge"));
  QCOMPARE(outputs.front()->parent()->text(0), QString("Source"));
  QCOMPARE(inputs.front()->childCount(), 1);
  inputs.front()->child(0)->setCheckState(0, Qt::Checked);
  auto *current = window.findChild<QCheckBox *>("analysisPortCurrent");
  QVERIFY(current);
  current->setChecked(true);
  const auto &layout = service.project().presentation.scenarioCharts.at(scenario);
  QVERIFY(layout.entities.at({PowerSeriesEntity::Port, loadInput.value()}).visible);
  QVERIFY(layout.showPortPower && layout.showPortCurrent);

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
  const auto hasUnit = [&](const QString &unit) {
    return std::ranges::any_of(chart->scene()->items(), [&](auto *item) {
      return item->toolTip().contains(unit);
    });
  };
  QTRY_VERIFY(hasUnit("Valeur : 0.25 A"));
  QVERIFY(hasUnit("Valeur : 3 W"));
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

void PresentationTests::browsesSavedModeWithoutChangingCurrentState() {
  using namespace pbt::persistence;
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const auto path = directory.filePath("modes.pbt");
  ProjectService service;
  const auto source = makeSource("Source", {12});
  const auto load = makeLoad("Charge de mission", {5});
  const auto reserve = makeSource("Source de réserve", {12});
  const auto spare = makeLoad("Charge libre", {1});
  const auto ncLoad = makeLoad("Charge NC", {1});
  QVERIFY(service.addComponent(source, {0, 0}).accepted);
  QVERIFY(service.addComponent(load, {300, 0}).accepted);
  QVERIFY(service.dropConnection(*source.output, *load.input, {}).accepted);
  QVERIFY(service.addComponent(spare, {600, 0}).accepted);
  QVERIFY(service.addComponent(reserve, {0, 220}).accepted);
  QVERIFY(service.dropConnection(*reserve.output, std::nullopt, {200, 220}).accepted);
  QCOMPARE(service.analyze().status, AnalysisStatus::Incomplete);
  const auto block = service.createBlockFromSelection("Acquisition", {}, {load.id, spare.id}, {}, {});
  QVERIFY(block.operation.accepted);
  QVERIFY(service.addComponent(ncLoad, {600, 220}, *block.blockId).accepted);
  QVERIFY(service.dropConnection(*ncLoad.input, std::nullopt, {450, 220}).accepted);
  const auto ncRail = std::ranges::find_if(service.project().schematic.nets(), [&](const auto &entry) {
    return std::ranges::any_of(entry.second.connections, [&](const auto &edge) {
      return edge.endpointA == ncLoad.input || edge.endpointB == ncLoad.input;
    });
  });
  QVERIFY(ncRail != service.project().schematic.nets().end());
  QVERIFY(service.addBlockPort(*block.blockId, ncRail->first, PortDirection::Input, "Réserve").accepted);
  const auto ncPort = service.project().blocks.at(*block.blockId).ports.back().id;
  QVERIFY(service.setBlockPortNoConnect(*block.blockId, ncPort, false, true).accepted);
  const auto mode = newId<ModeTag>();
  QVERIFY(service.createMode(mode, "Veille").accepted);
  QVERIFY(service.setComponentEnabled(load.id, false, mode).accepted);
  QString error;
  QVERIFY2(ProjectBundle::save(service.project(), {}, path, &error), qPrintable(error));
  QSettings{}.setValue("recentProjects", QStringList{path});

  MainWindow window;
  window.show();
  auto *recent = window.findChild<QMenu *>("recentFilesMenu");
  auto *table = window.findChild<QTableWidget *>("savedModesTable");
  auto *current = window.findChild<QLabel *>("currentStatePower");
  QVERIFY(recent && !recent->actions().isEmpty() && table && current);
  recent->actions().front()->trigger();
  QTRY_COMPARE(table->rowCount(), 1);
  QCOMPARE(table->item(0, 0)->text(), QStringLiteral("Veille"));
  QCOMPARE(table->item(0, 1)->text(), QStringLiteral("0 W"));
  QCOMPARE(current->text(), QStringLiteral("État courant · 5 W"));
  table->selectRow(0);

  auto *details = qobject_cast<QPushButton *>(table->cellWidget(0, 2));
  QVERIFY(details);
  bool found = false;
  QTimer::singleShot(0, &window, [&] {
    auto *dialog = window.findChild<QDialog *>("modeStateDetails");
    if (!dialog)
      return;
    auto *tree = dialog->findChild<QTreeWidget *>("modeDetailsTree");
    auto *search = dialog->findChild<QLineEdit *>("modeDetailsSearch");
    if (tree && search) {
      search->setText("charge de mission");
      const auto rows = tree->findItems("Charge de mission", Qt::MatchExactly | Qt::MatchRecursive);
      if (rows.size() == 1) {
        const auto *row = rows.front();
        const auto unpowered = tree->findItems("Charge libre", Qt::MatchExactly | Qt::MatchRecursive);
        const auto nc = tree->findItems("Charge NC", Qt::MatchExactly | Qt::MatchRecursive);
        found = row->text(1) == "OFF" && row->text(2) == QStringLiteral("—") &&
                row->parent() && row->parent()->text(0) == "Acquisition" &&
                row->parent()->text(1) == "Mixte" && row->parent()->text(2) == "Non alimenté · Non alimenté (NC)" &&
                row->parent()->isExpanded() && unpowered.size() == 1 &&
                                unpowered.front()->text(1) == "ON" && unpowered.front()->text(2) == "Non alimenté" &&
                nc.size() == 1 && nc.front()->text(1) == "ON" &&
                nc.front()->text(2) == "Non alimenté (NC)";
      }
    }
    dialog->reject();
  });
  details->click();
  QVERIFY(found);
  QCOMPARE(current->text(), QStringLiteral("État courant · 5 W"));
  const auto point = table->visualItemRect(table->item(0, 0)).center();
  QVERIFY(table->viewport()->rect().contains(point));
  QTest::mouseClick(table->viewport(), Qt::LeftButton, Qt::NoModifier, point);
  QTest::mouseDClick(table->viewport(), Qt::LeftButton, Qt::NoModifier, point);
  QTRY_COMPARE(current->text(), QStringLiteral("État courant · 0 W"));
  QCOMPARE(table->item(0, 1)->text(), QStringLiteral("0 W"));
}

void PresentationTests::rendersContainerBlocksAndMarksPortNc() {
  using namespace pbt::persistence;
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const auto path = directory.filePath("grouped.pbt");
  ProjectService service;
  const auto a = HierarchicalBlock{newId<BlockTag>(), "Alimentation"};
  const auto b = HierarchicalBlock{newId<BlockTag>(), "Charge"};
  QVERIFY(service.createBlock(a).accepted);
  QVERIFY(service.createBlock(b).accepted);
  const auto source = makeSource("Source", {12});
  QVERIFY(service.addComponent(source, {0, 0}, a.id).accepted);
  QVERIFY(service.dropConnection(*source.output, std::nullopt, {300, 0}).accepted);
  const auto rail = service.project().schematic.nets().begin()->first;
  QVERIFY(service.addBlockPort(a.id, rail, PortDirection::Output, "Sortie").accepted);
  QVERIFY(service.createContainer({newId<ContainerTag>(), "Groupe", {}, {}, {a.id, b.id}}).accepted);
  QString error;
  QVERIFY2(ProjectBundle::save(service.project(), {}, path, &error), qPrintable(error));
  QSettings{}.setValue("recentProjects", QStringList{path});

  MainWindow window;
  window.show();
  auto *recent = window.findChild<QMenu *>("recentFilesMenu");
  auto *view = window.findChild<QGraphicsView *>("schematicView");
  QVERIFY(recent && !recent->actions().isEmpty() && view);
  recent->actions().front()->trigger();
  const auto itemOfKind = [view](const QString &kind) -> QGraphicsItem * {
    for (auto *item : view->scene()->items())
      if (item->data(1).toString() == kind)
        return item;
    return nullptr;
  };
  QTRY_VERIFY(itemOfKind("container") && itemOfKind("block-port"));
  const auto frame = itemOfKind("container")->sceneBoundingRect();
  for (auto *item : view->scene()->items())
    if (item->data(1).toString() == "block")
      QVERIFY(frame.contains(item->sceneBoundingRect()));

  view->centerOn(itemOfKind("block-port"));
  const auto portPoint = view->mapFromScene(itemOfKind("block-port")->scenePos());
  bool actionTriggered = false;
  QTimer::singleShot(0, &window, [&] {
    auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
    if (!menu)
      return;
    for (auto *action : menu->actions()) {
      if (action->text() == "Marquer comme non connecté (NC)" && action->isEnabled()) {
        action->trigger();
        actionTriggered = true;
        break;
      }
    }
    menu->close();
  });
  view->customContextMenuRequested(portPoint);
  QVERIFY(actionTriggered);
  QTRY_VERIFY(itemOfKind("block-port") && itemOfKind("block-port")->toolTip().contains("NC"));
}

void PresentationTests::schematicSelectionAndRailLabelVisibility() {
  using namespace pbt::persistence;
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const auto path = directory.filePath("visibility.pbt");
  ProjectService service;
  const auto source = makeSource("Source", {12});
  const auto load = makeLoad("Charge", {2});
  QVERIFY(service.addComponent(source, {-250, 0}).accepted);
  QVERIFY(service.addComponent(load, {250, 0}).accepted);
  QVERIFY(service.dropConnection(*source.output, *load.input, {0, 0}).accepted);
  QString error;
  QVERIFY2(ProjectBundle::save(service.project(), {}, path, &error), qPrintable(error));
  QSettings{}.setValue("recentProjects", QStringList{path});

  MainWindow window;
  window.show();
  auto *recent = window.findChild<QMenu *>("recentFilesMenu");
  auto *view = window.findChild<QGraphicsView *>("schematicView");
  auto *global = window.findChild<QAction *>("showRailLabelsAction");
  auto *individual = window.findChild<QCheckBox *>("railLabelVisibleEdit");
  QVERIFY(recent && !recent->actions().isEmpty() && view && global && individual);
  recent->actions().front()->trigger();
  const auto label = [view]() -> QGraphicsItem * {
    for (auto *item : view->scene()->items())
      if (item->data(1).toString() == "rail-label")
        return item;
    return nullptr;
  };
  QTRY_VERIFY(label() && label()->isVisible());
  label()->setSelected(true);
  QVERIFY(!individual->isHidden());
  individual->click();
  QVERIFY(!label()->isVisible());
  global->trigger();
  global->trigger();
  QVERIFY(!label()->isVisible());
  individual->click();
  QVERIFY(label()->isVisible());
  global->trigger();
  QVERIFY(!label()->isVisible());
  global->trigger();
  QVERIFY(label()->isVisible());

  QTest::keyClick(view, Qt::Key_Escape);
  QVERIFY(view->scene()->selectedItems().isEmpty());
  QVERIFY(individual->isHidden());
  QTRY_VERIFY(label() && label()->isVisible());
  label()->setSelected(true);
  const QPoint blank(2, 2);
  QVERIFY(!view->itemAt(blank));
  QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, blank);
  QVERIFY(view->scene()->selectedItems().isEmpty());
  QVERIFY(individual->isHidden());

  QTest::qWait(150);
  QTRY_VERIFY(label() && label()->isVisible());
  view->centerOn(label());
  const auto railPoint = view->mapFromScene(label()->sceneBoundingRect().center());
  bool actionTriggered = false;
  QTimer::singleShot(0, &window, [&] {
    auto *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
    if (!menu)
      return;
    for (auto *action : menu->actions()) {
      if (action->text() == "Reprendre ce rail par renvoi…") {
        action->trigger();
        actionTriggered = true;
        break;
      }
    }
    menu->close();
  });
  view->customContextMenuRequested(railPoint);
  QVERIFY(actionTriggered);
  const auto targetPort = QString::fromStdString(load.input->value());
  QGraphicsItem *target = nullptr;
  for (auto *item : view->scene()->items())
    if (item->data(0).toString() == targetPort && item->data(1).toString() == "port")
      target = item;
  QVERIFY(target);
  view->centerOn(target);
  QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier,
                    view->mapFromScene(target->scenePos()));
  const auto reference = [view]() -> QGraphicsItem * {
    for (auto *item : view->scene()->items())
      if (item->data(1).toString() == "rail-reference")
        return item;
    return nullptr;
  };
  QTRY_VERIFY(reference());
  global->trigger();
  QVERIFY(reference()->isVisible());
}

void PresentationTests::analysisRevealsComponentInNestedBlock() {
  using namespace pbt::persistence;
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const auto path = directory.filePath("navigation.pbt");
  ProjectService service;
  const auto target = makeLoad("Charge interne", {2});
  const auto source = makeSource("Source interne", {12});
  QVERIFY(service.addComponent(target, {0, 0}).accepted);
  HierarchicalBlock parent{newId<BlockTag>(), "Instrument"};
  QVERIFY(service.createBlock(parent).accepted);
  HierarchicalBlock child{newId<BlockTag>(), "Carte", parent.id};
  child.components = {target.id};
  QVERIFY(service.createBlock(child).accepted);
  QVERIFY(service.addComponent(source, {-250, 0}, child.id).accepted);
  QVERIFY(service.dropConnection(*source.output, *target.input, {-100, 0}).accepted);
  const auto rail = service.project().schematic.nets().begin()->first;
  QVERIFY(service.addBlockPort(child.id, rail, PortDirection::Output, "Sortie").accepted);
  const auto port = service.project().blocks.at(child.id).ports.front().id;
  const auto profileId = newId<ProfileTag>();
  QVERIFY(service.createProfile(profileId, "Limites").accepted);
  auto profile = service.project().profiles.at(profileId);
  profile.sourcePowerMax[source.id] = {1};
  QVERIFY(service.updateProfile(profile).accepted);
  const auto mode = newId<ModeTag>();
  const auto scenario = newId<ScenarioTag>();
  QVERIFY(service.createMode(mode, "Nominal").accepted);
  QVERIFY(service.createScenario(scenario, "Mission").accepted);
  QVERIFY(service.addScenarioSegment(scenario, mode, {1}).accepted);
  ProjectArchives archives;
  QString error;
  QVERIFY2(ProjectBundle::save(service.project(), archives, path, &error), qPrintable(error));
  QSettings{}.setValue("recentProjects", QStringList{path});

  MainWindow window;
  window.show();
  auto* recent = window.findChild<QMenu*>("recentFilesMenu");
  auto* tabs = window.findChild<QTabBar*>("schematicTabs");
  auto* view = window.findChild<QGraphicsView*>("schematicView");
  auto* analysis = window.findChild<QWidget*>("powerAnalysisWindow");
  auto* showAnalysis = window.findChild<QAction*>("showPowerAnalysisAction");
  QVERIFY(recent && !recent->actions().isEmpty() && tabs && view && analysis && showAnalysis);
  recent->actions().front()->trigger();
  QTRY_COMPARE(tabs->tabText(0), QStringLiteral("navigation"));
  showAnalysis->trigger();
  auto* tree = analysis->findChild<QTreeWidget*>("analysisEntityTree");
  auto* expand = analysis->findChild<QPushButton*>("analysisRevealButton");
  auto* reveal = analysis->findChild<QPushButton*>("analysisRevealInSchematicButton");
  QVERIFY(tree && expand && reveal);
  QCOMPARE(expand->text(), QStringLiteral("Développer jusqu’à la sélection"));
  const auto matches = tree->findItems("Charge interne", Qt::MatchExactly | Qt::MatchRecursive);
  QCOMPARE(matches.size(), 1);
  tree->setCurrentItem(matches.front());
  QVERIFY(reveal->isEnabled());
  expand->click();
  QVERIFY(matches.front()->parent()->isExpanded());
  reveal->click();
  QTRY_COMPARE(tabs->tabData(tabs->currentIndex()).toString(), QString::fromStdString(child.id.value()));
  QTRY_COMPARE(view->scene()->selectedItems().size(), 1);
  QCOMPARE(view->scene()->selectedItems().front()->data(0).toString(), QString::fromStdString(target.id.value()));

  auto* issues = analysis->findChild<QLabel*>("analysisIssues");
  auto* profiles = analysis->findChild<QComboBox*>("analysisProfileSelector");
  QVERIFY(issues && profiles);
  profiles->setCurrentIndex(profiles->findText("Limites"));
  const auto assertIssueNavigation = [&](const QString& text, const std::string& id) {
    const QRegularExpression link(QStringLiteral("<a href=\"([^\"]+)\">[^<]*%1[^<]*</a>")
                                      .arg(QRegularExpression::escape(text)));
    QTRY_VERIFY(link.match(issues->text()).hasMatch());
    tabs->setCurrentIndex(0);
    QVERIFY(QMetaObject::invokeMethod(issues, "linkActivated",
                                      Q_ARG(QString, link.match(issues->text()).captured(1))));
    QTRY_COMPARE(tabs->tabData(tabs->currentIndex()).toString(), QString::fromStdString(child.id.value()));
    QTRY_VERIFY(view->scene()->selectedItems().size() == 1 &&
                view->scene()->selectedItems().front()->data(0).toString() == QString::fromStdString(id));
  };
  assertIssueNavigation("Sortie de bloc non utilisée", port.value());
  assertIssueNavigation("Source interne — Puissance source", source.id.value());

  auto* duplicate = window.findChild<QAction*>("duplicateSchematicSelectionAction");
  QVERIFY(duplicate);
  const auto countComponents = [&] {
    return std::ranges::count_if(view->scene()->items(), [](const auto *item) {
      return item->data(1) == "component";
    });
  };
  const auto initialCount = countComponents();
  duplicate->trigger();
  QCOMPARE(countComponents(), initialCount);
  QTest::keyClick(view, Qt::Key_Escape);
  QCOMPARE(countComponents(), initialCount);
  duplicate->trigger();
  const auto dropPoint = view->viewport()->rect().center() + QPoint(45, 70);
  const auto expectedCenter = view->mapToScene(dropPoint);
  QTest::mouseClick(view->viewport(), Qt::LeftButton, Qt::NoModifier, dropPoint);
  QTRY_COMPARE(countComponents(), initialCount + 1);
  QCOMPARE(view->scene()->selectedItems().front()->sceneBoundingRect().center(), expectedCenter);
  QTRY_VERIFY(view->scene()->selectedItems().size() == 1 &&
              view->scene()->selectedItems().front()->data(1).toString() == "component" &&
              view->scene()->selectedItems().front()->data(0).toString() != QString::fromStdString(source.id.value()));
}

void PresentationTests::analysisTreeShowsPublishedAndComponentPorts() {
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
  const auto find = [&](const QString &name) {
    return tree->findItems(name, Qt::MatchExactly | Qt::MatchRecursive);
  };
  QVERIFY(find("Rails").isEmpty());
  const auto inputs = find("Entrées");
  QCOMPARE(inputs.size(), 2);
  for (auto *group : inputs) {
    QCOMPARE(group->childCount(), 1);
    const auto *port = group->child(0);
    QVERIFY(port->toolTip(0).contains("Rail : 12V"));
    QVERIFY(port->toolTip(0).contains("Carte /"));
  }
  const auto block = find("Carte");
  QCOMPARE(block.size(), 1);
  QVERIFY(std::ranges::any_of(inputs, [&](auto *group) { return group->parent() == block.front(); }));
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

void PresentationTests::backgroundAutosaveCanBeRecoveredAndSuperseded()
{
  using namespace pbt::persistence;
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const auto path = directory.filePath("mission.pbt");
  ProjectArchives archives;
  Project project;
  project.name = "Mission initiale";
  QString error;
  QVERIFY2(ProjectBundle::save(project, archives, path, &error), qPrintable(error));
  QSettings{}.setValue("recentProjects", QStringList{path});
  MainWindow window;
  window.show();
  QCoreApplication::processEvents();
  auto* recent = window.findChild<QMenu*>("recentFilesMenu");
  auto* timer = window.findChild<QTimer*>("projectAutosaveTimer");
  QVERIFY(recent && !recent->actions().isEmpty() && timer);

  project.name = "Mission récupérée";
  const auto recoveryPath = ProjectBundle::autosavePath(path);
  QVERIFY2(ProjectBundle::save(project, archives, recoveryPath, &error), qPrintable(error));
  const auto recover = [&] {
    QTimer::singleShot(0, &window, [] {
      if (auto* message = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
        message->button(QMessageBox::Yes)->click();
    });
    recent->actions().front()->trigger();
  };
  recover();
  QTRY_VERIFY(window.statusBar()->currentMessage().contains("automatique récupérée"));
  QVERIFY(ProjectBundle::discardAutosave(path));
  QVERIFY(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
  QTRY_VERIFY(window.statusBar()->currentMessage().contains("automatique effectuée"));
  const auto autosaved = ProjectBundle::load(recoveryPath, archives);
  QVERIFY2(autosaved.project, qPrintable(autosaved.error));
  QCOMPARE(autosaved.project->name, project.name);

  recover();
  QTRY_VERIFY(window.statusBar()->currentMessage().contains("automatique récupérée"));
  QVERIFY(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
  QAction* save = nullptr;
  for (auto* action : window.findChildren<QAction*>())
    if (action->text() == "Sauvegarder") { save = action; break; }
  QVERIFY(save);
  save->trigger();
  QTRY_VERIFY(!window.findChild<QObject*>("projectAutosaveWatcher"));
  QVERIFY(!ProjectBundle::hasAutosave(path));
  const auto saved = ProjectBundle::load(path, archives);
  QVERIFY2(saved.project, qPrintable(saved.error));
  QCOMPARE(saved.project->name, project.name);
}

void PresentationTests::recentFilesMigrateAndDiscardMissingEntries() {
  QTemporaryDir directory;
  QVERIFY(directory.isValid());
  const QString existing = directory.filePath("project.pbt");
  QFile file(existing);
  QVERIFY(file.open(QIODevice::WriteOnly));
  file.write("{}");
  file.close();
  {
    QSettings settings;
    settings.setValue("recentProject", existing);
    settings.setValue("recentProjects",
                      QStringList{directory.filePath("missing.pbt")});
    settings.sync();
  }
  QVERIFY(QFileInfo::exists(existing));
  QCOMPARE(QSettings{}.value("recentProject").toString(), existing);

  MainWindow window;
  auto *menu = window.findChild<QMenu *>("recentFilesMenu");
  QVERIFY(menu);
  QVERIFY(menu->isEnabled());
  QVERIFY(menu->actions().front()->text().contains("project.pbt"));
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

void PresentationTests::blockCardsCombinePartialAndPowerLimitBadges() {
  const auto render = [](CardVisualState state, bool exceeds) {
    QGraphicsScene scene;
    auto *card = new BlockCardItem({"Bloc", "BLOC", {}, state, 5.0, 3.0, 2.0},
                                   {}, [](QPointF) {}, [] {}, exceeds);
    scene.addItem(card);
    QImage image(card->rect().size().toSize(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    scene.render(&painter, card->rect(), card->rect());
    return image;
  };

  const auto powered = render(CardVisualState::Powered, false);
  const auto partial = render(CardVisualState::Partial, false);
  const auto off = render(CardVisualState::Off, false);
  const auto limit = render(CardVisualState::Powered, true);
  const auto combined = render(CardVisualState::Partial, true);
  const QPoint background(30, 55);
  QCOMPARE(partial.pixelColor(background), powered.pixelColor(background));
  QCOMPARE(combined.pixelColor(background), limit.pixelColor(background));
  QVERIFY(combined.pixelColor(background) != partial.pixelColor(background));

  const int badgeX = combined.width() - 20;
  QCOMPARE(partial.pixelColor(badgeX, 20), off.pixelColor(badgeX, 20));
  const auto iconFill = partial.pixelColor(partial.width() - 111, 22);
  QVERIFY(iconFill.green() > iconFill.red() && iconFill.green() > iconFill.blue());
  QCOMPARE(combined.pixelColor(badgeX, 20), limit.pixelColor(badgeX, 20));
  QCOMPARE(combined.pixelColor(badgeX, 47), partial.pixelColor(badgeX, 20));
  QVERIFY(combined.pixelColor(badgeX, 47) != limit.pixelColor(badgeX, 47));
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
  const auto load = makeLoad("Charge", {1});
  const auto source = makeSource("Source", {5});
  QVERIFY(service.addComponent(load, {0, 0}).accepted);
  QVERIFY(service.addComponent(source, {-100, 0}).accepted);
  QVERIFY(service.dropConnection(*source.output, *load.input, {}).accepted);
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
  const auto showsMeasurements = [&] {
    return std::ranges::any_of(timeline->scene()->items(), [](auto *item) {
      const auto *label = dynamic_cast<QGraphicsTextItem *>(item);
      return label && label->toPlainText().contains("1 W") &&
             label->toPlainText().contains("20 J");
    });
  };
  QTRY_VERIFY_WITH_TIMEOUT(showsMeasurements(), 5000);
  for (auto *item : timeline->scene()->items()) {
    QVERIFY(item->toolTip().isEmpty());
    if (auto *label = dynamic_cast<QGraphicsTextItem *>(item))
      QVERIFY(label->flags().testFlag(QGraphicsItem::ItemIgnoresTransformations));
  }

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
  const auto zoomedOut = rail.deviceTransform(QTransform::fromScale(0.25, 0.25))
                             .mapRect(rail.rect());
  QCOMPARE(zoomedOut.size(), rail.rect().size() * 0.25);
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
