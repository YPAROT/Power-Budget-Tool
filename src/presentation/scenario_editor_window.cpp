// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "presentation/scenario_editor_window.h"

#include "presentation/navigable_graphics_view.h"
#include "presentation/ui_state.h"

#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFutureWatcher>
#include <QFontMetricsF>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsTextItem>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>
#include <QtConcurrent>

#include <algorithm>
#include <cmath>
#include <ranges>

namespace pbt::presentation {
namespace {
using namespace domain;

QString firstDiagnostic(const OperationResult &result) {
  return result.diagnostics.empty()
             ? QString("Modification refusée")
             : QString::fromStdString(result.diagnostics.front().message);
}

QString statusName(AnalysisStatus status) {
  return status == AnalysisStatus::Incomplete ? "Incomplet"
         : status == AnalysisStatus::Warning  ? "Warning"
                                               : "Valide";
}
QPen cosmeticPen(const QColor &color, qreal width = 1,
                 Qt::PenStyle style = Qt::SolidLine) {
  QPen pen(color, width, style);
  pen.setCosmetic(true);
  return pen;
}
QString timelineBlockText(const QString &name, const QString &duration,
                          const QString &status, const QString &loss,
                          const QString &energy, qreal pixelWidth,
                          const QFontMetricsF &metrics) {
  const int available = static_cast<int>(pixelWidth - 16);
  if (available < 24)
    return {};
  const auto fit = [&](const QString &full, const QString &compact) {
    return metrics.horizontalAdvance(full) <= available
               ? full : metrics.elidedText(compact, Qt::ElideRight, available);
  };
  return QStringList{fit(name, name), fit(duration + " — " + status, duration),
                     fit("Dissipation · " + loss, loss),
                     fit("Énergie · " + energy, energy)}.join(QLatin1Char('\n'));
}
} // namespace

ScenarioEditorWindow::ScenarioEditorWindow(
    application::ProjectService &service, ProjectChanged changed,
    AnalysisRequested analysisRequested, ProjectChanged undo,
    ProjectChanged redo, QWidget *parent)
    : QMainWindow(parent), service_(service), changed_(std::move(changed)),
      analysisRequested_(std::move(analysisRequested)) {
  setWindowFlag(Qt::Window, true);
  setObjectName("scenarioEditorWindow");
  setWindowTitle("Éditeur de scénarios");
  setAttribute(Qt::WA_QuitOnClose, false);
  resize(980, 680);

  auto *editMenu = menuBar()->addMenu("Édition");
  editMenu->addAction("Annuler", QKeySequence::Undo, this,
                      [undo = std::move(undo)] { undo(); });
  editMenu->addAction("Rétablir", QKeySequence::Redo, this,
                      [redo = std::move(redo)] { redo(); });
  auto *viewMenu = menuBar()->addMenu("Affichage");
  viewMenu->addAction("Afficher toute la durée", this,
                      [this] { timelineView_->fitContent(); });

  auto *central = new QWidget(this);
  auto *root = new QVBoxLayout(central);
  auto *selectors = new QHBoxLayout;
  scenarioSelector_ = new QComboBox(central);
  scenarioSelector_->setObjectName("scenarioSelector");
  profileSelector_ = new QComboBox(central);
  profileSelector_->setObjectName("scenarioProfileSelector");
  selectors->addWidget(new QLabel("Scénario", central));
  selectors->addWidget(scenarioSelector_, 1);
  selectors->addWidget(new QLabel("Profil", central));
  selectors->addWidget(profileSelector_, 1);
  root->addLayout(selectors);

  splitter_ = new QSplitter(Qt::Vertical, central);
  splitter_->setObjectName("scenarioSplitter");
  auto *editor = new QWidget(splitter_);
  auto *editorLayout = new QVBoxLayout(editor);
  auto *scenarioButtons = new QHBoxLayout;
  auto *createButton = new QPushButton("Créer", editor);
  renameButton_ = new QPushButton("Renommer", editor);
  deleteButton_ = new QPushButton("Supprimer", editor);
  scenarioButtons->addWidget(createButton);
  scenarioButtons->addWidget(renameButton_);
  scenarioButtons->addWidget(deleteButton_);
  scenarioButtons->addStretch();
  scenarioButtons->addWidget(new QLabel("Facteur de marge", editor));
  margin_ = new QDoubleSpinBox(editor);
  margin_->setRange(1.0, 100.0);
  margin_->setDecimals(3);
  margin_->setSingleStep(0.05);
  scenarioButtons->addWidget(margin_);
  editorLayout->addLayout(scenarioButtons);

  table_ = new QTableWidget(0, 2, editor);
  table_->setObjectName("scenarioTimelineTable");
  table_->setHorizontalHeaderLabels(
      {"Mode ou bloc", "Durée (s) / répétitions"});
  table_->setSelectionBehavior(QAbstractItemView::SelectRows);
  table_->setSelectionMode(QAbstractItemView::ExtendedSelection);
  table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
  table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Interactive);
  table_->setColumnWidth(0, 460);
  table_->setColumnWidth(1, 210);
  editorLayout->addWidget(table_, 1);
  auto *segmentButtons = new QHBoxLayout;
  auto *addButton = new QPushButton("Ajouter", editor);
  auto *removeButton = new QPushButton("Retirer", editor);
  auto *upButton = new QPushButton("Monter", editor);
  auto *downButton = new QPushButton("Descendre", editor);
  auto *repeatButton = new QPushButton("Répéter", editor);
  auto *dissolveButton = new QPushButton("Dissoudre", editor);
  for (auto *button : {addButton, removeButton, upButton, downButton,
                       repeatButton, dissolveButton})
    segmentButtons->addWidget(button);
  segmentButtons->addStretch();
  editorLayout->addLayout(segmentButtons);
  result_ = new QLabel(editor);
  result_->setWordWrap(true);
  editorLayout->addWidget(result_);

