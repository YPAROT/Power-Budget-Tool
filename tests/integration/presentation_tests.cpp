#include <QtTest>

#include "presentation/main_window.h"
#include "presentation/navigable_graphics_view.h"
#include "presentation/power_analysis_window.h"
#include "presentation/scenario_editor_window.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileInfo>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QHeaderView>
#include <QLabel>
#include <QLineF>
#include <QMenu>
#include <QSettings>
#include <QScreen>
#include <QTemporaryDir>
#include <QTreeWidget>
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
  void analysisTreeUsesCompactResizableColorColumn();
  void auxiliaryWindowsAreUniqueAndIndependent();
  void graphicsViewsUseTheExpectedZoomAxes();
  void recentFilesMigrateAndDiscardMissingEntries();
  void workspaceRestoresDockVisibility();
};

void PresentationTests::initTestCase() {
  QCoreApplication::setOrganizationName("PowerBudgetToolTests");
  QCoreApplication::setApplicationName("PresentationTests");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                     QDir::tempPath() + "/pbt-presentation-tests");
  QSettings{}.clear();
}

void PresentationTests::init() { QSettings{}.clear(); }

void PresentationTests::mainWindowCompletesBackgroundCalculation() {
  MainWindow window;
  window.show();
  auto *status = window.findChild<QLabel *>("calculationStatus");
  QVERIFY(status);
  QTRY_VERIFY_WITH_TIMEOUT(status->text() != QStringLiteral("Calcul…"), 5000);
  QVERIFY(status->text().contains(QStringLiteral("Valide")));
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
  const double timelineAnchor = timeline.mapToScene(local.toPoint()).x();
  QWheelEvent timelineWheel(local, timeline.mapToGlobal(local.toPoint()), {},
                            {0, 120}, Qt::NoButton, Qt::NoModifier,
                            Qt::NoScrollPhase, false);
  QApplication::sendEvent(timeline.viewport(), &timelineWheel);
  QVERIFY(timeline.transform().m11() > 1.0);
  QCOMPARE(timeline.transform().m22(), 1.0);
  QVERIFY(std::abs(timelineAnchor - timeline.mapToScene(local.toPoint()).x()) <
          2.0);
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

QTEST_MAIN(PresentationTests)
#include "presentation_tests.moc"
