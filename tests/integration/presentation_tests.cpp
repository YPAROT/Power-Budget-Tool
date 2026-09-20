#include <QtTest>

#include "presentation/main_window.h"
#include "presentation/power_analysis_window.h"

#include <QGraphicsView>
#include <QHeaderView>
#include <QLabel>
#include <QSettings>
#include <QTreeWidget>

using namespace pbt::application;
using namespace pbt::domain;
using namespace pbt::presentation;

class PresentationTests : public QObject {
  Q_OBJECT

private slots:
  void initTestCase();
  void mainWindowCompletesBackgroundCalculation();
  void analysisTreeUsesCompactResizableColorColumn();
};

void PresentationTests::initTestCase() {
  QCoreApplication::setOrganizationName("PowerBudgetToolTests");
  QCoreApplication::setApplicationName("PresentationTests");
  QSettings{}.clear();
}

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

QTEST_MAIN(PresentationTests)
#include "presentation_tests.moc"
