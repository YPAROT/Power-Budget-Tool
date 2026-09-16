#include <QtTest>
#include <QFile>
#include <QTemporaryDir>
#include "persistence/json_project_store.h"
using namespace pbt::domain;using namespace pbt::persistence;
class PersistenceTests : public QObject {
    Q_OBJECT
private slots:
    void roundTrip();
    void rejectsFutureMajor();
    void autosaveLifecycle();
};
static Project sample(){Project p;p.name="Mission";auto source=makeSource("Bus",{28}),load=makeLoad("Payload",{12});auto n=makeNet("28V");auto so=*source.output,li=*load.input;p.schematic.addComponent(source);p.schematic.addComponent(load);p.schematic.addNet(n);p.schematic.connectProducer(n.id,so);p.schematic.connectConsumer(n.id,li);OperatingMode m{newId<ModeTag>(),"On",{{source.id,true},{load.id,true}}};p.modes[m.id]=m;p.scenarios.emplace(newId<ScenarioTag>(),OperationalScenario{newId<ScenarioTag>(),"Ops",1.2,{{m.id,{10}}}});return p;}
void PersistenceTests::roundTrip(){QTemporaryDir d;auto path=d.filePath("x.pbt.json");auto p=sample();QString error;QVERIFY2(JsonProjectStore::save(p,path,&error),qPrintable(error));auto r=JsonProjectStore::load(path);QVERIFY2(r.project.has_value(),qPrintable(r.error));QCOMPARE(r.project->name,std::string("Mission"));QCOMPARE(r.project->schematic.components().size(),size_t(2));QCOMPARE(r.project->schematic.nets().size(),size_t(1));QCOMPARE(r.project->modes.size(),size_t(1));}
void PersistenceTests::rejectsFutureMajor(){QTemporaryDir d;auto path=d.filePath("future.pbt.json");QFile f(path);QVERIFY(f.open(QIODevice::WriteOnly));f.write(R"({"formatVersion":{"major":99,"minor":0}})");f.close();auto r=JsonProjectStore::load(path);QVERIFY(!r.project);QVERIFY(!r.error.isEmpty());}
void PersistenceTests::autosaveLifecycle(){QTemporaryDir d;auto path=d.filePath("x.pbt.json");QString e;QVERIFY(JsonProjectStore::saveAutosave(sample(),path,&e));QVERIFY(JsonProjectStore::hasAutosave(path));QVERIFY(JsonProjectStore::discardAutosave(path));QVERIFY(!JsonProjectStore::hasAutosave(path));}
QTEST_APPLESS_MAIN(PersistenceTests)
#include "persistence_tests.moc"
