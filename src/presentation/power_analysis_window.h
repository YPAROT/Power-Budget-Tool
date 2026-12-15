// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once

#include "application/project_service.h"

#include <QMainWindow>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <vector>

class QCheckBox;
class QComboBox;
class QGraphicsScene;
class QCloseEvent;
class QLabel;
class QListWidget;
class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;
class QTimer;
class QSplitter;

namespace pbt::presentation {

class NavigableGraphicsView;

class PowerAnalysisWindow final : public QMainWindow {
public:
  explicit PowerAnalysisWindow(application::ProjectService &,
                               QWidget *parent = nullptr,
                               std::function<void(std::string)> revealInSchematic = {});
  void refresh(std::optional<domain::ScenarioId> initialScenario = std::nullopt,
               std::optional<domain::ProfileId> initialProfile = std::nullopt);
  void restoreUiState();
  void saveUiState() const;
  void resetUiState();

protected:
  void closeEvent(QCloseEvent *) override;

private:
  void rebuildSelectors();
  void rebuildEntities();
  void rebuildMeasures();
  void rebuildChart();
  void rebuildTrends();
  void scheduleCalculation();
  void startCalculation();
  void changeEntity(QTreeWidgetItem *, int column);
  void applyEntityFilters();
  void revealCurrentEntity();
  void changeMeasure(domain::PowerSeriesMetric, bool visible);
  void exportXlsx();
  void createSnapshot();
  void deleteSnapshot();
  domain::PowerEntityStyle styleFor(const domain::PowerEntityKey &) const;
  std::vector<domain::PowerSeriesKey> visibleSeries() const;
  QString seriesName(const domain::PowerSeriesKey &) const;
  QString entityPath(const domain::PowerEntityKey &) const;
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
  QCheckBox *portPowerMeasure_{};
  QCheckBox *portCurrentMeasure_{};
  QGraphicsScene *chartScene_{};
  NavigableGraphicsView *chartView_{};
  QSplitter *splitter_{};
  QSplitter *chartSplitter_{};
  QListWidget *legend_{};
  QLineEdit *entitySearch_{};
  QCheckBox *showComponents_{};
  QCheckBox *showContainers_{};
  QCheckBox *showPorts_{};
  QLabel *violations_{};
  std::vector<std::string> issueTargets_;
  bool canRevealInSchematic_{};
  QLabel *trends_{};
  std::map<QTreeWidgetItem *, domain::PowerEntityKey> itemKeys_;
  std::optional<domain::ScenarioId> scenario_;
  std::optional<domain::ProfileId> profile_;
  std::optional<domain::SnapshotId> snapshot_;
  bool rebuilding_{};
  bool fitOnNextChart_{true};
  bool rebuildingChart_{};
  QTimer *calculationTimer_{};
  std::uint64_t calculationGeneration_{};
  std::vector<domain::ScenarioResult> scenarioResults_;
};

} // namespace pbt::presentation
