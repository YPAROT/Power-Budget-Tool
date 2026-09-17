#pragma once

#include "application/project_service.h"

#include <QMainWindow>

#include <optional>

class QCheckBox;
class QDoubleSpinBox;
class QGraphicsScene;
class QGraphicsView;
class QLabel;
class QLineEdit;
class QPushButton;

namespace pbt::presentation {

class MainWindow : public QMainWindow {
public:
    explicit MainWindow(QWidget* parent = nullptr);

private:
    void addSource();
    void addLoad();
    void addLinear();
    void addFixedEfficiency();
    void addEfficiencyCurve();
    void connectSelection();
    void refreshScene();
    void calculate();
    void save();
    void open();
    void updatePosition(const domain::ComponentId&, double, double);
    void updateInspectorFromSelection();
    void showComponentInInspector(const domain::ComponentId&);
    void clearInspector();
    void applyInspector();

    application::ProjectService service_;
    QGraphicsScene* scene_{};
    QGraphicsView* view_{};
    QLabel* status_{};
    QLabel* inspectorTitle_{};
    QLineEdit* nameEdit_{};
    QCheckBox* enabledEdit_{};
    QLabel* primaryLabel_{};
    QDoubleSpinBox* primaryEdit_{};
    QLabel* secondaryLabel_{};
    QDoubleSpinBox* secondaryEdit_{};
    QLabel* inspectorHint_{};
    QPushButton* applyButton_{};
    std::optional<domain::ComponentId> inspectedComponent_;
    QString currentFile_;
    int placementIndex_{};
};

} // namespace pbt::presentation
