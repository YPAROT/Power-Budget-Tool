// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include <QtTest>

#include "application/project_service.h"

using namespace pbt::application;
using namespace pbt::domain;

class ApplicationTests : public QObject {
    Q_OBJECT

private slots:
    void editsComponentAndSupportsUndoRedo();
    void rejectsInvalidComponentEditAtomically();
    void createsModeFromDisplayedStateAndAddsNewComponentsOn();
    void editsModeStateWithUndoRedo();
    void deletesReferencedModeOnlyWhenForcedAndAtomically();
    void rejectsIncompleteModes();
    void editsAndDeletesConnectionWithUndo();
    void createsAndMovesDanglingConnections();
    void editsScenarioTimelineWithUndoRedo();
    void editsAnalysisProfileWithUndo();
    void editsAndSwitchesOffNestedContainers();
    void deletesComponentAndReferencesAtomically();
    void editsRailLabelAndPositionWithUndo();
    void createsParentFromComponentsAndContainers();
    void editsPowerEntityStyleWithUndo();
    void capturesAndDeletesDetailedSnapshots();
    void tracksModifiedStateAndSerial();
    void editsRepeatBlockAtomically();
    void editsCustomLawAtomically();
};

void ApplicationTests::editsCustomLawAtomically(){ProjectService service;auto component=makeCustomLawComponent("Custom",{5},"Pout / 0.9");auto id=component.id;QVERIFY(service.addComponent(component,{0,0}).accepted);auto edited=service.project().schematic.components().at(id);std::get<CustomLawComponentSpec>(edited.spec).expression="Pout / 0.8 + 0.1";QVERIFY(service.updateComponent(edited).accepted);QCOMPARE(std::get<CustomLawComponentSpec>(service.project().schematic.components().at(id).spec).expression,std::string("Pout / 0.8 + 0.1"));std::get<CustomLawComponentSpec>(edited.spec).expression="Pout + unknown";QVERIFY(!service.updateComponent(edited).accepted);QCOMPARE(std::get<CustomLawComponentSpec>(service.project().schematic.components().at(id).spec).expression,std::string("Pout / 0.8 + 0.1"));QVERIFY(service.undo());QCOMPARE(std::get<CustomLawComponentSpec>(service.project().schematic.components().at(id).spec).expression,std::string("Pout / 0.9"));}

void ApplicationTests::editsRepeatBlockAtomically(){ProjectService service;auto component=makeLoad("Load",{1});QVERIFY(service.addComponent(component,{0,0}).accepted);auto mode=newId<ModeTag>();QVERIFY(service.createMode(mode,"Mode").accepted);auto scenario=newId<ScenarioTag>();QVERIFY(service.createScenario(scenario,"Mission").accepted);QVERIFY(service.addScenarioSegment(scenario,mode,{2}).accepted);QVERIFY(service.addScenarioSegment(scenario,mode,{3}).accepted);QVERIFY(service.createScenarioRepeatBlock(scenario,0,2,4).accepted);const auto& block=std::get<TimelineRepeatBlock>(service.project().scenarios.at(scenario).timeline.front());QCOMPARE(block.segments.size(),size_t(2));QCOMPARE(block.repetitions,size_t(4));QVERIFY(!service.createScenarioRepeatBlock(scenario,0,1,2).accepted);QVERIFY(service.setScenarioRepeatCount(scenario,0,6).accepted);QCOMPARE(std::get<TimelineRepeatBlock>(service.project().scenarios.at(scenario).timeline.front()).repetitions,size_t(6));QVERIFY(service.dissolveScenarioRepeatBlock(scenario,0).accepted);QCOMPARE(service.project().scenarios.at(scenario).timeline.size(),size_t(2));QVERIFY(service.undo());QVERIFY(std::holds_alternative<TimelineRepeatBlock>(service.project().scenarios.at(scenario).timeline.front()));QVERIFY(service.undo());QCOMPARE(std::get<TimelineRepeatBlock>(service.project().scenarios.at(scenario).timeline.front()).repetitions,size_t(4));QVERIFY(!service.deleteMode(mode).accepted);QVERIFY(service.deleteMode(mode,true).accepted);QVERIFY(!service.project().scenarios.contains(scenario));QVERIFY(service.undo());QVERIFY(service.project().scenarios.contains(scenario));QVERIFY(service.project().modes.contains(mode));}

