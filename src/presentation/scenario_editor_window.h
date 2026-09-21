// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once

#include "application/project_service.h"

#include <QMainWindow>

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

class QCloseEvent;
class QComboBox;
class QDoubleSpinBox;
class QGraphicsScene;
class QLabel;
class QPushButton;
class QSplitter;
class QTableWidget;
class QTimer;

namespace pbt::presentation {

class NavigableGraphicsView;

class ScenarioEditorWindow final : public QMainWindow {
public:
  using ProjectChanged = std::function<void()>;
  using AnalysisRequested = std::function<void(
      std::optional<domain::ScenarioId>, std::optional<domain::ProfileId>)>;

  ScenarioEditorWindow(application::ProjectService &, ProjectChanged,
                       AnalysisRequested, ProjectChanged undo,
                       ProjectChanged redo, QWidget *parent = nullptr);

  void refresh();
  std::optional<domain::ScenarioId> activeScenario() const;
  std::optional<domain::ProfileId> activeProfile() const;
  void restoreUiState();
  void saveUiState() const;
  void resetUiState();

protected:
  void closeEvent(QCloseEvent *) override;

private:
  void rebuildSelectors();
  void rebuildTable();
  void rebuildTimeline();
  void scheduleCalculation();
  void startCalculation();
  void projectChanged();
  void selectScenario(int);
  void selectProfile(int);
  void createScenario();
  void renameScenario();
  void deleteScenario();
  void addSegment();
  void removeSegment();
  void moveSegment(int);
  void createRepeatBlock();
  void dissolveRepeatBlock();

  application::ProjectService &service_;
  ProjectChanged changed_;
  AnalysisRequested analysisRequested_;
  QComboBox *scenarioSelector_{};
  QComboBox *profileSelector_{};
  QDoubleSpinBox *margin_{};
  QTableWidget *table_{};
  QLabel *result_{};
  QGraphicsScene *timelineScene_{};
  NavigableGraphicsView *timelineView_{};
  QSplitter *splitter_{};
  QPushButton *renameButton_{};
  QPushButton *deleteButton_{};
  QTimer *calculationTimer_{};
  std::optional<domain::ScenarioId> scenario_;
  std::optional<domain::ProfileId> profile_;
  std::vector<domain::ScenarioResult> results_;
  std::uint64_t calculationGeneration_{};
  bool rebuilding_{};
  bool rebuildingTimeline_{};
};

} // namespace pbt::presentation
