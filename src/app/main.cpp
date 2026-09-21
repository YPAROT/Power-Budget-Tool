// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "presentation/main_window.h"

#include <QApplication>
#include <QCoreApplication>

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  QCoreApplication::setOrganizationName("PowerBudgetTool");
  QCoreApplication::setApplicationName("PowerBudgetToolV2");
  QCoreApplication::setApplicationVersion(PBT_VERSION);
  pbt::presentation::MainWindow window;
  window.show();
  return app.exec();
}