void ApplicationTests::tracksModifiedStateAndSerial(){ProjectService service;QVERIFY(!service.isModified());const auto initial=service.changeSerial();QVERIFY(service.addComponent(makeLoad("L",{1}),{0,0}).accepted);QVERIFY(service.isModified());QVERIFY(service.changeSerial()>initial);const auto edited=service.changeSerial();service.markSaved();QVERIFY(!service.isModified());QVERIFY(service.undo());QVERIFY(service.isModified());QVERIFY(service.changeSerial()>edited);Project clean;service.replaceProject(clean);QVERIFY(!service.isModified());service.replaceProject(clean,true);QVERIFY(service.isModified());}

void ApplicationTests::capturesAndDeletesDetailedSnapshots(){ProjectService service;auto source=makeSource("S",{10}),load=makeLoad("L",{4});auto sourceId=source.id,loadId=load.id;QVERIFY(service.addComponent(source,{0,0}).accepted);QVERIFY(service.addComponent(load,{200,0}).accepted);QVERIFY(service.dropConnection(*source.output,*load.input,{200,0}).accepted);auto modeId=newId<ModeTag>();QVERIFY(service.createMode(modeId,"On").accepted);auto scenarioId=newId<ScenarioTag>();QVERIFY(service.createScenario(scenarioId,"Mission").accepted);QVERIFY(service.addScenarioSegment(scenarioId,modeId,{5}).accepted);auto snapshotId=newId<SnapshotTag>();QVERIFY(service.createSnapshot(snapshotId,"Baseline","2026-09-18T12:00:00Z","Reference").accepted);const auto& snapshot=service.project().snapshots.front();QCOMPARE(snapshot.nominal.totalSourcePower.value,4.0);QCOMPARE(snapshot.nominal.components.at(sourceId).output.value,4.0);QCOMPARE(snapshot.nominal.components.at(loadId).input.value,4.0);QCOMPARE(snapshot.scenarios.at(scenarioId).nominalEnergyJ,20.0);QVERIFY(service.deleteSnapshot(snapshotId).accepted);QVERIFY(service.project().snapshots.empty());QVERIFY(service.undo());QCOMPARE(service.project().snapshots.front().id,snapshotId);}

void ApplicationTests::editsPowerEntityStyleWithUndo(){ProjectService service;auto scenarioId=newId<ScenarioTag>();QVERIFY(service.createScenario(scenarioId,"Mission").accepted);PowerEntityKey key{PowerSeriesEntity::System,""};QVERIFY(service.setPowerEntityStyle(scenarioId,key,{true,{12,34,56}}).accepted);const auto& style=service.project().presentation.scenarioCharts.at(scenarioId).entities.at(key);QVERIFY(style.visible);QCOMPARE(style.color.red,12);QVERIFY(service.setPowerMetricVisible(scenarioId,PowerSeriesMetric::Input,true).accepted);QVERIFY(service.project().presentation.scenarioCharts.at(scenarioId).showInput);QVERIFY(service.undo());QVERIFY(!service.project().presentation.scenarioCharts.at(scenarioId).showInput);QVERIFY(!service.setPowerEntityStyle(scenarioId,key,{true,{-1,0,0}}).accepted);}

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