  auto *timelinePanel = new QWidget(splitter_);
  auto *timelineLayout = new QVBoxLayout(timelinePanel);
  auto *timelineHeader = new QHBoxLayout;
  timelineHeader->addWidget(new QLabel("Chronologie", timelinePanel));
  timelineHeader->addStretch();
  auto *fitButton = new QPushButton("Afficher toute la durée", timelinePanel);
  auto *analysisButton = new QPushButton("Analyse de puissance…", timelinePanel);
  timelineHeader->addWidget(fitButton);
  timelineHeader->addWidget(analysisButton);
  timelineLayout->addLayout(timelineHeader);
  timelineScene_ = new QGraphicsScene(this);
  timelineView_ = new NavigableGraphicsView(
      timelineScene_, NavigableGraphicsView::Mode::HorizontalTimeline,
      timelinePanel);
  timelineView_->setObjectName("scenarioTimelineView");
  timelineView_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  timelineView_->setViewportChangedCallback([this](QRectF) {
    if (!rebuildingTimeline_)
      rebuildTimeline();
  });
  timelineLayout->addWidget(timelineView_, 1);
  splitter_->addWidget(editor);
  splitter_->addWidget(timelinePanel);
  splitter_->setStretchFactor(0, 3);
  splitter_->setStretchFactor(1, 1);
  root->addWidget(splitter_, 1);
  setCentralWidget(central);

  connect(scenarioSelector_, &QComboBox::currentIndexChanged, this,
          [this](int index) { selectScenario(index); });
  connect(profileSelector_, &QComboBox::currentIndexChanged, this,
          [this](int index) { selectProfile(index); });
  connect(createButton, &QPushButton::clicked, this,
          [this] { createScenario(); });
  connect(renameButton_, &QPushButton::clicked, this,
          [this] { renameScenario(); });
  connect(deleteButton_, &QPushButton::clicked, this,
          [this] { deleteScenario(); });
  connect(addButton, &QPushButton::clicked, this, [this] { addSegment(); });
  connect(removeButton, &QPushButton::clicked, this,
          [this] { removeSegment(); });
  connect(upButton, &QPushButton::clicked, this, [this] { moveSegment(-1); });
  connect(downButton, &QPushButton::clicked, this, [this] { moveSegment(1); });
  connect(repeatButton, &QPushButton::clicked, this,
          [this] { createRepeatBlock(); });
  connect(dissolveButton, &QPushButton::clicked, this,
          [this] { dissolveRepeatBlock(); });
  connect(fitButton, &QPushButton::clicked, timelineView_,
          &NavigableGraphicsView::fitContent);
  connect(analysisButton, &QPushButton::clicked, this, [this] {
    analysisRequested_(scenario_, profile_);
  });
  connect(margin_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
    if (rebuilding_ || !scenario_)
      return;
    const auto operation = service_.setScenarioMargin(*scenario_, value);
    if (!operation.accepted)
      QMessageBox::warning(this, "Scénarios", firstDiagnostic(operation));
    projectChanged();
  });

  calculationTimer_ = new QTimer(this);
  calculationTimer_->setSingleShot(true);
  calculationTimer_->setInterval(80);
  connect(calculationTimer_, &QTimer::timeout, this,
          [this] { startCalculation(); });
  refresh();
}

