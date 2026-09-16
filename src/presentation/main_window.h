#pragma once
#include "application/project_service.h"
#include <QMainWindow>
class QGraphicsScene;class QGraphicsView;class QLabel;
namespace pbt::presentation {class MainWindow:public QMainWindow{public:explicit MainWindow(QWidget*parent=nullptr);private:void addSource();void addLoad();void addLinear();void addFixedEfficiency();void addEfficiencyCurve();void connectSelection();void refreshScene();void calculate();void save();void open();void updatePosition(const domain::ComponentId&,double,double);application::ProjectService service_;QGraphicsScene*scene_{};QGraphicsView*view_{};QLabel*status_{};QString currentFile_;int placementIndex_{};};}
