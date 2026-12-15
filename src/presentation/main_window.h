// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once

#include "application/project_service.h"
#include "persistence/project_bundle.h"

#include <QMainWindow>
#include <QList>
#include <QMap>
#include <QRectF>

#include <cstdint>
#include <memory>
#include <functional>
#include <map>
#include <mutex>
#include <optional>

class QCheckBox;
class QAction;
class QComboBox;
class QDockWidget;
class QDoubleSpinBox;
class QGraphicsScene;
class QGraphicsItem;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QTableWidget;
class QTableWidgetItem;
class QTabBar;
class QTreeWidget;
class QPointF;
class QTimer;
class QCloseEvent;
template<class T> class QFutureWatcher;

namespace pbt::presentation {

class NavigableGraphicsView;
class HelpWindow;
class PowerAnalysisWindow;
class ScenarioEditorWindow;
class BoardViewWindow;

class MainWindow : public QMainWindow {
public:
  explicit MainWindow(QWidget *parent = nullptr);

protected:
  void closeEvent(QCloseEvent *) override;
  void changeEvent(QEvent *) override;
  bool eventFilter(QObject *, QEvent *) override;

private:

  struct CalculationBundle {
    std::map<domain::ModeId, domain::PowerW> modes;
    domain::AnalysisResult analysis;
  };
  void addSource();
  void addLoad();
  void addLinear();
  void addDcDc();
  void addCustomLaw();
  void beginComponentPlacement(domain::Component, bool duplicate = false);
  void beginObjectPlacement(std::unique_ptr<QGraphicsItem>, std::function<domain::OperationResult(domain::Point)>);
  void cancelObjectPlacement();
  void addEfficiencyPoint();
  void removeEfficiencyPoint();
  void connectSelection();
  void deleteSelection();
  void duplicateSelection();
  void addWaypoint(const domain::ConnectionId &, double, double);
  void moveWaypoint(const domain::ConnectionId &, int index, double, double);
  void deleteWaypoint(const domain::ConnectionId &, int index);
  void dropConnection(const domain::PortId &, const QPointF &);
  void dropBlockPort(const domain::BlockId &, const domain::BlockPortId &,
                     const QPointF &);
  void dropInternalBlockPort(const domain::BlockId &, const domain::BlockPortId &,
                             const QPointF &);
  void dropEndpoint(const domain::ConnectionId &, int endpoint,
                    const QPointF &);
  void highlightCompatiblePorts(
      const domain::PortId &, bool,
      std::optional<domain::ConnectionId> ignoredConnection = std::nullopt);
  void refreshScene();
  void startRecalculation();
  void renderScene(CalculationBundle);
  void calculate();
  void newProject();
  bool confirmProjectReplacement();
  void save();
  void saveAs();
  void saveToFile(const QString &path);
  void open();
  void openRecent(const QString &);
  void rebuildRecentFilesMenu();
  void rememberRecentFile(const QString &);
  void autosave();
  void discardAutosave(const QString &path);
  void recoverAutosaveAtStartup();
  bool loadProjectFile(const QString &, bool offerRecovery);
  void finishProjectLoad(const QString&, bool recovered, persistence::LoadResult,
                         std::shared_ptr<persistence::ProjectArchives>);
  void updatePosition(const domain::ComponentId &, double, double);
  void updateBlockPosition(const domain::BlockId &, double, double);
  void updateInspectorFromSelection();
  void showComponentInInspector(const domain::ComponentId &);
  void showContainerInInspector(const domain::ContainerId &);
  void showBlockInInspector(const domain::BlockId &);
  void rebuildBlockInspector();
  void addInspectorBlockPort(domain::PortDirection);
  void removeInspectorBlockPort();
  void moveInspectorBlockPort(bool up);
  void openInspectorBlockPortRail();
  void showRailInInspector(const domain::RailId &);
  void showConnectionInInspector(const domain::ConnectionId &);
  void updateRailLabelPosition(const domain::RailId &, double, double);
  void clearInspector();
  void clearSchematicSelection();
  void addBlockPortNoConnectAction(QMenu &, QGraphicsItem *);
  void addRailReferenceActions(QMenu &, QGraphicsItem *);
  std::optional<domain::RailId> pendingRailReference_;
  void updateRailLabelVisibility();
  void applyInspector();
  void rebuildModesPanel(const std::map<domain::ModeId, domain::PowerW> &);
  void showModeDetails(std::optional<domain::ModeId>);
  void loadSelectedMode();
  void saveSelectedMode();
  void createMode();
  void renameMode();
  void deleteMode();
  void toggleComponent(const domain::ComponentId &);
  void openScenarioEditor();
  void openPowerAnalysis(std::optional<domain::ScenarioId> = std::nullopt,
                         std::optional<domain::ProfileId> = std::nullopt);
  void openHelp(const QString &section = {});
  void showAbout();
  void notifyProjectChanged();
  void restoreUiState();
  void saveUiState();
  void resetUiState();
  void fitDiagram();
  void resetDiagramZoom();
  void rebuildProfilesPanel();
  void showProfileDetails(const domain::ProfileId &);
  void createProfile();
  void deleteProfile();
  void createContainer();
  void applyContainer();
  void deleteContainer();
  void promoteContainerToBlock();
  void createBlock();
  void createEmptyBlock();
  void updateSchematicSelectionActions();
  void importOdbForSelectedBlock();
  void cleanSelectedBlockBoard();
  void removeOdbFromSelectedBlock();
  void openBoardView(std::optional<domain::BlockId> = std::nullopt);
  void beginBoardAssociation(domain::BlockId, std::string reference);
  void finishBoardAssociation(bool validate);
  void rebuildBlocksPanel();
  void promoteSelectedRailToBlockPort(domain::PortDirection);
  void removeSelectedRailBlockPort();
  void renameSelectedRailBlockPort();
  void synchronizeActiveBlockPorts();
  void openBlockView(std::optional<domain::BlockId>);
  void revealEntityInSchematic(const std::string&);
  void closeBlockView(int);

