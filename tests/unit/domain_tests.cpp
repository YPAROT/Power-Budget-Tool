// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include <QtTest>
#include "domain/calculator.h"
#include "domain/display_labels.h"
using namespace pbt::domain;
class DomainTests : public QObject {
    Q_OBJECT
private slots:
    void directLoad();
    void linearPositive();
    void linearNegative();
    void linearRejectsPolarity();
    void parallelLoads();
    void scenarioEnergy();
    void profileWarning();
    void containerAggregates();
    void connectionDirectionComesFromPorts();
    void rejectsInvalidScenario();
    void rejectsInvalidProfile();
    void rejectsContainerCycle();
    void hierarchicalBlocksAggregateAndRejectNestedBoards();
    void removesComponentConnectionsAndEmptyRails();
    void reportsAggregatedRailPowerAndCurrent();
    void repeatedModesRemainIndependentBetweenScenarios();
    void dcDcSinglePointAndInterpolation();
    void unpoweredBranchIsValidAndDetailedInScenario();
    void scenarioKeepsFullMultiSourceAnalysis();
    void structuredViolationsIdentifyOnlyExceededLimits();
    void automaticRailLabelsAreStableAndUnique();
    void reportsPowerPerConnectionAndReadableLabels();
    void reportsDanglingAndUnpoweredConnections();
    void repeatBlockExpandsDeterministically();
    void customLawIsSafeAndDeterministic();
    void hierarchicalPortsPropagateAcrossSeveralLevels();
    void sharedSupplyKeepsBlockInputsSeparate();
    void attributesOnlyExclusiveNoConnectSupplyPaths();
};

void DomainTests::attributesOnlyExclusiveNoConnectSupplyPaths() {
    Project project;
    HierarchicalBlock parent{newId<BlockTag>(), "Parent"};
    HierarchicalBlock child{newId<BlockTag>(), "Enfant", parent.id};
    const auto source = makeSource("Source", {12});
    auto independent = makeSource("Source indépendante", {12});
    const auto direct = makeLoad("Charge directe NC", {2});
    const auto converter = makeLinearConverter("Convertisseur NC", {5});
    const auto downstream = makeLoad("Charge aval NC", {3});
    const auto normal = makeLoad("Charge alimentée", {4});
    for (const auto& component : {source, independent, direct, converter, downstream, normal})
        QVERIFY(project.schematic.addComponent(component).accepted);
    parent.components = {direct.id};
    child.components = {converter.id, downstream.id, normal.id};

    auto mainRail = makeNet("Externe");
    auto parentSupply = makeNet("Entrée ordinaire");
    parentSupply.scope = parent.id;
    auto childSupply = makeNet("Alimentation normale");
    childSupply.scope = child.id;
    auto parentNc = makeNet("Entrée de réserve");
    parentNc.scope = parent.id;
    auto childNc = makeNet("Reprise NC");
    childNc.scope = child.id;
    auto converted = makeNet("Sortie convertisseur");
    converted.scope = child.id;
    for (const auto& rail : {mainRail, parentSupply, childSupply, parentNc, childNc, converted})
        QVERIFY(project.schematic.addNet(rail).accepted);

    const BlockPort parentIn{newId<BlockPortTag>(), "VIN", PortDirection::Input, parentSupply.id};
    const BlockPort childIn{newId<BlockPortTag>(), "VIN", PortDirection::Input, childSupply.id};
    const BlockPort parentReserve{newId<BlockPortTag>(), "Réserve", PortDirection::Input,
                                  parentNc.id, false, true};
    const BlockPort childReserve{newId<BlockPortTag>(), "Réserve", PortDirection::Input, childNc.id};
    parent.ports = {parentIn, parentReserve};
    child.ports = {childIn, childReserve};
    project.blocks.emplace(parent.id, parent);
    project.blocks.emplace(child.id, child);

    const auto add = [&](const RailId& rail, std::optional<PortId> portA,
                         std::optional<PortId> portB, std::optional<BlockPortId> blockA,
                         std::optional<BlockPortId> blockB) {
        return project.schematic.addConnection(rail, {newId<ConnectionTag>(), portA, portB, blockA, blockB});
    };
    QVERIFY(add(mainRail.id, source.output, {}, {}, parentIn.id).accepted);
    QVERIFY(add(parentSupply.id, {}, {}, parentIn.id, childIn.id).accepted);
    QVERIFY(add(childSupply.id, {}, normal.input, childIn.id, {}).accepted);
    QVERIFY(add(parentNc.id, {}, direct.input, parentReserve.id, {}).accepted);
    QVERIFY(add(parentNc.id, {}, {}, parentReserve.id, childReserve.id).accepted);
    QVERIFY(add(childNc.id, {}, converter.input, childReserve.id, {}).accepted);
    QVERIFY(add(converted.id, converter.output, downstream.input, {}, {}).accepted);
    QVERIFY(validateBlocks(project).accepted);

    auto result = Calculator{}.calculate(project);
    QCOMPARE(result.totalSourcePower.value, 4.0);
    QCOMPARE(result.components.at(normal.id).state, EntityState::Powered);
    for (const auto& id : {direct.id, converter.id, downstream.id}) {
        QCOMPARE(result.components.at(id).state, EntityState::Unpowered);
        QVERIFY(result.components.at(id).unpoweredByNoConnect);
    }
    QCOMPARE(result.blocks.at(parent.id).poweredComponents, std::size_t(1));
    QCOMPARE(result.blocks.at(parent.id).totalComponents, std::size_t(4));
    QCOMPARE(result.blocks.at(parent.id).noConnectComponents, std::size_t(3));
    QCOMPARE(result.blocks.at(child.id).noConnectComponents, std::size_t(2));
    QCOMPARE(result.blocks.at(parent.id).state, EntityState::Powered);
    QCOMPARE(result.blocks.at(child.id).state, EntityState::Powered);

    auto mode = OperatingMode{newId<ModeTag>(), "Source coupée"};
    for (const auto& [id, component] : project.schematic.components())
        mode.states[id] = id != source.id;
    project.modes.emplace(mode.id, mode);
    result = Calculator{}.calculate(project, mode.id);
    QCOMPARE(result.components.at(normal.id).state, EntityState::Unpowered);
    QVERIFY(!result.components.at(normal.id).unpoweredByNoConnect);
    QCOMPARE(result.blocks.at(parent.id).noConnectComponents, std::size_t(3));
    QCOMPARE(result.blocks.at(parent.id).state, EntityState::Unpowered);

    independent.enabled = false;
    QVERIFY(project.schematic.updateComponent(independent).accepted);
    const auto extra = makeLoad("Autre charge du rail partagé", {1});
    QVERIFY(project.schematic.addComponent(extra).accepted);
    project.blocks.at(parent.id).components.push_back(independent.id);
    project.blocks.at(parent.id).components.push_back(extra.id);
    QVERIFY(add(parentNc.id, independent.output, extra.input, {}, {}).accepted);
    result = Calculator{}.calculate(project);
    for (const auto& id : {direct.id, converter.id, downstream.id}) {
        QCOMPARE(result.components.at(id).state, EntityState::Unpowered);
        QVERIFY(!result.components.at(id).unpoweredByNoConnect);
    }
    QCOMPARE(result.blocks.at(parent.id).noConnectComponents, std::size_t(0));
    QCOMPARE(result.blocks.at(parent.id).poweredComponents, std::size_t(1));
    QVERIFY(result.blocks.at(parent.id).state != EntityState::Powered);
}