void ScenarioEditorWindow::refresh() {
  rebuildSelectors();
  rebuildTable();
  rebuildTimeline();
  scheduleCalculation();
}

std::optional<ScenarioId> ScenarioEditorWindow::activeScenario() const {
  return scenario_;
}
std::optional<ProfileId> ScenarioEditorWindow::activeProfile() const {
  return profile_;
}

void ScenarioEditorWindow::rebuildSelectors() {
  rebuilding_ = true;
  const QSignalBlocker scenarioBlocker(scenarioSelector_);
  const QSignalBlocker profileBlocker(profileSelector_);
  scenarioSelector_->clear();
  for (const auto &[id, value] : service_.project().scenarios) {
    scenarioSelector_->addItem(QString::fromStdString(value.name),
                               QString::fromStdString(id.value()));
    if (!scenario_)
      scenario_ = id;
  }
  if (scenario_ && !service_.project().scenarios.contains(*scenario_))
    scenario_.reset();
  if (scenario_) {
    const int index = scenarioSelector_->findData(
        QString::fromStdString(scenario_->value()));
    scenarioSelector_->setCurrentIndex(index);
  }
  profileSelector_->clear();
  profileSelector_->addItem("Sans profil", QString{});
  for (const auto &[id, value] : service_.project().profiles)
    profileSelector_->addItem(QString::fromStdString(value.name),
                              QString::fromStdString(id.value()));
  if (profile_ && !service_.project().profiles.contains(*profile_))
    profile_.reset();
  if (profile_)
    profileSelector_->setCurrentIndex(profileSelector_->findData(
        QString::fromStdString(profile_->value())));
  rebuilding_ = false;
}

void ScenarioEditorWindow::rebuildTable() {
  const QSignalBlocker marginBlocker(margin_);
  table_->setRowCount(0);
  const bool enabled = scenario_ && service_.project().scenarios.contains(*scenario_);
  renameButton_->setEnabled(enabled);
  deleteButton_->setEnabled(enabled);
  margin_->setEnabled(enabled);
  table_->setEnabled(enabled);
  if (!enabled) {
    result_->setText("Créez un scénario pour construire une chronologie.");
    return;
  }
  const auto &scenario = service_.project().scenarios.at(*scenario_);
  margin_->setValue(scenario.marginFactor);
  for (std::size_t index = 0; index < scenario.timeline.size(); ++index) {
    const int row = table_->rowCount();
    table_->insertRow(row);
    if (const auto *block = std::get_if<TimelineRepeatBlock>(&scenario.timeline[index])) {
      auto *label = new QTableWidgetItem(
          QString("Bloc répété — %1 segment(s)").arg(block->segments.size()));
      label->setFlags(label->flags() & ~Qt::ItemIsEditable);
      label->setBackground(QColor("#e8def8"));
      table_->setItem(row, 0, label);
      auto *repetitions = new QSpinBox(table_);
      repetitions->setRange(1, 1000000);
      repetitions->setPrefix("× ");
      repetitions->setValue(static_cast<int>(block->repetitions));
      table_->setCellWidget(row, 1, repetitions);
      const auto scenarioId = *scenario_;
      connect(repetitions, &QSpinBox::editingFinished, this,
              [this, scenarioId, index, repetitions] {
                const auto operation = service_.setScenarioRepeatCount(
                    scenarioId, index,
                    static_cast<std::size_t>(repetitions->value()));
                if (!operation.accepted)
                  QMessageBox::warning(this, "Scénarios",
                                       firstDiagnostic(operation));
                projectChanged();
              });
      continue;
    }
    const auto &segment = std::get<TimelineSegment>(scenario.timeline[index]);
    auto *mode = new QComboBox(table_);
    int current = 0;
    for (const auto &[modeId, value] : service_.project().modes) {
      mode->addItem(QString::fromStdString(value.name),
                    QString::fromStdString(modeId.value()));
      if (modeId == segment.mode)
        current = mode->count() - 1;
    }
    mode->setCurrentIndex(current);
    auto *duration = new QDoubleSpinBox(table_);
    duration->setRange(0.001, 1.0e12);
    duration->setDecimals(3);
    duration->setValue(segment.duration.value);
    table_->setCellWidget(row, 0, mode);
    table_->setCellWidget(row, 1, duration);
    const auto scenarioId = *scenario_;
    const auto update = [this, scenarioId, index, mode, duration] {
      const auto operation = service_.updateScenarioSegment(
          scenarioId, index,
          ModeId{mode->currentData().toString().toStdString()},
          {duration->value()});
      if (!operation.accepted)
        QMessageBox::warning(this, "Scénarios", firstDiagnostic(operation));
      QTimer::singleShot(0, this, [this] { projectChanged(); });
    };
    connect(mode, &QComboBox::currentIndexChanged, this,
            [update](int) { update(); });
    connect(duration, &QDoubleSpinBox::editingFinished, this, update);
  }
  const auto calculated = std::ranges::find_if(
      results_, [this](const auto &value) { return value.scenario == *scenario_; });
  if (calculated == results_.end())
    result_->setText("Calcul…");
  else
    result_->setText(QString("Énergie nominale : %1 J\nAvec marge : %2 J\nStatut : %3")
                         .arg(calculated->nominalEnergyJ, 0, 'g', 8)
                         .arg(calculated->marginEnergyJ, 0, 'g', 8)
                         .arg(statusName(calculated->status)));
}