void ApplicationTests::createsModeFromDisplayedStateAndAddsNewComponentsOn() {
    ProjectService service;
    auto first = makeLoad("First", {1.0});
    first.enabled = false;
    const auto firstId = first.id;
    QVERIFY(service.addComponent(first, {0, 0}).accepted);
    const auto nominalMode = newId<ModeTag>();
    QVERIFY(service.createMode(nominalMode, "Nominal").accepted);
    QCOMPARE(service.project().modes.at(nominalMode).states.at(firstId), false);

    QVERIFY(service.setComponentEnabled(firstId, true, nominalMode).accepted);
    const auto copiedMode = newId<ModeTag>();
    QVERIFY(service.createMode(copiedMode, "Copied", nominalMode).accepted);
    QCOMPARE(service.project().modes.at(copiedMode).states.at(firstId), true);

    auto second = makeLoad("Second", {2.0});
    const auto secondId = second.id;
    QVERIFY(service.addComponent(second, {20, 0}).accepted);
    QCOMPARE(service.project().modes.at(nominalMode).states.at(secondId), true);
    QCOMPARE(service.project().modes.at(copiedMode).states.at(secondId), true);
}

void ApplicationTests::editsModeStateWithUndoRedo() {
    ProjectService service;
    auto load = makeLoad("Load", {1.0});
    const auto componentId = load.id;
    QVERIFY(service.addComponent(load, {0, 0}).accepted);
    const auto modeId = newId<ModeTag>();
    QVERIFY(service.createMode(modeId, "Off mode").accepted);
    QVERIFY(service.setComponentEnabled(componentId, false, modeId).accepted);
    QCOMPARE(service.project().modes.at(modeId).states.at(componentId), false);
    QCOMPARE(service.project().schematic.components().at(componentId).enabled, true);
    QVERIFY(service.undo());
    QCOMPARE(service.project().modes.at(modeId).states.at(componentId), true);
    QVERIFY(service.redo());
    QCOMPARE(service.project().modes.at(modeId).states.at(componentId), false);
}

void ApplicationTests::deletesReferencedModeOnlyWhenForcedAndAtomically() {
    ProjectService service;
    auto load = makeLoad("Load", {1.0});
    QVERIFY(service.addComponent(load, {0, 0}).accepted);
    const auto modeId = newId<ModeTag>();
    QVERIFY(service.createMode(modeId, "Referenced").accepted);
    const auto scenarioId = newId<ScenarioTag>();
    service.bootstrapProject().scenarios[scenarioId] =
        {scenarioId, "Mission", 1.0, {{modeId, {10.0}}}};

    const auto refused = service.deleteMode(modeId, false);
    QVERIFY(!refused.accepted);
    QVERIFY(service.project().modes.contains(modeId));
    QVERIFY(service.project().scenarios.contains(scenarioId));

    QVERIFY(service.deleteMode(modeId, true).accepted);
    QVERIFY(!service.project().modes.contains(modeId));
    QVERIFY(!service.project().scenarios.contains(scenarioId));
    QVERIFY(service.undo());
    QVERIFY(service.project().modes.contains(modeId));
    QVERIFY(service.project().scenarios.contains(scenarioId));
}

void ApplicationTests::rejectsIncompleteModes() {
    Project project;
    auto load = makeLoad("Load", {1.0});
    QVERIFY(project.schematic.addComponent(load).accepted);
    const auto modeId = newId<ModeTag>();
    project.modes[modeId] = {modeId, "Incomplete", {}};
    QVERIFY(!validateModes(project).accepted);
    QCOMPARE(Calculator{}.calculate(project, modeId).status, AnalysisStatus::Incomplete);

    project.modes.at(modeId).states[load.id] = true;
    project.modes.at(modeId).states[newId<ComponentTag>()] = true;
    QVERIFY(!validateModes(project).accepted);
}