void DomainTests::sharedSupplyKeepsBlockInputsSeparate() {
    Project project;
    const auto source = makeSource("Source", {12});
    QVERIFY(project.schematic.addComponent(source).accepted);
    auto shared = makeNet("Alimentation");
    QVERIFY(project.schematic.addNet(shared).accepted);
    std::vector<BlockId> consumers;
    for (const double demand : {3., 7.}) {
        const auto load = makeLoad("Charge", {demand});
        QVERIFY(project.schematic.addComponent(load).accepted);
        HierarchicalBlock block{newId<BlockTag>(), "Bloc"};
        auto local = makeNet("Entrée");
        local.scope = block.id;
        QVERIFY(project.schematic.addNet(local).accepted);
        const BlockPort port{newId<BlockPortTag>(), "VIN", PortDirection::Input, local.id};
        block.components.push_back(load.id);
        block.ports.push_back(port);
        consumers.push_back(block.id);
        project.blocks.emplace(block.id, block);
        Connection feed{newId<ConnectionTag>()};
        feed.endpointA = source.output;
        feed.blockEndpointB = port.id;
        QVERIFY(project.schematic.addConnection(shared.id, feed).accepted);
        Connection branch{newId<ConnectionTag>()};
        branch.blockEndpointA = port.id;
        branch.endpointB = load.input;
        QVERIFY(project.schematic.addConnection(local.id, branch).accepted);
    }
    const auto result = Calculator{}.calculate(project);
    QCOMPARE(result.totalSourcePower.value, 10.);
    QCOMPARE(result.blocks.at(consumers.at(0)).input.value, 3.);
    QCOMPARE(result.blocks.at(consumers.at(1)).input.value, 7.);
    QCOMPARE(result.ports.at(*source.output).power.value, 10.);
    QCOMPARE(result.ports.at(*source.output).current.value, 10. / 12.);
    for (const auto blockId : consumers) {
        const auto& block = project.blocks.at(blockId);
        const auto& load = project.schematic.components().at(block.components.front());
        const auto power = result.blocks.at(blockId).input.value;
        QCOMPARE(result.ports.at(*load.input).power.value, power);
        QCOMPARE(result.blockPorts.at(block.ports.front().id).power.value, power);
        QCOMPARE(result.blockPorts.at(block.ports.front().id).current.value, power / 12.);
    }

    // Reverse the topology: the producer is now inside a block, with two
    // external branches and one local load that stays on the internal rail.
    HierarchicalBlock supply{newId<BlockTag>(), "Alimentation"};
    auto local = makeNet("Production");
    local.scope = supply.id;
    supply.components.push_back(source.id);
    const BlockPort output{newId<BlockPortTag>(), "VOUT", PortDirection::Output, local.id};
    supply.ports.push_back(output);
    project.blocks.emplace(supply.id, supply);
    QVERIFY(project.schematic.addNet(local).accepted);
    const auto localLoad = makeLoad("Charge locale", {2});
    QVERIFY(project.schematic.addComponent(localLoad).accepted);
    project.blocks.at(supply.id).components.push_back(localLoad.id);
    const auto previousFeeds = project.schematic.nets().at(shared.id).connections;
    for (const auto& feed : previousFeeds)
        QVERIFY(project.schematic.removeConnection(shared.id, feed.id).accepted);
    Connection producer{newId<ConnectionTag>()};
    producer.endpointA = source.output;
    producer.blockEndpointB = output.id;
    QVERIFY(project.schematic.addConnection(local.id, producer).accepted);
    QVERIFY(project.schematic.addConnection(local.id,
        {newId<ConnectionTag>(), source.output, localLoad.input}).accepted);
    for (auto feed : previousFeeds) {
        feed.endpointA.reset();
        feed.blockEndpointA = output.id;
        QVERIFY(project.schematic.addConnection(shared.id, feed).accepted);
    }
    const auto exported = Calculator{}.calculate(project);
    QCOMPARE(exported.ports.at(*source.output).power.value, 12.);
    QCOMPARE(exported.blockPorts.at(output.id).power.value, 10.);
    QCOMPARE(exported.blockPorts.at(output.id).current.value, 10. / 12.);
}
static void join(Project& p,const NetId& rail,const PortId& a,const PortId& b){QVERIFY(p.schematic.addConnection(rail,{newId<ConnectionTag>(),a,b}).accepted);}
static Project chain(Component converter,VoltageV sourceVoltage,PowerW loadPower){Project p;p.name="test";auto source=makeSource("source",sourceVoltage);auto load=makeLoad("load",loadPower);auto n1=makeNet("input"),n2=makeNet("output");auto so=*source.output,ci=*converter.input,co=*converter.output,li=*load.input;p.schematic.addComponent(source);p.schematic.addComponent(converter);p.schematic.addComponent(load);p.schematic.addNet(n1);p.schematic.addNet(n2);join(p,n1.id,so,ci);join(p,n2.id,li,co);return p;}
void DomainTests::directLoad(){Project p;auto s=makeSource("S",{28}),l=makeLoad("L",{10});auto n=makeNet("28V");auto sid=s.id;auto lid=l.id;auto so=*s.output;auto li=*l.input;p.schematic.addComponent(s);p.schematic.addComponent(l);p.schematic.addNet(n);join(p,n.id,li,so);auto r=Calculator{}.calculate(p);QCOMPARE(r.status,AnalysisStatus::Valid);QCOMPARE(r.totalSourcePower.value,10.0);QCOMPARE(r.components[lid].input.value,10.0);QCOMPARE(r.components[sid].current.value,10.0/28.0);}
void DomainTests::linearPositive(){auto c=makeLinearConverter("LDO",{5});auto id=c.id;auto p=chain(c,{12},{10});auto r=Calculator{}.calculate(p);QCOMPARE(r.components[id].input.value,24.0);QCOMPARE(r.components[id].loss.value,14.0);}
void DomainTests::linearNegative(){auto c=makeLinearConverter("LDO-",{-5});auto id=c.id;auto p=chain(c,{-12},{10});auto r=Calculator{}.calculate(p);QCOMPARE(r.components[id].input.value,24.0);QCOMPARE(r.components[id].loss.value,14.0);}
void DomainTests::linearRejectsPolarity(){auto c=makeLinearConverter("bad",{-5});auto p=chain(c,{12},{10});auto r=Calculator{}.calculate(p);QCOMPARE(r.status,AnalysisStatus::Incomplete);}
void DomainTests::parallelLoads(){Project p;auto s=makeSource("S",{10}),a=makeLoad("A",{3}),b=makeLoad("B",{7});auto n=makeNet("rail");auto so=*s.output,ai=*a.input,bi=*b.input;p.schematic.addComponent(s);p.schematic.addComponent(a);p.schematic.addComponent(b);p.schematic.addNet(n);join(p,n.id,so,ai);join(p,n.id,bi,so);QCOMPARE(Calculator{}.calculate(p).totalSourcePower.value,10.0);}
void DomainTests::scenarioEnergy(){Project p;auto s=makeSource("S",{5}),l=makeLoad("L",{2});auto n=makeNet("r");auto so=*s.output,li=*l.input;p.schematic.addComponent(s);p.schematic.addComponent(l);p.schematic.addNet(n);join(p,n.id,so,li);OperatingMode m{newId<ModeTag>(),"veille",{{s.id,true},{l.id,true}}};p.modes[m.id]=m;OperationalScenario sc{newId<ScenarioTag>(),"mission",1.2,{{m.id,{30}}}};p.scenarios[sc.id]=sc;auto r=Calculator{}.calculateScenarios(p);QCOMPARE(r[0].nominalEnergyJ,60.0);QCOMPARE(r[0].marginEnergyJ,72.0);}
void DomainTests::profileWarning(){Project p;auto s=makeSource("S",{5}),l=makeLoad("L",{10});auto n=makeNet("r");auto so=*s.output,li=*l.input;p.schematic.addComponent(s);p.schematic.addComponent(l);p.schematic.addNet(n);join(p,n.id,li,so);AnalysisProfile f;f.id=newId<ProfileTag>();f.sourcePowerMax[s.id]={5};p.profiles[f.id]=f;QCOMPARE(Calculator{}.calculate(p,{},f.id).status,AnalysisStatus::Warning);}
void DomainTests::containerAggregates(){auto cv=makeLinearConverter("LDO",{5});auto cvId=cv.id;auto p=chain(cv,{12},{10});ComponentId loadId;for(auto&[id,c]:p.schematic.components())if(std::holds_alternative<ConstantPowerLoadSpec>(c.spec))loadId=id;Container box{newId<ContainerTag>(),"Payload",{}, {cvId,loadId}};auto boxId=box.id;QVERIFY(p.schematic.addContainer(box).accepted);auto r=Calculator{}.calculate(p);QCOMPARE(r.containers[boxId].input.value,24.0);QCOMPARE(r.containers[boxId].output.value,0.0);QCOMPARE(r.containers[boxId].loss.value,24.0);AnalysisProfile profile{newId<ProfileTag>(),"Limits"};profile.containerLossMax[boxId]={20};auto profileId=profile.id;p.profiles[profileId]=profile;QCOMPARE(Calculator{}.calculate(p,std::nullopt,profileId).status,AnalysisStatus::Warning);}
void DomainTests::connectionDirectionComesFromPorts(){Project p;auto source=makeSource("S",{12}),first=makeLoad("A",{2}),second=makeLoad("B",{3});auto rail=makeNet("12 V");p.schematic.addComponent(source);p.schematic.addComponent(first);p.schematic.addComponent(second);p.schematic.addNet(rail);QVERIFY(p.schematic.addConnection(rail.id,{newId<ConnectionTag>(),first.input,source.output}).accepted);QVERIFY(p.schematic.addConnection(rail.id,{newId<ConnectionTag>(),source.output,second.input}).accepted);QCOMPARE(Calculator{}.calculate(p).totalSourcePower.value,5.0);auto otherRail=makeNet("other");p.schematic.addNet(otherRail);QVERIFY(!p.schematic.addConnection(otherRail.id,{newId<ConnectionTag>(),source.output,first.input}).accepted);}
void DomainTests::rejectsInvalidScenario(){Project p;auto scenarioId=newId<ScenarioTag>();p.scenarios[scenarioId]={scenarioId,"Invalid",0.5,{{newId<ModeTag>(),{0}}}};QVERIFY(!validateScenarios(p).accepted);auto results=Calculator{}.calculateScenarios(p);QCOMPARE(results.size(),size_t(1));QCOMPARE(results.front().status,AnalysisStatus::Incomplete);QCOMPARE(results.front().nominalEnergyJ,0.0);}
void DomainTests::rejectsInvalidProfile(){Project p;auto profileId=newId<ProfileTag>();AnalysisProfile profile{profileId,"Invalid"};profile.globalLossMax=PowerW{-1};p.profiles[profileId]=profile;QVERIFY(!validateProfiles(p).accepted);QCOMPARE(Calculator{}.calculate(p,std::nullopt,profileId).status,AnalysisStatus::Incomplete);}
void DomainTests::rejectsContainerCycle(){Project p;auto first=Container{newId<ContainerTag>(),"First"},second=Container{newId<ContainerTag>(),"Second"};auto firstId=first.id,secondId=second.id;QVERIFY(p.schematic.addContainer(first).accepted);second.parent=firstId;QVERIFY(p.schematic.addContainer(second).accepted);first.parent=secondId;QVERIFY(!p.schematic.updateContainer(first).accepted);}
void DomainTests::hierarchicalBlocksAggregateAndRejectNestedBoards(){auto converter=makeDcDcConverter("Converter",{5},{{{0},{0.8}}});const auto converterId=converter.id;auto p=chain(converter,{12},{8});ComponentId loadId;for(const auto&[id,c]:p.schematic.components())if(std::holds_alternative<ConstantPowerLoadSpec>(c.spec))loadId=id;HierarchicalBlock parent{newId<BlockTag>(),"Board"};parent.components={converterId};HierarchicalBlock child{newId<BlockTag>(),"Payload",parent.id};child.components={loadId};p.blocks[parent.id]=parent;p.blocks[child.id]=child;QVERIFY(validateBlocks(p).accepted);const auto result=Calculator{}.calculate(p);QCOMPARE(result.blocks.at(child.id).loss.value,8.0);QCOMPARE(result.blocks.at(parent.id).loss.value,10.0);QCOMPARE(result.blocks.at(parent.id).input.value,10.0);parent.board=BoardAttachment{};child.board=BoardAttachment{};p.blocks[parent.id]=parent;p.blocks[child.id]=child;QVERIFY(!validateBlocks(p).accepted);}
void DomainTests::removesComponentConnectionsAndEmptyRails(){Project p;auto source=makeSource("S",{12}),load=makeLoad("L",{2});auto sourceId=source.id,loadId=load.id;auto rail=makeNet("rail");p.schematic.addComponent(source);p.schematic.addComponent(load);p.schematic.addNet(rail);join(p,rail.id,*source.output,*load.input);Container container{newId<ContainerTag>(),"Box",{}, {loadId}};auto containerId=container.id;p.schematic.addContainer(container);QVERIFY(p.schematic.removeComponent(loadId).accepted);QVERIFY(!p.schematic.components().contains(loadId));QVERIFY(p.schematic.nets().empty());QVERIFY(p.schematic.containers().at(containerId).components.empty());QVERIFY(!p.schematic.removeComponent(loadId).accepted);QVERIFY(p.schematic.components().contains(sourceId));}
void DomainTests::reportsAggregatedRailPowerAndCurrent(){Project p;auto source=makeSource("S",{10}),a=makeLoad("A",{3}),b=makeLoad("B",{7});auto rail=makeNet("10 V");p.schematic.addComponent(source);p.schematic.addComponent(a);p.schematic.addComponent(b);p.schematic.addNet(rail);join(p,rail.id,*source.output,*a.input);join(p,rail.id,*source.output,*b.input);const auto result=Calculator{}.calculate(p);QCOMPARE(result.rails.at(rail.id).power.value,10.0);QCOMPARE(result.rails.at(rail.id).current.value,1.0);QCOMPARE(result.rails.at(rail.id).voltage->value,10.0);}
void DomainTests::repeatedModesRemainIndependentBetweenScenarios(){Project p;auto source=makeSource("S",{5});auto load=makeLoad("L",{2});auto rail=makeNet("");p.schematic.addComponent(source);p.schematic.addComponent(load);p.schematic.addNet(rail);join(p,rail.id,*source.output,*load.input);OperatingMode mode{newId<ModeTag>(),"M",{{source.id,true},{load.id,true}}};p.modes[mode.id]=mode;auto first=newId<ScenarioTag>(),second=newId<ScenarioTag>();p.scenarios[first]={first,"A",1,{{mode.id,{2}},{mode.id,{3}}}};p.scenarios[second]={second,"B",1,{{mode.id,{7}}}};const auto results=Calculator{}.calculateScenarios(p);for(const auto& result:results){if(result.scenario==first)QCOMPARE(result.nominalEnergyJ,10.0);if(result.scenario==second)QCOMPARE(result.nominalEnergyJ,14.0);}}
void DomainTests::dcDcSinglePointAndInterpolation(){auto fixed=makeDcDcConverter("D",{5},{{{0},{0.8}}});auto fixedId=fixed.id;auto fixedProject=chain(fixed,{12},{8});QCOMPARE(Calculator{}.calculate(fixedProject).components.at(fixedId).input.value,10.0);auto curve=makeDcDcConverter("C",{5},{{{0},{0.5}},{{10},{1.0}}});auto curveId=curve.id;auto curveProject=chain(curve,{12},{5});QCOMPARE(Calculator{}.calculate(curveProject).components.at(curveId).input.value,5.0/0.75);auto invalid=makeDcDcConverter("Bad",{5},{{{1},{0.9}},{{1},{0.8}}});Project p;QVERIFY(!p.schematic.addComponent(invalid).accepted);}
void DomainTests::unpoweredBranchIsValidAndDetailedInScenario(){Project p;auto source=makeSource("S",{5});auto load=makeLoad("L",{2});auto sourceId=source.id,loadId=load.id;auto rail=makeNet("");p.schematic.addComponent(source);p.schematic.addComponent(load);p.schematic.addNet(rail);join(p,rail.id,*source.output,*load.input);OperatingMode mode{newId<ModeTag>(),"Off",{{sourceId,false},{loadId,true}}};p.modes[mode.id]=mode;OperationalScenario scenario{newId<ScenarioTag>(),"S",1,{{mode.id,{4}}}};p.scenarios[scenario.id]=scenario;const auto analysis=Calculator{}.calculate(p,mode.id);QCOMPARE(analysis.status,AnalysisStatus::Valid);QCOMPARE(analysis.components.at(sourceId).state,EntityState::Off);QCOMPARE(analysis.components.at(loadId).state,EntityState::Unpowered);QCOMPARE(analysis.totalSourcePower.value,0.0);QVERIFY(analysis.diagnostics.empty());const auto result=Calculator{}.calculateScenarios(p).front();QCOMPARE(result.status,AnalysisStatus::Valid);QCOMPARE(result.segments.size(),size_t(1));QCOMPARE(result.segments.front().analysis.globalLoss.value,0.0);QCOMPARE(result.segments.front().energyJ,0.0);}
void DomainTests::scenarioKeepsFullMultiSourceAnalysis(){Project p;auto s1=makeSource("S1",{5}),s2=makeSource("S2",{12}),l1=makeLoad("L1",{2}),l2=makeLoad("L2",{3});auto s1Id=s1.id,s2Id=s2.id;auto r1=makeNet("5 V"),r2=makeNet("12 V");p.schematic.addComponent(s1);p.schematic.addComponent(s2);p.schematic.addComponent(l1);p.schematic.addComponent(l2);p.schematic.addNet(r1);p.schematic.addNet(r2);join(p,r1.id,*s1.output,*l1.input);join(p,r2.id,*s2.output,*l2.input);OperatingMode mode{newId<ModeTag>(),"On",{{s1.id,true},{s2.id,true},{l1.id,true},{l2.id,true}}};p.modes[mode.id]=mode;OperationalScenario scenario{newId<ScenarioTag>(),"Mission",1,{{mode.id,{4}}}};p.scenarios[scenario.id]=scenario;const auto result=Calculator{}.calculateScenarios(p).front();QCOMPARE(result.segments.front().analysis.components.at(s1Id).output.value,2.0);QCOMPARE(result.segments.front().analysis.components.at(s2Id).output.value,3.0);QCOMPARE(result.segments.front().analysis.totalSourcePower.value,5.0);QCOMPARE(result.nominalEnergyJ,20.0);}
void DomainTests::structuredViolationsIdentifyOnlyExceededLimits(){auto converter=makeDcDcConverter("Flyback",{5},{{{0},{0.9}}});auto converterId=converter.id;auto p=chain(converter,{12},{4});Container box{newId<ContainerTag>(),"Box",{}, {converterId}};p.schematic.addContainer(box);HierarchicalBlock block{newId<BlockTag>(),"Board"};block.containers={box.id};p.blocks[block.id]=block;AnalysisProfile profile{newId<ProfileTag>(),"Limits"};profile.globalLossMax=PowerW{5};profile.containerLossMax[box.id]={0.4};profile.blockLossMax[block.id]={0.4};auto profileId=profile.id;p.profiles[profileId]=profile;const auto result=Calculator{}.calculate(p,std::nullopt,profileId);QCOMPARE(result.status,AnalysisStatus::Warning);QCOMPARE(result.limitViolations.size(),size_t(2));QCOMPARE(result.limitViolations.front().entity,LimitEntity::Container);QCOMPARE(result.limitViolations.front().metric,LimitMetric::ContainerLoss);QCOMPARE(result.limitViolations.front().entityId,box.id.value());QCOMPARE(result.limitViolations.front().limit,0.4);QCOMPARE(result.limitViolations.back().entity,LimitEntity::Block);QCOMPARE(result.limitViolations.back().metric,LimitMetric::BlockLoss);QCOMPARE(result.limitViolations.back().entityId,block.id.value());QCOMPARE(result.limitViolations.back().limit,0.4);}
void DomainTests::automaticRailLabelsAreStableAndUnique(){Project p;std::vector<Component> sources{makeSource("A",{12}),makeSource("B",{12}),makeSource("C",{12}),makeSource("D",{-3.3})};for(auto source:sources)QVERIFY(p.schematic.addComponent(source).accepted);std::vector<NetId> rails;for(const auto& source:sources){auto rail=makeNet("");rails.push_back(rail.id);QVERIFY(p.schematic.addNet(rail).accepted);QVERIFY(p.schematic.addConnection(rail.id,{newId<ConnectionTag>(),source.output,std::nullopt}).accepted);}QCOMPARE(p.schematic.nets().at(rails[0]).name,std::string("12V"));QCOMPARE(p.schematic.nets().at(rails[1]).name,std::string("12V-1"));QCOMPARE(p.schematic.nets().at(rails[2]).name,std::string("12V-2"));QCOMPARE(p.schematic.nets().at(rails[3]).name,std::string("-3.3V"));QVERIFY(p.schematic.renameNet(rails[0],"BUS").accepted);auto changed=sources[0];std::get<SourceSpec>(changed.spec).outputVoltage={5};QVERIFY(p.schematic.updateComponent(changed).accepted);QCOMPARE(p.schematic.nets().at(rails[0]).name,std::string("BUS"));QVERIFY(p.schematic.renameNet(rails[0],"").accepted);QCOMPARE(p.schematic.nets().at(rails[0]).name,std::string("5V"));QVERIFY(p.schematic.renameNet(rails[1],"5V").accepted);QCOMPARE(p.schematic.nets().at(rails[1]).name,std::string("5V-1"));}
void DomainTests::reportsPowerPerConnectionAndReadableLabels(){Project p;auto source=makeSource("Source principale",{10}),a=makeLoad("Charge A",{3}),b=makeLoad("Charge B",{7});auto rail=makeNet("");auto first=newId<ConnectionTag>(),second=newId<ConnectionTag>();p.schematic.addComponent(source);p.schematic.addComponent(a);p.schematic.addComponent(b);p.schematic.addNet(rail);QVERIFY(p.schematic.addConnection(rail.id,{first,source.output,a.input}).accepted);QVERIFY(p.schematic.addConnection(rail.id,{second,b.input,source.output}).accepted);const auto result=Calculator{}.calculate(p);QCOMPARE(result.connections.at(first).power.value,3.0);QCOMPARE(result.connections.at(second).power.value,7.0);QCOMPARE(result.connections.at(first).current.value,0.3);QCOMPARE(result.connections.at(first).voltage->value,10.0);QCOMPARE(result.connections.at(first).rail,rail.id);QCOMPARE(result.rails.at(rail.id).power.value,10.0);QCOMPARE(connectionDisplayName(p,first),std::string("10V — Source principale → Charge A"));QVERIFY(p.schematic.renameNet(rail.id,"BUS").accepted);QCOMPARE(connectionDisplayName(p,first),std::string("BUS — Source principale → Charge A"));}
void DomainTests::reportsDanglingAndUnpoweredConnections(){Project p;auto source=makeSource("S",{5}),load=makeLoad("L",{2});auto rail=makeNet("");auto complete=newId<ConnectionTag>(),dangling=newId<ConnectionTag>();auto sourceId=source.id,loadId=load.id;p.schematic.addComponent(source);p.schematic.addComponent(load);p.schematic.addNet(rail);p.schematic.addConnection(rail.id,{complete,source.output,load.input});p.schematic.addConnection(rail.id,{dangling,source.output,std::nullopt});OperatingMode mode{newId<ModeTag>(),"Off",{{sourceId,false},{loadId,true}}};p.modes[mode.id]=mode;const auto result=Calculator{}.calculate(p,mode.id);QCOMPARE(result.status,AnalysisStatus::Incomplete);QCOMPARE(result.connections.at(complete).state,EntityState::Unpowered);QCOMPARE(result.connections.at(complete).power.value,0.0);QCOMPARE(result.connections.at(dangling).state,EntityState::Error);QCOMPARE(result.connections.at(dangling).power.value,0.0);QVERIFY(std::ranges::any_of(result.diagnostics,[&](const auto& diagnostic){return diagnostic.entityId==dangling.value();}));}
void DomainTests::repeatBlockExpandsDeterministically(){Project p;auto source=makeSource("S",{5}),load=makeLoad("L",{2});auto rail=makeNet("");p.schematic.addComponent(source);p.schematic.addComponent(load);p.schematic.addNet(rail);join(p,rail.id,*source.output,*load.input);OperatingMode mode{newId<ModeTag>(),"On",{{source.id,true},{load.id,true}}};p.modes[mode.id]=mode;OperationalScenario scenario{newId<ScenarioTag>(),"Repeated",1};scenario.timeline.push_back(TimelineRepeatBlock{{{mode.id,{2}},{mode.id,{3}}},4});p.scenarios[scenario.id]=scenario;QVERIFY(validateScenarios(p).accepted);const auto expanded=expandedTimeline(scenario);QCOMPARE(expanded.size(),size_t(8));const auto result=Calculator{}.calculateScenarios(p).front();QCOMPARE(result.segments.size(),size_t(8));QCOMPARE(result.nominalEnergyJ,40.0);auto& repeat=std::get<TimelineRepeatBlock>(p.scenarios.at(scenario.id).timeline.front());repeat.repetitions=0;QVERIFY(!validateScenarios(p).accepted);repeat.repetitions=maxTimelineOccurrences+1;QVERIFY(!validateScenarios(p).accepted);}
void DomainTests::customLawIsSafeAndDeterministic(){auto custom=makeCustomLawComponent("Custom",{5},"Pout / 0.8 + 0.5");auto id=custom.id;auto project=chain(custom,{12},{8});const auto result=Calculator{}.calculate(project);QCOMPARE(result.status,AnalysisStatus::Valid);QCOMPARE(result.components.at(id).input.value,10.5);QCOMPARE(result.components.at(id).loss.value,2.5);Project invalid;QVERIFY(!invalid.schematic.addComponent(makeCustomLawComponent("Bad",{5},"Pout + unknown")).accepted);QVERIFY(!invalid.schematic.addComponent(makeCustomLawComponent("Overflow",{5},"1e999")).accepted);auto runtime=makeCustomLawComponent("Runtime",{5},"Pout - 1");auto runtimeProject=chain(runtime,{12},{8});QCOMPARE(Calculator{}.calculate(runtimeProject).status,AnalysisStatus::Incomplete);auto division=makeCustomLawComponent("Division",{5},"1 / (Pout - Pout)");auto divisionProject=chain(division,{12},{8});QCOMPARE(Calculator{}.calculate(divisionProject).status,AnalysisStatus::Incomplete);}
void DomainTests::hierarchicalPortsPropagateAcrossSeveralLevels(){Project p;auto source=makeSource("Source",{12}),load=makeLoad("Load",{5});QVERIFY(p.schematic.addComponent(source).accepted);QVERIFY(p.schematic.addComponent(load).accepted);HierarchicalBlock outer{newId<BlockTag>(),"Outer"},inner{newId<BlockTag>(),"Inner",outer.id};inner.components={load.id};auto root=makeNet("12V"),outerRail=makeNet("local-outer"),innerRail=makeNet("local-inner");outerRail.scope=outer.id;innerRail.scope=inner.id;QVERIFY(p.schematic.addNet(root).accepted);QVERIFY(p.schematic.addNet(outerRail).accepted);QVERIFY(p.schematic.addNet(innerRail).accepted);BlockPort outerPort{newId<BlockPortTag>(),"VIN",PortDirection::Input,outerRail.id},innerPort{newId<BlockPortTag>(),"VIN",PortDirection::Input,innerRail.id};outer.ports.push_back(outerPort);inner.ports.push_back(innerPort);p.blocks[outer.id]=outer;p.blocks[inner.id]=inner;Connection first{newId<ConnectionTag>()};first.endpointA=source.output;first.blockEndpointB=outerPort.id;QVERIFY(p.schematic.addConnection(root.id,first).accepted);Connection second{newId<ConnectionTag>()};second.blockEndpointA=outerPort.id;second.blockEndpointB=innerPort.id;QVERIFY(p.schematic.addConnection(outerRail.id,second).accepted);Connection third{newId<ConnectionTag>()};third.blockEndpointA=innerPort.id;third.endpointB=load.input;QVERIFY(p.schematic.addConnection(innerRail.id,third).accepted);Container box{newId<ContainerTag>(),"FPGA",{}, {load.id}};QVERIFY(p.schematic.addContainer(box).accepted);const auto result=Calculator{}.calculate(p);QCOMPARE(result.status,AnalysisStatus::Valid);QCOMPARE(result.components.at(load.id).state,EntityState::Powered);QCOMPARE(result.rails.at(innerRail.id).voltage->value,12.0);QCOMPARE(result.rails.at(innerRail.id).power.value,5.0);QCOMPARE(result.blocks.at(outer.id).input.value,5.0);QCOMPARE(result.blocks.at(inner.id).input.value,5.0);QCOMPARE(result.blockPorts.at(outerPort.id).power.value,5.0);QCOMPARE(result.blockPorts.at(innerPort.id).current.value,5.0/12.0);QCOMPARE(result.containers.at(box.id).input.value,5.0);QCOMPARE(result.containers.at(box.id).output.value,0.0);QCOMPARE(result.containers.at(box.id).loss.value,5.0);QCOMPARE(resolvedRailIdentity(p,innerRail.id),std::optional<std::string>{"12V"});}
QTEST_APPLESS_MAIN(DomainTests)
#include "domain_tests.moc"
