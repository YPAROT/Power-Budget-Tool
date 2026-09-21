// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "presentation/help_window.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QShortcut>
#include <QSplitter>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocument>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace pbt::presentation {

HelpWindow::HelpWindow(QWidget *parent) : QMainWindow(parent) {
  setObjectName("helpWindow");
  setWindowTitle("Manuel utilisateur — Power Budget Tool");
  setAttribute(Qt::WA_QuitOnClose, false);
  resize(1050, 720);

  auto *central = new QWidget(this);
  auto *layout = new QVBoxLayout(central);
  auto *searchRow = new QHBoxLayout;
  search_ = new QLineEdit(central);
  search_->setObjectName("helpSearch");
  search_->setPlaceholderText("Rechercher dans le manuel…");
  auto *previous = new QPushButton("Précédent", central);
  auto *next = new QPushButton("Suivant", central);
  searchRow->addWidget(new QLabel("Recherche", central));
  searchRow->addWidget(search_, 1);
  searchRow->addWidget(previous);
  searchRow->addWidget(next);
  layout->addLayout(searchRow);

  auto *splitter = new QSplitter(Qt::Horizontal, central);
  contents_ = new QTreeWidget(splitter);
  contents_->setObjectName("helpContents");
  contents_->setHeaderHidden(true);
  browser_ = new QTextBrowser(splitter);
  browser_->setObjectName("helpBrowser");
  browser_->setOpenExternalLinks(true);
  browser_->setSource(QUrl("qrc:/icons/resources/manual.html"));
  splitter->addWidget(contents_);
  splitter->addWidget(browser_);
  splitter->setStretchFactor(0, 0);
  splitter->setStretchFactor(1, 1);
  splitter->setSizes({245, 800});
  layout->addWidget(splitter, 1);
  setCentralWidget(central);

  buildContents();
  connect(contents_, &QTreeWidget::itemActivated, this,
          [this](QTreeWidgetItem *item) { activateEntry(item); });
  connect(contents_, &QTreeWidget::itemClicked, this,
          [this](QTreeWidgetItem *item) { activateEntry(item); });
  connect(search_, &QLineEdit::returnPressed, this,
          [this] { findText(false); });
  connect(next, &QPushButton::clicked, this, [this] { findText(false); });
  connect(previous, &QPushButton::clicked, this, [this] { findText(true); });
  new QShortcut(QKeySequence::Find, this, [this] {
    search_->setFocus();
    search_->selectAll();
  });
}

void HelpWindow::buildContents() {
  const QList<QPair<QString, QString>> entries{
      {"Prise en main", "start"},
      {"Schéma électrique", "schematic"},
      {"Composants", "components"},
      {"Connexions et rails", "connections"},
      {"Conteneurs et modes", "containers-modes"},
      {"Scénarios et blocs répétés", "scenarios"},
      {"Profils et avertissements", "profiles"},
      {"Analyse de puissance", "analysis"},
      {"Instantanés et export", "snapshots-export"},
      {"Fichiers et récupération", "files"},
      {"Navigation et raccourcis", "navigation"},
      {"États et diagnostics", "diagnostics"},
      {"Licence et assistance IA", "legal"},
      {"Glossaire", "glossary"}};
  for (const auto &[title, anchor] : entries) {
    auto *item = new QTreeWidgetItem(contents_, {title});
    item->setData(0, Qt::UserRole, anchor);
  }
}

void HelpWindow::activateEntry(QTreeWidgetItem *item) {
  if (item)
    showSection(item->data(0, Qt::UserRole).toString());
}

void HelpWindow::showSection(const QString &anchor) {
  const QString suffix = anchor.isEmpty() ? QString{} : "#" + anchor;
  browser_->setSource(QUrl("qrc:/icons/resources/manual.html" + suffix));
  show();
  raise();
  activateWindow();
}

void HelpWindow::findText(bool backward) {
  if (search_->text().isEmpty())
    return;
  QTextDocument::FindFlags flags;
  if (backward)
    flags |= QTextDocument::FindBackward;
  if (!browser_->find(search_->text(), flags)) {
    browser_->moveCursor(backward ? QTextCursor::End : QTextCursor::Start);
    browser_->find(search_->text(), flags);
  }
}

} // namespace pbt::presentation