  application::ProjectService service_;
  QGraphicsScene *scene_{};
  NavigableGraphicsView *view_{};
  QLabel *status_{};
  QLabel *zoomStatus_{};
  QLabel *inspectorTitle_{};
  QLineEdit *nameEdit_{};
  QCheckBox *enabledEdit_{};
  QCheckBox *railLabelVisibleEdit_{};
  bool railLabelsVisible_{true};
  QLabel *primaryLabel_{};
  QDoubleSpinBox *primaryEdit_{};
  QLabel *secondaryLabel_{};
  QDoubleSpinBox *secondaryEdit_{};
  QLabel *inspectorHint_{};
  QWidget *blockInspectorPanel_{};
  QWidget *containerInspectorPanel_{};
  QComboBox *blockParentEdit_{};
  QTableWidget *blockMembersTable_{};
  QTableWidget *blockPortsTable_{};
  QPushButton *blockRemovePortButton_{};
  QPushButton *applyButton_{};
  QTableWidget *efficiencyTable_{};
  QLabel *lawLabel_{};
  QLineEdit *lawExpression_{};
  QPushButton *addEfficiencyPointButton_{};
  QPushButton *removeEfficiencyPointButton_{};
  QLabel *currentModePower_{};
  QPushButton *modeActionsButton_{};
  QTableWidget *modeTable_{};
  ScenarioEditorWindow *scenarioEditorWindow_{};
  PowerAnalysisWindow *powerAnalysisWindow_{};
  HelpWindow *helpWindow_{};
  std::shared_ptr<pbt::persistence::ProjectArchives> projectArchives_{std::make_shared<pbt::persistence::ProjectArchives>()};
  BoardViewWindow *boardViewWindow_{};
  QMenu *recentFilesMenu_{};
  QAction *scenarioWindowAction_{};
  QAction *analysisWindowAction_{};
  QList<QAction *> themedActions_;
  QAction *duplicateAction_{};
  QAction *blockFromSelectionAction_{};
  QList<QDockWidget *> managedDocks_;
  QTableWidget *profileTable_{};
  QPushButton *deleteProfileButton_{};
  QComboBox *containerParent_{};
  QDoubleSpinBox *containerMargin_{};
  QCheckBox *containerEnabled_{};
  QTableWidget *containerMembers_{};
  QLabel *containerResult_{};
  QPushButton *deleteContainerButton_{};
  QPushButton *promoteContainerButton_{};
  QTreeWidget *blockTree_{};
  QTabBar *schematicTabs_{};
  QWidget *associationBanner_{};
  QLabel *associationLabel_{};
  QPushButton *associationValidateButton_{};
  std::optional<domain::BlockId> associationBlock_;
  std::optional<domain::BoardAssociationTarget> associationCandidate_;
  std::string associationReference_;
  std::optional<domain::ComponentId> inspectedComponent_;
  std::optional<std::pair<QString, QString>> entityToReveal_;
  std::optional<domain::ContainerId> inspectedContainer_;
  std::optional<domain::BlockId> inspectedBlock_;
  bool rebuildingBlockInspector_{};
  std::optional<domain::RailId> inspectedRail_;
  std::optional<domain::ModeId> selectedMode_;
  std::optional<domain::ProfileId> activeProfile_;
  std::optional<domain::BlockId> activeBlock_;
  std::optional<domain::ConnectionId> selectedConnection_;
  std::optional<domain::RailId> selectedRail_;
  QString currentFile_;
  QTimer *autosaveTimer_{};
  QTimer *recalculationTimer_{};
  std::uint64_t calculationGeneration_{};
  std::optional<domain::AnalysisResult> latestAnalysis_;
  std::uint64_t lastAutosaveSerial_{};
  struct AutosaveJob {
    std::mutex commitMutex;
    bool canceled{};
    std::uint64_t serial{};
    QFutureWatcher<QString>* watcher{};
  };
  QMap<QString, std::shared_ptr<AutosaveJob>> autosaveJobs_;
  bool closingAfterAutosave_{};
  std::uint64_t projectLoadGeneration_{};
  std::function<domain::OperationResult(domain::Point)> placeObject_;
  std::optional<QRectF> placementSceneExtent_;
  std::optional<QPointF> placementViewCenter_;
};

} // namespace pbt::presentation
