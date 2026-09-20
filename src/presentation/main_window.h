#pragma once

#include "application/project_service.h"

#include <QMainWindow>

#include <cstdint>
#include <optional>
#include <vector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QGraphicsScene;
class QGraphicsView;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;
class QTableWidgetItem;
class QPointF;
class QTimer;
class QCloseEvent;

namespace pbt::presentation {

class PowerAnalysisWindow;

class MainWindow : public QMainWindow {
public:
  explicit MainWindow(QWidget *parent = nullptr);

protected:
  void closeEvent(QCloseEvent *) override;

private:
  struct CalculationBundle {
    domain::AnalysisResult analysis;
    std::vector<domain::ScenarioResult> scenarios;
  };
  void addSource();
  void addLoad();
  void addLinear();
  void addDcDc();
  void addCustomLaw();
  void addEfficiencyPoint();
  void removeEfficiencyPoint();
  void connectSelection();
  void deleteSelection();
  void addWaypoint(const domain::ConnectionId &, double, double);
  void moveWaypoint(const domain::ConnectionId &, int index, double, double);
  void deleteWaypoint(const domain::ConnectionId &, int index);
  void dropConnection(const domain::PortId &, const QPointF &);
  void dropEndpoint(const domain::ConnectionId &, int endpoint,
                    const QPointF &);
  void refreshScene();
  void startRecalculation();
  void renderScene(CalculationBundle);
  void calculate();
  void save();
  void open();
  void autosave();
  void recoverAutosaveAtStartup();
  bool loadProjectFile(const QString &, bool offerRecovery);
  void updatePosition(const domain::ComponentId &, double, double);
  void updateInspectorFromSelection();
  void showComponentInInspector(const domain::ComponentId &);
  void showRailInInspector(const domain::RailId &);
  void showConnectionInInspector(const domain::ConnectionId &);
  void updateRailLabelPosition(const domain::RailId &, double, double);
  void clearInspector();
  void applyInspector();
  void rebuildModesPanel();
  void selectMode(int index);
  void createMode();
  void renameMode();
  void deleteMode();
  void toggleComponent(const domain::ComponentId &);
  void rebuildScenariosPanel();
  void rebuildTimeline();
  void openPowerAnalysis();
  void selectScenario(int index);
  void createScenario();
  void renameScenario();
  void deleteScenario();
  void addScenarioSegment();
  void removeScenarioSegment();
  void moveScenarioSegment(int offset);
  void createScenarioRepeatBlock();
  void dissolveScenarioRepeatBlock();
  void rebuildProfilesPanel();
  void selectProfile(int index);
  void createProfile();
  void renameProfile();
  void deleteProfile();
  void updateProfileThreshold(QTableWidgetItem *);
  void updateContainerProfileThreshold(QTableWidgetItem *);
  void createContainer();
  void rebuildContainersPanel();
  void selectContainer(int index);
  void applyContainer();
  void deleteContainer();

  application::ProjectService service_;
  QGraphicsScene *scene_{};
  QGraphicsView *view_{};
  QLabel *status_{};
  QLabel *inspectorTitle_{};
  QLineEdit *nameEdit_{};
  QCheckBox *enabledEdit_{};
  QLabel *primaryLabel_{};
  QDoubleSpinBox *primaryEdit_{};
  QLabel *secondaryLabel_{};
  QDoubleSpinBox *secondaryEdit_{};
  QLabel *inspectorHint_{};
  QPushButton *applyButton_{};
  QTableWidget *efficiencyTable_{};
  QLabel *lawLabel_{};
  QLineEdit *lawExpression_{};
  QPushButton *addEfficiencyPointButton_{};
  QPushButton *removeEfficiencyPointButton_{};
  QComboBox *modeSelector_{};
  QTableWidget *modeTable_{};
  QPushButton *renameModeButton_{};
  QPushButton *deleteModeButton_{};
  QComboBox *scenarioSelector_{};
  QDoubleSpinBox *scenarioMargin_{};
  QTableWidget *scenarioTable_{};
  QLabel *scenarioResult_{};
  QGraphicsScene *timelineScene_{};
  QGraphicsView *timelineView_{};
  PowerAnalysisWindow *powerAnalysisWindow_{};
  QPushButton *renameScenarioButton_{};
  QPushButton *deleteScenarioButton_{};
  QComboBox *profileSelector_{};
  QTableWidget *profileTable_{};
  QTableWidget *containerProfileTable_{};
  QCheckBox *globalLossEnabled_{};
  QDoubleSpinBox *globalLossLimit_{};
  QPushButton *renameProfileButton_{};
  QPushButton *deleteProfileButton_{};
  QComboBox *containerSelector_{};
  QLineEdit *containerName_{};
  QComboBox *containerParent_{};
  QDoubleSpinBox *containerMargin_{};
  QCheckBox *containerEnabled_{};
  QTableWidget *containerMembers_{};
  QLabel *containerResult_{};
  QPushButton *deleteContainerButton_{};
  std::optional<domain::ComponentId> inspectedComponent_;
  std::optional<domain::RailId> inspectedRail_;
  std::optional<domain::ModeId> activeMode_;
  std::optional<domain::ScenarioId> activeScenario_;
  std::optional<domain::ProfileId> activeProfile_;
  std::optional<domain::ContainerId> activeContainer_;
  std::optional<domain::ConnectionId> selectedConnection_;
  std::optional<domain::RailId> selectedRail_;
  QString currentFile_;
  QTimer *autosaveTimer_{};
  QTimer *recalculationTimer_{};
  std::uint64_t calculationGeneration_{};
  std::optional<domain::AnalysisResult> latestAnalysis_;
  std::vector<domain::ScenarioResult> latestScenarioResults_;
  std::uint64_t lastAutosaveSerial_{};
  int placementIndex_{};
};

} // namespace pbt::presentation