void ScenarioEditorWindow::rebuildTimeline() {
  QScopedValueRollback rebuilding(rebuildingTimeline_, true);
  timelineScene_->clear();
  if (!scenario_ || !service_.project().scenarios.contains(*scenario_)) {
    auto *empty = timelineScene_->addText("Aucun scénario sélectionné");
    empty->setFlag(QGraphicsItem::ItemIgnoresTransformations);
    timelineScene_->setSceneRect(0, 0, 800, 90);
    return;
  }
  const auto expanded = expandedTimeline(service_.project().scenarios.at(*scenario_));
  const auto calculated = std::ranges::find_if(
      results_, [this](const auto &value) { return value.scenario == *scenario_; });
  const QFontMetricsF metrics(QApplication::font());
  const qreal blockHeight = std::ceil(4 * metrics.lineSpacing()) + 15;
  double x = 0;
  std::size_t index = 0;
  for (const auto &segment : expanded) {
    const auto mode = service_.project().modes.find(segment.mode);
    const QString modeName = mode == service_.project().modes.end()
                                 ? "Mode absent"
                                 : QString::fromStdString(mode->second.name);
    ScenarioSegmentResult value;
    value.mode = segment.mode;
    value.duration = segment.duration;
    value.analysis.status = AnalysisStatus::Incomplete;
    const bool hasResult = calculated != results_.end() && index < calculated->segments.size() &&
                           calculated->segments[index].mode == segment.mode &&
                           calculated->segments[index].duration.value == segment.duration.value;
    if (hasResult)
      value = calculated->segments[index];
    const double width = std::max(70.0, segment.duration.value * 4.0);
    const QColor fill = value.analysis.status == AnalysisStatus::Incomplete
                            ? QColor("#ef9a9a")
                        : value.analysis.status == AnalysisStatus::Warning
                            ? QColor("#ffe082")
                            : QColor("#b7cfea");
    const QString status = statusName(value.analysis.status);
    timelineScene_->addRect(x, 5, width, blockHeight,
                            cosmeticPen(Qt::darkBlue), QBrush(fill));
    const auto loss = hasResult ? QString("%1 W").arg(value.analysis.globalLoss.value, 0, 'g', 6)
                                : QStringLiteral("— W");
    const auto energy = hasResult ? QString("%1 J").arg(value.energyJ, 0, 'g', 6)
                                  : QStringLiteral("— J");
    const qreal scale = std::max(0.0001, timelineView_->transform().m11());
    const qreal pixelWidth = width * scale;
    const QString durationText =
        QStringLiteral("%1 s").arg(segment.duration.value, 0, 'g', 6);
    const QString display = timelineBlockText(
        modeName, durationText, status, loss, energy, pixelWidth, metrics);
    if (!display.isEmpty()) {
      auto *text = timelineScene_->addText(display);
      text->setFlag(QGraphicsItem::ItemIgnoresTransformations);
      text->setFont(QApplication::font());
      text->setPos(x + 4.0 / scale, 8);
      text->setAcceptedMouseButtons(Qt::NoButton);
    }
    x += width;
    ++index;
  }
  timelineScene_->setSceneRect(0, 0, std::max(x, 800.0), blockHeight + 20);
}