void ApplicationTests::editsAndDeletesConnectionWithUndo() {
    ProjectService service;
    auto source = makeSource("Source", {12.0});
    auto load = makeLoad("Load", {3.0});
    const auto sourceOutput = *source.output;
    const auto loadInput = *load.input;
    QVERIFY(service.addComponent(source, {0, 0}).accepted);
    QVERIFY(service.addComponent(load, {200, 0}).accepted);
    auto net = makeNet("12 V");
    const auto netId = net.id;
    QVERIFY(service.addConnection(net, sourceOutput, loadInput).accepted);
    auto connectionId=service.project().schematic.nets().at(netId).connections.front().id;QVERIFY(service.setConnectionWaypoints(connectionId, {{50, 20}, {150, 20}}).accepted);
    QCOMPARE(service.project().presentation.connections.at(connectionId).waypoints.size(), size_t(2));

    QVERIFY(service.deleteConnection(connectionId).accepted);
    QVERIFY(!service.project().schematic.nets().contains(netId));
    QVERIFY(!service.project().presentation.connections.contains(connectionId));
    QVERIFY(service.undo());
    QVERIFY(service.project().schematic.nets().contains(netId));
    QCOMPARE(service.project().presentation.connections.at(connectionId).waypoints.size(), size_t(2));
}

void ApplicationTests::createsAndMovesDanglingConnections(){ProjectService service;auto source=makeSource("S",{12}),a=makeLoad("A",{1}),b=makeLoad("B",{2});auto so=*source.output,ai=*a.input,bi=*b.input;QVERIFY(service.addComponent(source,{0,0}).accepted);QVERIFY(service.addComponent(a,{200,0}).accepted);QVERIFY(service.addComponent(b,{200,100}).accepted);QVERIFY(service.dropConnection(so,ai,{200,0}).accepted);QVERIFY(service.dropConnection(so,std::nullopt,{120,80}).accepted);auto netId=service.project().schematic.nets().begin()->first;auto connectionId=service.project().schematic.nets().begin()->second.connections.back().id;QVERIFY(!service.project().schematic.nets().at(netId).connections.back().endpointB);QCOMPARE(service.analyze().status,AnalysisStatus::Incomplete);QVERIFY(service.dropEndpoint(connectionId,1,bi,{200,100}).accepted);QCOMPARE(service.project().schematic.nets().at(netId).connections.back().endpointB,bi);QVERIFY(service.dropEndpoint(connectionId,0,std::nullopt,{20,20}).accepted);QVERIFY(!service.project().schematic.nets().at(netId).connections.back().endpointA);QVERIFY(service.dropEndpoint(connectionId,0,so,{0,0}).accepted);QCOMPARE(service.project().schematic.nets().at(netId).connections.back().endpointA,source.output);QVERIFY(service.undo());QVERIFY(!service.project().schematic.nets().at(netId).connections.back().endpointA);}

void ApplicationTests::editsScenarioTimelineWithUndoRedo(){ProjectService service;auto load=makeLoad("Load",{1});QVERIFY(service.addComponent(load,{0,0}).accepted);auto standby=newId<ModeTag>(),measure=newId<ModeTag>();QVERIFY(service.createMode(standby,"Standby").accepted);QVERIFY(service.createMode(measure,"Measure").accepted);auto scenario=newId<ScenarioTag>();QVERIFY(service.createScenario(scenario,"Mission",1.2).accepted);QVERIFY(service.addScenarioSegment(scenario,standby,{30}).accepted);QVERIFY(service.addScenarioSegment(scenario,measure,{10}).accepted);QVERIFY(service.renameMode(standby,"Standby renamed").accepted);QCOMPARE(std::get<TimelineSegment>(service.project().scenarios.at(scenario).timeline.front()).mode,standby);QVERIFY(validateScenarios(service.project()).accepted);QVERIFY(service.moveScenarioSegment(scenario,1,0).accepted);QCOMPARE(std::get<TimelineSegment>(service.project().scenarios.at(scenario).timeline.front()).mode,measure);QVERIFY(service.updateScenarioSegment(scenario,0,measure,{12}).accepted);QCOMPARE(std::get<TimelineSegment>(service.project().scenarios.at(scenario).timeline.front()).duration.value,12.0);QVERIFY(!service.setScenarioMargin(scenario,0.9).accepted);QCOMPARE(service.project().scenarios.at(scenario).marginFactor,1.2);QVERIFY(!service.addScenarioSegment(scenario,newId<ModeTag>(),{1}).accepted);QVERIFY(service.removeScenarioSegment(scenario,1).accepted);QCOMPARE(service.project().scenarios.at(scenario).timeline.size(),size_t(1));QVERIFY(service.undo());QCOMPARE(service.project().scenarios.at(scenario).timeline.size(),size_t(2));QVERIFY(service.redo());QCOMPARE(service.project().scenarios.at(scenario).timeline.size(),size_t(1));}

