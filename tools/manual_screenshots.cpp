// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "application/project_service.h"
#include "presentation/main_window.h"
#include "presentation/power_analysis_window.h"
#include "presentation/scenario_editor_window.h"

#include <QApplication>
#include <QDir>
#include <QSettings>
#include <QTimer>

#include <cstdlib>

using namespace pbt::application;
using namespace pbt::domain;
using namespace pbt::presentation;

int main(int argc, char **argv) {
  QApplication app(argc, argv);
  QCoreApplication::setOrganizationName("PowerBudgetToolDocs");
  QCoreApplication::setApplicationName("ManualScreenshots");
  QSettings{}.clear();
  qputenv("PBT_SKIP_STARTUP_RECOVERY", "1");
  if (argc != 2)
    return 2;
  const QString output = QString::fromLocal8Bit(argv[1]);
  QDir{}.mkpath(output);

  MainWindow mainWindow;
  mainWindow.resize(1280, 760);
  mainWindow.show();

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

  ScenarioEditorWindow scenarios(service, [] {}, [](auto, auto) {}, [] {}, [] {});
  scenarios.resize(1050, 720);
  scenarios.refresh();
  scenarios.show();
  PowerAnalysisWindow analysis(service);
  analysis.resize(1180, 740);
  analysis.refresh(scenario, profile);
  analysis.show();

  QTimer::singleShot(1200, &app, [&] {
    mainWindow.grab().save(output + "/manual-main.png");
    scenarios.grab().save(output + "/manual-scenarios.png");
    analysis.grab().save(output + "/manual-analysis.png");
    std::_Exit(0);
  });
  return app.exec();
}
