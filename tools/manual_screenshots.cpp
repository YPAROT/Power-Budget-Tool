// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "application/project_service.h"
#include "presentation/main_window.h"
#include "presentation/navigable_graphics_view.h"
#include "persistence/project_bundle.h"
#include "presentation/power_analysis_window.h"
#include "presentation/scenario_editor_window.h"

#include <QApplication>
#include <QDir>
#include <QFont>
#include <QSettings>
#include <QMenu>
#include <QTemporaryDir>
#include <QTimer>


using namespace pbt::application;
using namespace pbt::domain;
using namespace pbt::presentation;

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  if (app.platformName() == "offscreen")
    app.setFont(QFont("Segoe UI", 9));
  QCoreApplication::setOrganizationName("PowerBudgetToolDocs");
  QCoreApplication::setApplicationName("ManualScreenshots");
  qputenv("PBT_SKIP_STARTUP_RECOVERY", "1");
  if (argc != 2)
    return 2;
  const QString output = QString::fromLocal8Bit(argv[1]);
  QDir{}.mkpath(output);

  ProjectService service;
  service.bootstrapProject().name = "Exemple de mission";
  auto source = makeSource("Plateforme 28 V", {28});
  auto converter =
      makeDcDcConverter("Alimentation 5 V", {5}, {{{0}, {0.9}}});
  auto load = makeLoad("Calculateur", {8});
  const auto sourceOutput = *source.output;
  const auto converterInput = *converter.input;
  const auto converterOutput = *converter.output;
  const auto loadInput = *load.input;
  service.addComponent(source, {40, 80});
  service.addComponent(converter, {340, 80});
  service.addComponent(load, {640, 80});
  service.dropConnection(sourceOutput, converterInput, {300, 80});
  service.dropConnection(converterOutput, loadInput, {600, 80});
  const auto nominal = newId<ModeTag>();
  const auto standby = newId<ModeTag>();
  service.createMode(nominal, "Nominal");
  service.createMode(standby, "Veille", nominal);
  service.setComponentEnabled(load.id, false, standby);
  const auto scenario = newId<ScenarioTag>();
  service.createScenario(scenario, "Cycle opérationnel", 1.1);
  service.addScenarioSegment(scenario, standby, {30});
  service.addScenarioSegment(scenario, nominal, {120});
  service.addScenarioSegment(scenario, standby, {20});
  const auto profile = newId<ProfileTag>();
  service.createProfile(profile, "Qualification");

  QTemporaryDir example;
  if (!example.isValid())
    return 3;
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, example.path());
  const auto projectFile = example.filePath("mission.pbt");
  QString error;
  if (!pbt::persistence::ProjectBundle::save(service.project(), {}, projectFile, &error))
    return 4;
  QSettings{}.setValue("recentProjects", QStringList{projectFile});
  MainWindow mainWindow;
  mainWindow.resize(1280, 760);
  mainWindow.show();
  auto *recent = mainWindow.findChild<QMenu *>("recentFilesMenu");
  if (!recent || recent->actions().isEmpty())
    return 5;
  recent->actions().front()->trigger();

  ScenarioEditorWindow scenarios(service, [] {}, [](auto, auto) {}, [] {}, [] {});
  scenarios.resize(1050, 720);
  scenarios.refresh();
  scenarios.show();
  PowerAnalysisWindow analysis(service);
  analysis.resize(1180, 740);
  analysis.refresh(scenario, profile);
  analysis.show();

  QTimer::singleShot(1200, &app, [&] {
    if (auto *view = mainWindow.findChild<NavigableGraphicsView *>("schematicView"))
      view->fitContent();
    mainWindow.grab().save(output + "/manual-main.png");
    scenarios.grab().save(output + "/manual-scenarios.png");
    analysis.grab().save(output + "/manual-analysis.png");
    app.quit();
  });
  return app.exec();
}