void ApplicationTests::editsAnalysisProfileWithUndo(){ProjectService service;auto source=makeSource("Source",{12});auto sourceId=source.id;QVERIFY(service.addComponent(source,{0,0}).accepted);auto profileId=newId<ProfileTag>();QVERIFY(service.createProfile(profileId,"Nominal").accepted);auto profile=service.project().profiles.at(profileId);profile.sourcePowerMax[sourceId]={10};profile.globalLossMax=PowerW{5};QVERIFY(service.updateProfile(profile).accepted);QCOMPARE(service.project().profiles.at(profileId).sourcePowerMax.at(sourceId).value,10.0);profile.sourcePowerMax[sourceId]={-1};QVERIFY(!service.updateProfile(profile).accepted);QCOMPARE(service.project().profiles.at(profileId).sourcePowerMax.at(sourceId).value,10.0);QVERIFY(service.deleteProfile(profileId).accepted);QVERIFY(!service.project().profiles.contains(profileId));QVERIFY(service.undo());QVERIFY(service.project().profiles.contains(profileId));}

void ApplicationTests::editsAndSwitchesOffNestedContainers(){ProjectService service;auto first=makeLoad("A",{1}),second=makeLoad("B",{2});auto firstId=first.id,secondId=second.id;QVERIFY(service.addComponent(first,{0,0}).accepted);QVERIFY(service.addComponent(second,{100,0}).accepted);Container child{newId<ContainerTag>(),"Child",{}, {firstId}};auto childId=child.id;QVERIFY(service.createContainer(child).accepted);Container parent{newId<ContainerTag>(),"Parent",{}, {secondId}};auto parentId=parent.id;QVERIFY(service.createContainer(parent).accepted);child.parent=parentId;QVERIFY(service.updateContainer(child,10).accepted);QVERIFY(service.setContainerEnabled(parentId,false).accepted);QVERIFY(!service.project().schematic.components().at(firstId).enabled);QVERIFY(!service.project().schematic.components().at(secondId).enabled);QVERIFY(service.undo());QVERIFY(service.project().schematic.components().at(firstId).enabled);QVERIFY(service.project().schematic.components().at(secondId).enabled);auto modeId=newId<ModeTag>();QVERIFY(service.createMode(modeId,"Mode").accepted);QVERIFY(service.setContainerEnabled(parentId,false,modeId).accepted);QVERIFY(!service.project().modes.at(modeId).states.at(firstId));QVERIFY(!service.project().modes.at(modeId).states.at(secondId));parent.components={firstId};QVERIFY(service.updateContainer(parent,0).accepted);QVERIFY(service.project().schematic.containers().at(childId).components.empty());}

