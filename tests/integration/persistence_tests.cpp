// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include <QtTest>
#include <QFile>
#include <QTemporaryDir>
#include "persistence/json_project_store.h"
#include "persistence/xlsx_exporter.h"
#include "domain/calculator.h"
using namespace pbt::domain;using namespace pbt::persistence;
class PersistenceTests : public QObject {
    Q_OBJECT
private slots:
    void roundTrip();
    void rejectsFutureMajor();
    void autosaveLifecycle();
    void rejectsIncompleteMode();
    void rejectsFormerMajor();
    void exportsNativeXlsx();
};
static Project sample(){
    Project p;
    p.name="Mission";
    auto source=makeSource("Bus",{28}),load=makeLoad("Payload",{12});
    auto n=makeNet("");
    auto so=*source.output,li=*load.input;
    auto converter=makeDcDcConverter("DC/DC",{5},{{{0},{0.8}},{{10},{0.9}}});
    auto custom=makeCustomLawComponent("Custom",{-5},"Pout / 0.75 + 0.1");
    p.schematic.addComponent(source);p.schematic.addComponent(load);p.schematic.addComponent(converter);p.schematic.addComponent(custom);p.schematic.addNet(n);
    auto connectionId=newId<ConnectionTag>();p.schematic.addConnection(n.id,{connectionId,so,li});
    OperatingMode m{newId<ModeTag>(),"On",{{source.id,true},{load.id,true},{converter.id,true},{custom.id,true}}};
    p.modes[m.id]=m;
    const auto scenarioId=newId<ScenarioTag>();
    OperationalScenario scenario{scenarioId,"Ops",1.2};
    scenario.timeline.push_back(TimelineRepeatBlock{{{m.id,{10}}},3});
    p.scenarios.emplace(scenarioId,std::move(scenario));
    AnalysisProfile profile{newId<ProfileTag>(),"Flight"};
    profile.sourceCurrentMax[source.id]={2.5};
    profile.sourcePowerMax[source.id]={50};
    profile.componentLossMax[load.id]={15};
    profile.globalLossMax=PowerW{20};
    p.profiles[profile.id]=profile;
    AnalysisSnapshot snapshot{newId<SnapshotTag>(),"Baseline","2026-09-16T10:00:00Z","Reference",profile.id};snapshot.nominal=Calculator{}.calculate(p,std::nullopt,profile.id);for(auto result:Calculator{}.calculateScenarios(p,profile.id))snapshot.scenarios[result.scenario]=std::move(result);p.snapshots.push_back(std::move(snapshot));
    p.presentation.components[source.id]={Point{12.5,42}};
    p.presentation.components[load.id]={Point{220,42}};
    p.presentation.connections[connectionId].waypoints={{100,20},{150,20}};
    p.presentation.rails[n.id].labelPosition=Point{125,12};
    p.presentation.scenarioCharts[scenarioId].entities[{PowerSeriesEntity::System,""}]={true,{17,34,51}};p.presentation.scenarioCharts[scenarioId].entities[{PowerSeriesEntity::Connection,connectionId.value()}]={true,{80,90,100}};p.presentation.scenarioCharts[scenarioId].showInput=true;
    Container container{newId<ContainerTag>(),"Payload box",{}, {load.id}};p.schematic.addContainer(container);p.presentation.containers[container.id]={{0,0},12};
    return p;
}
void PersistenceTests::roundTrip(){
    QTemporaryDir d;auto path=d.filePath("x.pbt.json");auto p=sample();QString error;
    QVERIFY2(JsonProjectStore::save(p,path,&error),qPrintable(error));
    auto r=JsonProjectStore::load(path);QVERIFY2(r.project.has_value(),qPrintable(r.error));
    const auto& loaded=*r.project;
    QCOMPARE(loaded.name,std::string("Mission"));
    QCOMPARE(loaded.schematic.components().size(),size_t(4));
    QCOMPARE(loaded.schematic.nets().size(),size_t(1));
    QCOMPARE(loaded.modes.size(),size_t(1));
    QCOMPARE(loaded.scenarios.size(),size_t(1));
    QCOMPARE(loaded.profiles.size(),size_t(1));
    QCOMPARE(loaded.snapshots.size(),size_t(1));
    QCOMPARE(loaded.snapshots.front().comment,std::string("Reference"));
    QCOMPARE(loaded.snapshots.front().nominal.totalSourcePower.value,12.0);
    QCOMPARE(loaded.snapshots.front().scenarios.begin()->second.nominalEnergyJ,360.0);
    const auto& repeat=std::get<TimelineRepeatBlock>(loaded.scenarios.begin()->second.timeline.front());QCOMPARE(repeat.repetitions,size_t(3));QCOMPARE(repeat.segments.front().duration.value,10.0);
    QCOMPARE(loaded.profiles.begin()->second.globalLossMax->value,20.0);
    QCOMPARE(loaded.presentation.components.size(),size_t(2));
    QCOMPARE(loaded.schematic.containers().size(),size_t(1));
    QCOMPARE(loaded.presentation.containers.begin()->second.extraMargin,12.0);
    bool hasSourcePosition=false,hasLoadPosition=false;
    for(const auto& [id,layout]:loaded.presentation.components){
        Q_UNUSED(id);
        hasSourcePosition=hasSourcePosition||layout.position.x==12.5;
        hasLoadPosition=hasLoadPosition||layout.position.x==220.0;
    }
    QVERIFY(hasSourcePosition);
    QVERIFY(hasLoadPosition);
    QCOMPARE(loaded.presentation.connections.begin()->second.waypoints.size(),size_t(2));
    QCOMPARE(loaded.schematic.nets().begin()->second.name,std::string("28V"));
    QVERIFY(loaded.schematic.nets().begin()->second.automaticName);
    QCOMPARE(loaded.presentation.rails.begin()->second.labelPosition->x,125.0);
    const auto& layout=loaded.presentation.scenarioCharts.at(loaded.scenarios.begin()->first);QCOMPARE(layout.entities.size(),size_t(2));QVERIFY(layout.entities.at({PowerSeriesEntity::System,""}).visible);QCOMPARE(layout.entities.at({PowerSeriesEntity::System,""}).color.green,34);QCOMPARE(layout.entities.at({PowerSeriesEntity::Connection,loaded.schematic.nets().begin()->second.connections.front().id.value()}).color.blue,100);QVERIFY(layout.showInput);QVERIFY(layout.showLoss);
    bool foundDcDc=false;for(const auto&[id,component]:loaded.schematic.components()){Q_UNUSED(id);if(const auto* spec=std::get_if<DcDcConverterSpec>(&component.spec)){foundDcDc=true;QCOMPARE(spec->curve.size(),size_t(2));QCOMPARE(spec->curve.back().efficiency.value,0.9);}}QVERIFY(foundDcDc);
    bool foundCustom=false;for(const auto&[id,component]:loaded.schematic.components()){Q_UNUSED(id);if(const auto* spec=std::get_if<CustomLawComponentSpec>(&component.spec)){foundCustom=true;QCOMPARE(spec->outputVoltage.value,-5.0);QCOMPARE(spec->expression,std::string("Pout / 0.75 + 0.1"));}}QVERIFY(foundCustom);
}
void PersistenceTests::rejectsFutureMajor(){QTemporaryDir d;auto path=d.filePath("future.pbt.json");QFile f(path);QVERIFY(f.open(QIODevice::WriteOnly));f.write(R"({"formatVersion":{"major":99,"minor":0}})");f.close();auto r=JsonProjectStore::load(path);QVERIFY(!r.project);QVERIFY(!r.error.isEmpty());}
void PersistenceTests::autosaveLifecycle(){QTemporaryDir d;auto path=d.filePath("x.pbt.json");QString e;QVERIFY(JsonProjectStore::saveAutosave(sample(),path,&e));QVERIFY(JsonProjectStore::hasAutosave(path));QVERIFY(JsonProjectStore::discardAutosave(path));QVERIFY(!JsonProjectStore::hasAutosave(path));}
void PersistenceTests::rejectsIncompleteMode(){QTemporaryDir d;auto path=d.filePath("incomplete.pbt.json");auto p=sample();p.modes.begin()->second.states.clear();QString error;QVERIFY(JsonProjectStore::save(p,path,&error));auto r=JsonProjectStore::load(path);QVERIFY(!r.project);QVERIFY(!r.error.isEmpty());}
void PersistenceTests::rejectsFormerMajor(){for(int major:{1,2,3}){QTemporaryDir d;auto path=d.filePath(QString("old-%1.pbt.json").arg(major));QFile f(path);QVERIFY(f.open(QIODevice::WriteOnly));f.write(QString(R"({"formatVersion":{"major":%1,"minor":0}})").arg(major).toUtf8());f.close();QVERIFY(!JsonProjectStore::load(path).project);}}
void PersistenceTests::exportsNativeXlsx(){QTemporaryDir d;const auto path=d.filePath("analysis.xlsx");QString error;XlsxSheet summary{"Résumé",{{QString("Projet"),QString("Mission")},{QString("Énergie"),12.5}}};XlsxSheet data{"Données",{{QString("Début (s)"),QString("Puissance (W)")},{0.0,4.4444}}};QVERIFY2(XlsxExporter::save(path,{summary,data},&error),qPrintable(error));QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));const auto bytes=file.readAll();QVERIFY(bytes.startsWith("PK\x03\x04"));QVERIFY(bytes.contains("xl/worksheets/sheet1.xml"));QVERIFY(bytes.contains("Mission"));QVERIFY(bytes.contains("4.4444"));QVERIFY(bytes.contains(QString("Données").toUtf8()));}
QTEST_APPLESS_MAIN(PersistenceTests)
#include "persistence_tests.moc"
