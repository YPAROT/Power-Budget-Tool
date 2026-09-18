#include "presentation/main_window.h"
#include <QApplication>
int main(int argc,char**argv){QApplication app(argc,argv);QCoreApplication::setOrganizationName("PowerBudgetTool");QCoreApplication::setApplicationName("PowerBudgetToolV2");pbt::presentation::MainWindow w;w.show();return app.exec();}
