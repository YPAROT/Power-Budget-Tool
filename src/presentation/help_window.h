// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once

#include <QMainWindow>

class QLineEdit;
class QTextBrowser;
class QTreeWidget;
class QTreeWidgetItem;

namespace pbt::presentation {

class HelpWindow final : public QMainWindow {
  Q_OBJECT

public:
  explicit HelpWindow(QWidget *parent = nullptr);

  void showSection(const QString &anchor = {});

private:
  void buildContents();
  void activateEntry(QTreeWidgetItem *);
  void findText(bool backward);

  QTreeWidget *contents_{};
  QTextBrowser *browser_{};
  QLineEdit *search_{};
};

} // namespace pbt::presentation