void ApplicationTests::deletesComponentAndReferencesAtomically(){ProjectService service;auto source=makeSource("Source",{12}),load=makeLoad("Load",{3});auto sourceId=source.id,loadId=load.id;QVERIFY(service.addComponent(source,{0,0}).accepted);QVERIFY(service.addComponent(load,{200,0}).accepted);QVERIFY(service.dropConnection(*source.output,*load.input,{200,0}).accepted);auto connectionId=service.project().schematic.nets().begin()->second.connections.front().id;QVERIFY(service.setConnectionWaypoints(connectionId,{{50,20}}).accepted);auto modeId=newId<ModeTag>();QVERIFY(service.createMode(modeId,"Mode").accepted);Container container{newId<ContainerTag>(),"Box",{}, {loadId}};auto containerId=container.id;QVERIFY(service.createContainer(container).accepted);auto profileId=newId<ProfileTag>();QVERIFY(service.createProfile(profileId,"Limits").accepted);auto profile=service.project().profiles.at(profileId);profile.componentLossMax[loadId]={2};QVERIFY(service.updateProfile(profile).accepted);QVERIFY(service.deleteComponent(loadId).accepted);QVERIFY(!service.project().schematic.components().contains(loadId));QVERIFY(service.project().schematic.nets().empty());QVERIFY(!service.project().presentation.connections.contains(connectionId));QVERIFY(!service.project().modes.at(modeId).states.contains(loadId));QVERIFY(service.project().schematic.containers().at(containerId).components.empty());QVERIFY(!service.project().profiles.at(profileId).componentLossMax.contains(loadId));QVERIFY(service.undo());QVERIFY(service.project().schematic.components().contains(loadId));QVERIFY(!service.project().schematic.nets().empty());QVERIFY(service.project().presentation.connections.contains(connectionId));QVERIFY(service.project().modes.at(modeId).states.contains(loadId));}

void ApplicationTests::editsRailLabelAndPositionWithUndo(){ProjectService service;auto source=makeSource("S",{12}),load=makeLoad("L",{6});QVERIFY(service.addComponent(source,{0,0}).accepted);QVERIFY(service.addComponent(load,{200,0}).accepted);QVERIFY(service.dropConnection(*source.output,*load.input,{200,0}).accepted);const auto railId=service.project().schematic.nets().begin()->first;QCOMPARE(service.project().schematic.nets().at(railId).name,std::string("12V"));QVERIFY(service.project().schematic.nets().at(railId).automaticName);QVERIFY(service.renameRail(railId,"12 V avionique").accepted);QCOMPARE(service.project().schematic.nets().at(railId).name,std::string("12 V avionique"));QVERIFY(!service.project().schematic.nets().at(railId).automaticName);QVERIFY(service.setRailLabelPosition(railId,{42,84}).accepted);QCOMPARE(service.project().presentation.rails.at(railId).labelPosition->x,42.0);QVERIFY(service.undo());QVERIFY(!service.project().presentation.rails.contains(railId));QVERIFY(service.undo());QCOMPARE(service.project().schematic.nets().at(railId).name,std::string("12V"));QVERIFY(service.redo());QCOMPARE(service.project().schematic.nets().at(railId).name,std::string("12 V avionique"));}
void ApplicationTests::createsParentFromComponentsAndContainers(){ProjectService service;auto first=makeLoad("A",{1}),second=makeLoad("B",{2});auto firstId=first.id,secondId=second.id;QVERIFY(service.addComponent(first,{0,0}).accepted);QVERIFY(service.addComponent(second,{100,0}).accepted);Container child{newId<ContainerTag>(),"Child",{}, {firstId}};auto childId=child.id;QVERIFY(service.createContainer(child).accepted);Container parent{newId<ContainerTag>(),"Parent",{}, {secondId}};auto parentId=parent.id;QVERIFY(service.createContainer(parent,{childId}).accepted);QCOMPARE(service.project().schematic.containers().at(childId).parent,std::optional<ContainerId>{parentId});QCOMPARE(service.project().schematic.containers().at(parentId).components.front(),secondId);QVERIFY(service.undo());QVERIFY(!service.project().schematic.containers().contains(parentId));QVERIFY(!service.project().schematic.containers().at(childId).parent);QVERIFY(service.redo());QCOMPARE(service.project().schematic.containers().at(childId).parent,std::optional<ContainerId>{parentId});}

QTEST_APPLESS_MAIN(ApplicationTests)
#include "application_tests.moc"
