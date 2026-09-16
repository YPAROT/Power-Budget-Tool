#include "presentation/main_window.h"
#include <QApplication>
int main(int argc,char**argv){QApplication app(argc,argv);pbt::presentation::MainWindow w;w.show();return app.exec();}
