#include <QtTest>

#include "application/project_service.h"

using namespace pbt::application;
using namespace pbt::domain;

class ApplicationTests : public QObject {
    Q_OBJECT

private slots:
    void editsComponentAndSupportsUndoRedo();
    void rejectsInvalidComponentEditAtomically();
};

void ApplicationTests::editsComponentAndSupportsUndoRedo() {
    ProjectService service;
    auto load = makeLoad("Payload", {10.0});
    const auto id = load.id;
    QVERIFY(service.bootstrapProject().schematic.addComponent(load).accepted);

    load.name = "Payload nominal";
    std::get<ConstantPowerLoadSpec>(load.spec).requestedPower = {15.0};
    QVERIFY(service.updateComponent(load).accepted);
    QCOMPARE(service.project().schematic.components().at(id).name, std::string("Payload nominal"));
    QCOMPARE(std::get<ConstantPowerLoadSpec>(service.project().schematic.components().at(id).spec)
                 .requestedPower.value,
             15.0);

    QVERIFY(service.undo());
    QCOMPARE(service.project().schematic.components().at(id).name, std::string("Payload"));
    QVERIFY(service.redo());
    QCOMPARE(service.project().schematic.components().at(id).name, std::string("Payload nominal"));
}

void ApplicationTests::rejectsInvalidComponentEditAtomically() {
    ProjectService service;
    auto source = makeSource("Main bus", {28.0});
    const auto id = source.id;
    QVERIFY(service.bootstrapProject().schematic.addComponent(source).accepted);

    std::get<SourceSpec>(source.spec).outputVoltage = {0.0};
    const auto result = service.updateComponent(source);
    QVERIFY(!result.accepted);
    QCOMPARE(service.project().schematic.components().at(id).name, std::string("Main bus"));
    QCOMPARE(std::get<SourceSpec>(service.project().schematic.components().at(id).spec)
                 .outputVoltage.value,
             28.0);
    QVERIFY(!service.undo());
}

QTEST_APPLESS_MAIN(ApplicationTests)
#include "application_tests.moc"