void ScenarioEditorWindow::scheduleCalculation() {
  ++calculationGeneration_;
  result_->setText(scenario_ ? "Calcul…" : result_->text());
  calculationTimer_->start();
}

void ScenarioEditorWindow::startCalculation() {
  const auto generation = calculationGeneration_;
  auto project = makeCalculationSnapshot(service_.project());
  const auto profile = profile_;
  auto *watcher = new QFutureWatcher<std::vector<ScenarioResult>>(this);
  connect(watcher, &QFutureWatcher<std::vector<ScenarioResult>>::finished, this,
          [this, watcher, generation] {
            auto values = watcher->result();
            watcher->deleteLater();
            if (generation != calculationGeneration_)
              return;
            results_ = std::move(values);
            rebuildTable();
            rebuildTimeline();
          });
  watcher->setFuture(QtConcurrent::run([project = std::move(project), profile] {
    return Calculator{}.calculateScenarios(project, profile);
  }));
}

void ScenarioEditorWindow::projectChanged() {
  changed_();
  refresh();
}

void ScenarioEditorWindow::selectScenario(int index) {
  if (rebuilding_)
    return;
  scenario_ = index < 0 ? std::nullopt
                        : std::optional<ScenarioId>{ScenarioId{
                              scenarioSelector_->itemData(index).toString().toStdString()}};
  rebuildTable();
  rebuildTimeline();
  scheduleCalculation();
  timelineView_->fitContent();
}

void ScenarioEditorWindow::selectProfile(int index) {
  if (rebuilding_)
    return;
  profile_ = index <= 0 ? std::nullopt
                        : std::optional<ProfileId>{ProfileId{
                              profileSelector_->itemData(index).toString().toStdString()}};
  scheduleCalculation();
}

void ScenarioEditorWindow::createScenario() {
  bool accepted = false;
  const auto name = QInputDialog::getText(this, "Nouveau scénario", "Nom",
                                          QLineEdit::Normal, "Nouveau scénario",
                                          &accepted);
  if (!accepted)
    return;
  const auto id = newId<ScenarioTag>();
  const auto operation = service_.createScenario(id, name.toStdString());
  if (!operation.accepted) {
    QMessageBox::warning(this, "Scénarios", firstDiagnostic(operation));
    return;
  }
  scenario_ = id;
  projectChanged();
}

void ScenarioEditorWindow::renameScenario() {
  if (!scenario_)
    return;
  bool accepted = false;
  const auto name = QInputDialog::getText(
      this, "Renommer le scénario", "Nom", QLineEdit::Normal,
      QString::fromStdString(service_.project().scenarios.at(*scenario_).name),
      &accepted);
  if (!accepted)
    return;
  const auto operation = service_.renameScenario(*scenario_, name.toStdString());
  if (!operation.accepted)
    QMessageBox::warning(this, "Scénarios", firstDiagnostic(operation));
  projectChanged();
}

void ScenarioEditorWindow::deleteScenario() {
  if (!scenario_ ||
      QMessageBox::question(this, "Supprimer le scénario",
                            "Supprimer ce scénario et sa chronologie ?") != QMessageBox::Yes)
    return;
  const auto operation = service_.deleteScenario(*scenario_);
  if (!operation.accepted)
    QMessageBox::warning(this, "Scénarios", firstDiagnostic(operation));
  else
    scenario_.reset();
  projectChanged();
}

void ScenarioEditorWindow::addSegment() {
  if (!scenario_ || service_.project().modes.empty()) {
    QMessageBox::information(this, "Scénarios",
                             "Créez au moins un mode avant d'ajouter un segment.");
    return;
  }
  QStringList names;
  std::vector<ModeId> ids;
  for (const auto &[id, mode] : service_.project().modes) {
    ids.push_back(id);
    names.push_back(QString::fromStdString(mode.name));
  }
  bool accepted = false;
  const auto name = QInputDialog::getItem(this, "Ajouter un segment", "Mode",
                                          names, 0, false, &accepted);
  if (!accepted)
    return;
  const double duration = QInputDialog::getDouble(
      this, "Ajouter un segment", "Durée (s)", 1.0, 0.001, 1.0e12, 3,
      &accepted);
  if (!accepted)
    return;
  const auto operation = service_.addScenarioSegment(
      *scenario_, ids[static_cast<std::size_t>(names.indexOf(name))], {duration});
  if (!operation.accepted)
    QMessageBox::warning(this, "Scénarios", firstDiagnostic(operation));
  projectChanged();
}

