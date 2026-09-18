#pragma once

#include "application/project_service.h"

#include <QDialog>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

class QCheckBox;
class QComboBox;
class QGraphicsScene;
class QGraphicsView;
class QLabel;
class QTreeWidget;
class QTreeWidgetItem;
class QTimer;

namespace pbt::presentation {

class PowerAnalysisWindow final : public QDialog {
public:
  explicit PowerAnalysisWindow(application::ProjectService &,
                               QWidget *parent = nullptr);
  void refresh(std::optional<domain::ScenarioId> initialScenario = std::nullopt,
               std::optional<domain::ProfileId> initialProfile = std::nullopt);

private:
  void rebuildSelectors();
  void rebuildEntities();
  void rebuildMeasures();
  void rebuildChart();
  void rebuildTrends();
  void scheduleCalculation();
  void startCalculation();
  void changeEntity(QTreeWidgetItem *, int column);
  void changeMeasure(domain::PowerSeriesMetric, bool visible);
  void exportXlsx();
  void createSnapshot();
  void deleteSnapshot();
  domain::PowerEntityStyle styleFor(const domain::PowerEntityKey &) const;
  std::vector<domain::PowerSeriesKey> visibleSeries() const;
  QString seriesName(const domain::PowerSeriesKey &) const;
  double seriesValue(const domain::PowerSeriesKey &,
                     const domain::AnalysisResult &) const;
  std::optional<double> seriesLimit(const domain::PowerSeriesKey &) const;

  application::ProjectService &service_;
  QComboBox *scenarioSelector_{};
  QComboBox *profileSelector_{};
  QComboBox *snapshotSelector_{};
  QTreeWidget *entityTree_{};
  QCheckBox *inputMeasure_{};
  QCheckBox *outputMeasure_{};
  QCheckBox *lossMeasure_{};
  QGraphicsScene *chartScene_{};
  QGraphicsView *chartView_{};
  QLabel *violations_{};
  QLabel *trends_{};
  std::map<QTreeWidgetItem *, domain::PowerEntityKey> itemKeys_;
  std::optional<domain::ScenarioId> scenario_;
  std::optional<domain::ProfileId> profile_;
  std::optional<domain::SnapshotId> snapshot_;
  bool rebuilding_{};
  QTimer *calculationTimer_{};
  std::uint64_t calculationGeneration_{};
  std::vector<domain::ScenarioResult> scenarioResults_;
};

} // namespace pbt::presentation
