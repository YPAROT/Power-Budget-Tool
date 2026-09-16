#include "presentation/main_window.h"
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QLabel>
#include <QStatusBar>
namespace pbt::presentation {MainWindow::MainWindow(QWidget*p):QMainWindow(p){setWindowTitle("Power Budget Tool V2");resize(1100,700);auto*scene=new QGraphicsScene(this);scene->addText("Power Budget Tool V2 — éditeur de schéma");auto*view=new QGraphicsView(scene,this);view->setRenderHint(QPainter::Antialiasing);setCentralWidget(view);statusBar()->addWidget(new QLabel("Nouveau projet — 0 W",this));}}