void ScenarioEditorWindow::removeSegment() {
  if (!scenario_ || table_->currentRow() < 0)
    return;
  const auto operation = service_.removeScenarioSegment(
      *scenario_, static_cast<std::size_t>(table_->currentRow()));
  if (!operation.accepted)
    QMessageBox::warning(this, "Scénarios", firstDiagnostic(operation));
  projectChanged();
}

void ScenarioEditorWindow::moveSegment(int offset) {
  if (!scenario_ || table_->currentRow() < 0)
    return;
  const int from = table_->currentRow(), to = from + offset;
  if (to < 0 || to >= table_->rowCount())
    return;
  const auto operation = service_.moveScenarioSegment(
      *scenario_, static_cast<std::size_t>(from), static_cast<std::size_t>(to));
  if (!operation.accepted)
    QMessageBox::warning(this, "Scénarios", firstDiagnostic(operation));
  projectChanged();
  table_->selectRow(to);
}

void ScenarioEditorWindow::createRepeatBlock() {
  if (!scenario_)
    return;
  auto rows = table_->selectionModel()->selectedRows();
  if (rows.empty())
    return;
  std::ranges::sort(rows, {}, [](const QModelIndex &index) { return index.row(); });
  const int first = rows.front().row(), last = rows.back().row();
  if (last - first + 1 != rows.size()) {
    QMessageBox::warning(this, "Scénarios", "Sélectionnez des segments consécutifs.");
    return;
  }
  const auto &timeline = service_.project().scenarios.at(*scenario_).timeline;
  for (int row = first; row <= last; ++row)
    if (!std::holds_alternative<TimelineSegment>(timeline[row])) {
      QMessageBox::warning(this, "Scénarios",
                           "Un bloc répété ne peut contenir un autre bloc répété.");
      return;
    }
  bool accepted = false;
  const int repetitions = QInputDialog::getInt(
      this, "Créer un bloc répété", "Nombre de répétitions", 2, 1, 1000000, 1,
      &accepted);
  if (!accepted)
    return;
  const auto operation = service_.createScenarioRepeatBlock(
      *scenario_, static_cast<std::size_t>(first),
      static_cast<std::size_t>(rows.size()), static_cast<std::size_t>(repetitions));
  if (!operation.accepted)
    QMessageBox::warning(this, "Scénarios", firstDiagnostic(operation));
  projectChanged();
}

void ScenarioEditorWindow::dissolveRepeatBlock() {
  if (!scenario_ || table_->currentRow() < 0)
    return;
  const auto operation = service_.dissolveScenarioRepeatBlock(
      *scenario_, static_cast<std::size_t>(table_->currentRow()));
  if (!operation.accepted)
    QMessageBox::warning(this, "Scénarios", firstDiagnostic(operation));
  projectChanged();
}

void ScenarioEditorWindow::restoreUiState() {
  QSettings settings;
  if (const auto geometry = settings.value("ui/layout/v1/scenarios/geometry").toByteArray();
      !geometry.isEmpty())
    restoreGeometry(geometry);
  ensureWindowOnAvailableScreen(this);
  if (const auto state = settings.value("ui/layout/v1/scenarios/splitter").toByteArray();
      !state.isEmpty())
    splitter_->restoreState(state);
  if (const auto header = settings.value("ui/layout/v1/scenarios/tableHeader").toByteArray();
      !header.isEmpty())
    table_->horizontalHeader()->restoreState(header);
}

void ScenarioEditorWindow::saveUiState() const {
  QSettings settings;
  settings.setValue("ui/layout/v1/scenarios/geometry", saveGeometry());
  settings.setValue("ui/layout/v1/scenarios/splitter", splitter_->saveState());
  settings.setValue("ui/layout/v1/scenarios/tableHeader",
                    table_->horizontalHeader()->saveState());
}

void ScenarioEditorWindow::resetUiState() {
  resize(980, 680);
  splitter_->setSizes({480, 180});
  table_->setColumnWidth(0, 460);
  table_->setColumnWidth(1, 210);
}

void ScenarioEditorWindow::closeEvent(QCloseEvent *event) {
  saveUiState();
  hide();
  event->ignore();
}

} // namespace pbt::presentation
