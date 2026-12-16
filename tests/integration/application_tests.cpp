// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include <QtTest>

#include "application/project_service.h"
#include "domain/display_labels.h"

using namespace pbt::application;
using namespace pbt::domain;

class ApplicationTests : public QObject {
    Q_OBJECT

private slots:
    void editsComponentAndSupportsUndoRedo();
    void duplicatesComponentWithDisconnectedPorts();
    void connectsDuplicatedBlockToParentInput();
    void publishesDanglingRailsFromChildPorts();
    void rejectsInvalidComponentEditAtomically();
    void createsModeFromDisplayedStateAndAddsNewComponentsOn();
    void editsModeStateWithUndoRedo();
    void deletesReferencedModeOnlyWhenForcedAndAtomically();
    void rejectsIncompleteModes();
    void editsAndDeletesConnectionWithUndo();
    void createsAndMovesDanglingConnections();
    void removingLastBlockPortEndpointIsUndoable();
    void editsScenarioTimelineWithUndoRedo();
    void editsAnalysisProfileWithUndo();
    void editsAndSwitchesOffNestedContainers();
    void deletesComponentAndReferencesAtomically();
    void editsRailLabelAndPositionWithUndo();
    void reusesRailThroughReferences();
    void reportsGroupedBlocksWithoutChangingHierarchy();
    void marksBlockPortFacesNoConnect();
    void copiesCurrentStateAndSavedModesExplicitly();
    void createsParentFromComponentsAndContainers();
    void editsPowerEntityStyleWithUndo();
    void capturesAndDeletesDetailedSnapshots();
    void tracksModifiedStateAndSerial();
    void editsRepeatBlockAtomically();
    void editsCustomLawAtomically();
    void addsComponentsToAndDissolvesBlocks();
    void deletesBlockWithOrWithoutItsContents();
    void deletesComponentsAndContainersFromDuplicatedBlock();
    void promotesContainerToBlockWithAutomaticPorts();
    void persistsAndCleansBlockPortPosition();
    void togglesNestedBlockMembersAtomically();
    void publishesAndConnectsScopedHierarchicalRail();
    void connectsSiblingBlockPortsInBothDirections();
    void editsConnectionsOnlyInsideTheirScope();
    void createsReliableBlockFromMixedSelection();
    void configuresAssociatesAndReimportsBoardAtomically();
    void associatesContainersExclusivelyAndMigratesPromotion();
    void updatesAggregateAssociationsAndRejectsNewOverlap();
    void createsContainerInCurrentBlockScope();
    void computesBoardThermalMapAndResidualDensity();
};

void ApplicationTests::deletesComponentsAndContainersFromDuplicatedBlock() {
    ProjectService service;
    const HierarchicalBlock block{newId<BlockTag>(), "Carte"};
    QVERIFY(service.createBlock(block).accepted);
    const auto source = makeSource("Source", {5});
    const auto load = makeLoad("Charge", {2});
    QVERIFY(service.addComponent(source, {0, 0}, block.id).accepted);
    QVERIFY(service.addComponent(load, {100, 0}, block.id).accepted);
    const Container container{newId<ContainerTag>(), "Alimentation", {}, {source.id, load.id}};
    QVERIFY(service.createContainer(container, {}, 10, block.id).accepted);
    QVERIFY(service.dropConnection(*source.output, std::nullopt, {200, 0}).accepted);
    const auto sourceRail = service.project().schematic.nets().begin()->first;
    QVERIFY(service.addBlockPort(block.id, sourceRail, PortDirection::Output, "VOUT").accepted);

    BlockId copy;
    QVERIFY(service.duplicateBlock(block.id, &copy).accepted);
    const auto copyContainer = service.project().blocks.at(copy).containers.front();
    const auto copyPort = service.project().blocks.at(copy).ports.front();
    const auto copiedMembers = service.project().schematic.containers().at(copyContainer).components;
    const auto copySource = copiedMembers.at(0);
    const auto copyLoad = copiedMembers.at(1);
    QVERIFY(copyContainer != container.id);
    QCOMPARE(service.project().blocks.at(block.id).containers, std::vector<ContainerId>{container.id});
    const auto copyEdge = service.project().schematic.nets().at(copyPort.internalRail).connections.front().id;
    QVERIFY(!service.deleteNet(copyPort.internalRail).accepted);
    QVERIFY(service.deleteConnection(copyEdge).accepted);
    QVERIFY(service.project().schematic.nets().at(copyPort.internalRail).connections.empty());
    QVERIFY(service.undo());
    QVERIFY(service.deleteComponent(copySource).accepted);
    QVERIFY(service.project().schematic.nets().at(copyPort.internalRail).connections.empty());
    QCOMPARE(service.project().schematic.nets().at(sourceRail).connections.size(), size_t(1));
    QVERIFY(service.project().schematic.components().contains(source.id));
    QVERIFY(service.deleteContainer(copyContainer).accepted);
    QVERIFY(!service.project().schematic.containers().contains(copyContainer));
    QCOMPARE(service.project().blocks.at(copy).components, std::vector<ComponentId>{copyLoad});
    QCOMPARE(service.project().blocks.at(block.id).containers, std::vector<ContainerId>{container.id});
    QVERIFY(validateBlocks(service.project()).accepted);
    QVERIFY(service.undo());
    QCOMPARE(service.project().blocks.at(copy).containers, std::vector<ContainerId>{copyContainer});
    QVERIFY(service.undo());
    QCOMPARE(service.project().schematic.nets().at(copyPort.internalRail).connections.size(), size_t(1));
}

void ApplicationTests::deletesBlockWithOrWithoutItsContents() {
    ProjectService service;
    const HierarchicalBlock parent{newId<BlockTag>(), "Parent"};
    const HierarchicalBlock block{newId<BlockTag>(), "Bloc", parent.id};
    const HierarchicalBlock child{newId<BlockTag>(), "Sous-bloc", block.id};
    QVERIFY(service.createBlock(parent).accepted);
    QVERIFY(service.createBlock(block).accepted);
    QVERIFY(service.createBlock(child).accepted);
    const auto source = makeSource("Source", {12});
    const auto direct = makeLoad("Charge directe", {3});
    const auto nested = makeLoad("Charge imbriquée", {5});
    QVERIFY(service.addComponent(source, {0, 0}, parent.id).accepted);
    QVERIFY(service.addComponent(direct, {200, 0}, block.id).accepted);
    QVERIFY(service.addComponent(nested, {200, 0}, child.id).accepted);
    const Container container{newId<ContainerTag>(), "Composants", {}, {nested.id}};
    QVERIFY(service.createContainer(container, {}, 10, child.id).accepted);
    QVERIFY(service.dropConnection(*direct.input, std::nullopt, {100, 0}).accepted);
    const auto internalRail = service.project().schematic.nets().begin()->first;
    QVERIFY(service.addBlockPort(block.id, internalRail, PortDirection::Input, "VIN").accepted);
    const auto blockPort = service.project().blocks.at(block.id).ports.front().id;
    QVERIFY(service.connectToBlockPort(block.id, blockPort, *source.output).accepted);
    BoardAttachment board;
    board.components.resize(1);
    board.components.front().reference = "U1";
    QVERIFY(service.setBlockBoard(parent.id, board).accepted);
    QVERIFY(service.associateBoardTarget(parent.id, "U1", nested.id, false).operation.accepted);
    const auto mode = newId<ModeTag>();
    QVERIFY(service.createMode(mode, "Nominal").accepted);

    QVERIFY(service.deleteBlock(block.id, ProjectService::BlockDeletion::MoveContentsUp).accepted);
    const auto& moved = service.project();
    QVERIFY(!moved.blocks.contains(block.id));
    QCOMPARE(moved.blocks.at(child.id).parent, std::optional<BlockId>{parent.id});
    QVERIFY(moved.schematic.containers().contains(container.id));
    QCOMPARE(moved.schematic.nets().at(internalRail).scope, std::optional<BlockId>{parent.id});
    QCOMPARE(moved.blocks.at(parent.id).components.size(), size_t(2));
    QCOMPARE(moved.blocks.at(parent.id).board->associations.size(), size_t(1));
    for (const auto& [railId, rail] : moved.schematic.nets())
        for (const auto& edge : rail.connections)
            QVERIFY(edge.blockEndpointA != blockPort && edge.blockEndpointB != blockPort);
    QVERIFY(service.undo());
    QCOMPARE(service.analyze().totalSourcePower.value, 3.);

    QVERIFY(service.deleteBlock(block.id, ProjectService::BlockDeletion::DeleteContents).accepted);
    const auto& deleted = service.project();
    QCOMPARE(deleted.blocks.size(), size_t(1));
    QCOMPARE(deleted.schematic.components().size(), size_t(1));
    QVERIFY(deleted.schematic.components().contains(source.id));
    QVERIFY(deleted.schematic.containers().empty());
    QVERIFY(deleted.schematic.nets().empty());
    QVERIFY(deleted.presentation.connections.empty());
    QVERIFY(deleted.blocks.at(parent.id).board->associations.empty());
    QCOMPARE(deleted.modes.at(mode).states.size(), size_t(1));
    QVERIFY(service.undo());
    QVERIFY(service.project().blocks.contains(child.id));
    QVERIFY(service.project().schematic.containers().contains(container.id));
    QCOMPARE(service.project().blocks.at(parent.id).board->associations.size(), size_t(1));
    QCOMPARE(service.analyze().totalSourcePower.value, 3.);
    QVERIFY(service.redo());
    QVERIFY(!service.project().blocks.contains(child.id));
}

void ApplicationTests::publishesDanglingRailsFromChildPorts() {
    ProjectService service;
    const HierarchicalBlock parent{newId<BlockTag>(), "Parent"};
    const HierarchicalBlock child{newId<BlockTag>(), "Carte", parent.id};
    QVERIFY(service.createBlock(parent).accepted);
    QVERIFY(service.createBlock(child).accepted);
    const auto source = makeSource("Source locale", {5});
    const auto load = makeLoad("Charge locale", {3});
    QVERIFY(service.addComponent(source, {0, 0}, child.id).accepted);
    QVERIFY(service.addComponent(load, {100, 0}, child.id).accepted);

    for (const auto direction : {PortDirection::Input, PortDirection::Output}) {
        const auto componentPort = direction == PortDirection::Input ? *load.input : *source.output;
        const auto childName = direction == PortDirection::Input ? "VIN" : "VOUT";
        const auto parentName = direction == PortDirection::Input ? "Alimentation" : "Distribution";
        QVERIFY(service.dropConnection(componentPort, std::nullopt, {200, 0}).accepted);
        const auto& nets = service.project().schematic.nets();
        const auto localRail = std::ranges::find_if(nets, [&](const auto& entry) {
            return entry.second.scope == child.id && std::ranges::any_of(entry.second.connections,
                [&](const auto& edge) { return edge.endpointA == componentPort; });
        });
        QVERIFY(localRail != nets.end());
        QVERIFY(service.addBlockPort(child.id, localRail->first, direction, childName).accepted);
        const auto childPort = service.project().blocks.at(child.id).ports.back().id;
        QVERIFY(service.dropBlockPortConnection(child.id, childPort, {350, 50}).accepted);
        const auto& rails = service.project().schematic.nets();
        const auto branch = std::ranges::find_if(rails, [&](const auto& entry) {
            return entry.second.scope == parent.id && std::ranges::any_of(entry.second.connections,
                [&](const auto& edge) { return edge.blockEndpointA == childPort; });
        });
        QVERIFY(branch != rails.end());
        const auto railId = branch->first;
        const auto edge = branch->second.connections.front();
        QVERIFY(!edge.endpointB && !edge.blockEndpointB);
        QCOMPARE(service.project().presentation.connections.at(edge.id).danglingB->x, 350.);

        QVERIFY(service.renameRail(railId, parentName).accepted);
        QVERIFY(service.addBlockPort(parent.id, railId, direction, "").accepted);
        const auto& published = service.project().blocks.at(parent.id).ports.back();
        QCOMPARE(published.name, std::string(parentName));
        QCOMPARE(published.internalRail, railId);
        QCOMPARE(service.project().presentation.blockPorts.at(published.id).position.x, 350.);
        QCOMPARE(service.project().presentation.blockPorts.at(published.id).position.y, 50.);
        const auto& connection = service.project().schematic.nets().at(railId).connections.front();
        QCOMPARE(connection.blockEndpointA, std::optional<BlockPortId>{childPort});
        QCOMPARE(connection.blockEndpointB, std::optional<BlockPortId>{published.id});
        QVERIFY(!service.project().presentation.connections.at(edge.id).danglingB);
    }

    const auto outsideSource = makeSource("Source externe", {12});
    const auto outsideLoad = makeLoad("Charge externe", {2});
    QVERIFY(service.addComponent(outsideSource, {0, 0}).accepted);
    QVERIFY(service.addComponent(outsideLoad, {100, 0}).accepted);
    const auto parentPorts = service.project().blocks.at(parent.id).ports;
    QVERIFY(service.connectToBlockPort(parent.id, parentPorts.front().id, *outsideSource.output).accepted);
    QVERIFY(service.connectToBlockPort(parent.id, parentPorts.back().id, *outsideLoad.input).accepted);
    QCOMPARE(service.analyze().components.at(outsideSource.id).output.value, 3.);
    QCOMPARE(service.analyze().components.at(source.id).output.value, 2.);
}

void ApplicationTests::connectsDuplicatedBlockToParentInput() {
    ProjectService service;
    const HierarchicalBlock parent{newId<BlockTag>(), "Parent"};
    const HierarchicalBlock child{newId<BlockTag>(), "Module", parent.id};
    QVERIFY(service.createBlock(parent).accepted);
    QVERIFY(service.createBlock(child).accepted);
    const auto source = makeSource("Source", {12});
    const auto parentLoad = makeLoad("Charge parent", {2});
    const auto childLoad = makeLoad("Charge enfant", {3});
    QVERIFY(service.addComponent(source, {0, 0}).accepted);
    QVERIFY(service.addComponent(parentLoad, {0, 0}, parent.id).accepted);
    QVERIFY(service.addComponent(childLoad, {0, 0}, child.id).accepted);
    const auto publishInput = [&](BlockId block, PortId loadPort) {
        QVERIFY(service.dropConnection(loadPort, std::nullopt, {100, 0}).accepted);
        const auto& nets = service.project().schematic.nets();
        const auto local = std::ranges::find_if(nets, [&](const auto& entry) {
            return entry.second.scope == block;
        });
        QVERIFY(local != nets.end());
        QVERIFY(service.addBlockPort(block, local->first, PortDirection::Input, "VIN").accepted);
    };
    publishInput(parent.id, *parentLoad.input);
    publishInput(child.id, *childLoad.input);
    const auto parentInput = service.project().blocks.at(parent.id).ports.front().id;
    const auto childInput = service.project().blocks.at(child.id).ports.front().id;
    QVERIFY(service.connectToBlockPort(parent.id, parentInput, *source.output).accepted);
    QVERIFY(service.connectBlockPorts(parent.id, parentInput, child.id, childInput).accepted);

    BlockId copy;
    QVERIFY(service.duplicateBlock(child.id, &copy).accepted);
    const auto copyInput = service.project().blocks.at(copy).ports.front().id;
    const auto copyLoad = service.project().blocks.at(copy).components.front();
    QCOMPARE(service.analyze().components.at(copyLoad).state, EntityState::Unpowered);
    QCOMPARE(service.analyze().blocks.at(copy).input.value, 0.);
    QVERIFY(service.connectBlockPorts(copy, copyInput, parent.id, parentInput).accepted);
    QCOMPARE(service.analyze().totalSourcePower.value, 8.);
    QCOMPARE(service.analyze().components.at(childLoad.id).state, EntityState::Powered);
    QCOMPARE(service.analyze().components.at(copyLoad).state, EntityState::Powered);
    QCOMPARE(service.analyze().blocks.at(child.id).input.value, 3.);
    QCOMPARE(service.analyze().blocks.at(copy).input.value, 3.);
    QCOMPARE(service.analyze().blocks.at(parent.id).input.value, 8.);
    QVERIFY(!service.connectBlockPorts(parent.id, parentInput, copy, copyInput).accepted);
    QVERIFY(service.undo());
    QCOMPARE(service.analyze().totalSourcePower.value, 5.);
    QVERIFY(service.connectBlockPorts(parent.id, parentInput, copy, copyInput).accepted);
    QCOMPARE(service.analyze().totalSourcePower.value, 8.);
}

void ApplicationTests::duplicatesComponentWithDisconnectedPorts() {
    ProjectService service;
    const auto source = makeSource("Source", {12});
    const auto load = makeLoad("Charge", {5});
    QVERIFY(service.addComponent(source, {0, 0}).accepted);
    QVERIFY(service.addComponent(load, {200, 0}).accepted);
    QVERIFY(service.dropConnection(*source.output, *load.input, {100, 0}).accepted);
    const auto mode = newId<ModeTag>();
    QVERIFY(service.createMode(mode, "Veille").accepted);
    QVERIFY(service.setComponentEnabled(load.id, false, mode).accepted);

    ComponentId copy;
    QVERIFY(service.duplicateComponent(load.id, &copy).accepted);
    QVERIFY(copy != load.id);
    const auto& copied = service.project().schematic.components().at(copy);
    QVERIFY(copied.input && copied.input != load.input);
    QCOMPARE(std::get<ConstantPowerLoadSpec>(copied.spec).requestedPower.value, 5.);
    QCOMPARE(service.analyze().components.at(copy).state, EntityState::Unpowered);
    QCOMPARE(service.analyze().totalSourcePower.value, 5.);
    QCOMPARE(service.project().modes.at(mode).states.at(copy), false);
    QVERIFY(service.undo());
    QVERIFY(!service.project().schematic.components().contains(copy));
    QVERIFY(service.redo());
    QVERIFY(service.project().schematic.components().contains(copy));
}

void ApplicationTests::configuresAssociatesAndReimportsBoardAtomically(){ProjectService service;auto direct=makeLoad("Direct",{1}),descendant=makeLoad("Descendant",{2}),outside=makeLoad("Outside",{3});QVERIFY(service.addComponent(direct,{0,0}).accepted);QVERIFY(service.addComponent(descendant,{0,0}).accepted);QVERIFY(service.addComponent(outside,{0,0}).accepted);HierarchicalBlock parent{newId<BlockTag>(),"Carte"};parent.components={direct.id};QVERIFY(service.createBlock(parent).accepted);HierarchicalBlock child{newId<BlockTag>(),"Enfant",parent.id};child.components={descendant.id};QVERIFY(service.createBlock(child).accepted);BoardAttachment board;PhysicalComponent u1;u1.reference="U1";PhysicalComponent u2;u2.reference="U2";board.components={u1,u2};QVERIFY(service.setBlockBoard(parent.id,board).accepted);QVERIFY(service.isBoardAssociationCandidate(parent.id,direct.id));QVERIFY(service.isBoardAssociationCandidate(parent.id,child.id));QVERIFY(!service.isBoardAssociationCandidate(parent.id,parent.id));QVERIFY(!service.isBoardAssociationCandidate(parent.id,outside.id));QVERIFY(service.associateBoardTarget(parent.id,"u1",child.id,false).operation.accepted);QCOMPARE(service.project().blocks.at(parent.id).board->associations.front().reference,std::string("U1"));QVERIFY(!service.previewBoardAssociation(parent.id,"U2",outside.id).operation.accepted);auto conflict=service.associateBoardTarget(parent.id,"U2",descendant.id,false);QVERIFY(!conflict.operation.accepted);QCOMPARE(conflict.replacedAssociations.size(),size_t(1));QVERIFY(service.associateBoardTarget(parent.id,"U2",descendant.id,true).operation.accepted);QCOMPARE(service.project().blocks.at(parent.id).board->associations.front().reference,std::string("U2"));AnalysisResult analysis;analysis.components[descendant.id].loss={2.5};QCOMPARE(service.boardAssociationLoss(descendant.id,analysis).value,2.5);auto configured=service.configureBlockBoard(parent.id,{{"U1",true,PhysicalComponentCategory::Electrical},{"U2",false,PhysicalComponentCategory::Electrical}});QVERIFY(configured.operation.accepted);QCOMPARE(configured.removedAssociations.size(),size_t(1));QVERIFY(service.project().blocks.at(parent.id).board->associations.empty());QVERIFY(service.undo());QVERIFY(service.project().blocks.at(parent.id).board->components[1].included);BoardAttachment replacement;PhysicalComponent kept;kept.reference="U2";kept.packageName="NEW";PhysicalComponent added;added.reference="U3";replacement.components={kept,added};auto reimport=service.replaceBlockBoard(parent.id,replacement);QVERIFY(reimport.operation.accepted);QCOMPARE(reimport.addedReferences,std::vector<std::string>{"U3"});QCOMPARE(reimport.removedReferences,std::vector<std::string>{"U1"});QCOMPARE(service.project().blocks.at(parent.id).board->associations.front().reference,std::string("U2"));QVERIFY(service.setBlockBoard(parent.id,std::nullopt).accepted);QVERIFY(!service.project().blocks.at(parent.id).board);QVERIFY(service.project().schematic.components().contains(direct.id));QVERIFY(service.project().schematic.components().contains(descendant.id));}

void ApplicationTests::associatesContainersExclusivelyAndMigratesPromotion(){ProjectService service;auto a=makeLoad("A",{1}),b=makeLoad("B",{2}),c=makeLoad("C",{3});QVERIFY(service.addComponent(a,{0,0}).accepted);QVERIFY(service.addComponent(b,{0,0}).accepted);QVERIFY(service.addComponent(c,{0,0}).accepted);Container nested{newId<ContainerTag>(),"Nested",{}, {b.id}};QVERIFY(service.createContainer(nested).accepted);Container root{newId<ContainerTag>(),"Package",{}, {a.id}};QVERIFY(service.createContainer(root,{nested.id}).accepted);HierarchicalBlock boardBlock{newId<BlockTag>(),"Board"};boardBlock.containers={root.id};QVERIFY(service.createBlock(boardBlock).accepted);HierarchicalBlock child{newId<BlockTag>(),"Child",boardBlock.id};child.components={c.id};QVERIFY(service.createBlock(child).accepted);BoardAttachment board;for(const auto*reference:{"U1","U2","U3"}){PhysicalComponent physical;physical.reference=reference;board.components.push_back(physical);}QVERIFY(service.setBlockBoard(boardBlock.id,board).accepted);QVERIFY(service.isBoardAssociationCandidate(boardBlock.id,root.id));QVERIFY(service.associateBoardTarget(boardBlock.id,"U1",root.id,false).operation.accepted);auto overlap=service.associateBoardTarget(boardBlock.id,"U2",b.id,false);QVERIFY(!overlap.operation.accepted);QVERIFY(!overlap.replacedAssociations.empty());QVERIFY(service.associateBoardTarget(boardBlock.id,"U2",child.id,false).operation.accepted);AnalysisResult analysis;analysis.components[a.id].loss={1.25};analysis.components[b.id].loss={2.75};QCOMPARE(service.boardAssociationLoss(root.id,analysis).value,4.0);auto promoted=service.promoteContainerToBlock(root.id);QVERIFY2(promoted.operation.accepted,promoted.operation.diagnostics.empty()?"":promoted.operation.diagnostics.front().message.c_str());QVERIFY(promoted.blockId);const auto&associations=service.project().blocks.at(boardBlock.id).board->associations;QVERIFY(std::ranges::any_of(associations,[&](const auto&association){const auto*target=std::get_if<BlockId>(&association.target);return target&&*target==*promoted.blockId&&association.reference=="U1";}));QVERIFY(service.deleteBlock(*promoted.blockId).accepted);QVERIFY(std::ranges::none_of(service.project().blocks.at(boardBlock.id).board->associations,[](const auto&association){return association.reference=="U1";}));}

void ApplicationTests::updatesAggregateAssociationsAndRejectsNewOverlap(){ProjectService service;auto a=makeLoad("A",{1}),b=makeLoad("B",{2}),c=makeLoad("C",{3});QVERIFY(service.addComponent(a,{0,0}).accepted);QVERIFY(service.addComponent(b,{0,0}).accepted);QVERIFY(service.addComponent(c,{0,0}).accepted);Container package{newId<ContainerTag>(),"Package",{}, {a.id}};QVERIFY(service.createContainer(package).accepted);HierarchicalBlock boardBlock{newId<BlockTag>(),"Board"};boardBlock.components={c.id};boardBlock.containers={package.id};QVERIFY(service.createBlock(boardBlock).accepted);BoardAttachment board;for(const auto*reference:{"U1","U2"}){PhysicalComponent physical;physical.reference=reference;board.components.push_back(physical);}QVERIFY(service.setBlockBoard(boardBlock.id,board).accepted);QVERIFY(service.associateBoardTarget(boardBlock.id,"U1",package.id,false).operation.accepted);QVERIFY(service.associateBoardTarget(boardBlock.id,"U2",c.id,false).operation.accepted);auto expanded=service.project().schematic.containers().at(package.id);expanded.components.push_back(b.id);QVERIFY(service.updateContainer(expanded,0).accepted);AnalysisResult analysis;analysis.components[a.id].loss={1.25};analysis.components[b.id].loss={2.75};QCOMPARE(service.boardAssociationLoss(package.id,analysis).value,4.0);expanded=service.project().schematic.containers().at(package.id);expanded.components.push_back(c.id);QVERIFY(!service.updateContainer(expanded,0).accepted);QVERIFY(std::ranges::find(service.project().schematic.containers().at(package.id).components,c.id)==service.project().schematic.containers().at(package.id).components.end());QCOMPARE(service.project().blocks.at(boardBlock.id).board->associations.size(),size_t(2));}

void ApplicationTests::createsContainerInCurrentBlockScope(){ProjectService service;auto load=makeLoad("FPGA",{3}),legacyLoad=makeLoad("Legacy",{2});QVERIFY(service.addComponent(load,{0,0}).accepted);QVERIFY(service.addComponent(legacyLoad,{0,0}).accepted);HierarchicalBlock block{newId<BlockTag>(),"Carte"};block.components={load.id,legacyLoad.id};QVERIFY(service.createBlock(block).accepted);Container container{newId<ContainerTag>(),"FPGA",{}, {load.id}};QVERIFY(service.createContainer(container,{},0,block.id).accepted);Container legacyContainer{newId<ContainerTag>(),"Ancien conteneur",{}, {legacyLoad.id}};QVERIFY(service.createContainer(legacyContainer).accepted);const auto&stored=service.project().blocks.at(block.id);QVERIFY(std::ranges::find(stored.containers,container.id)!=stored.containers.end());QVERIFY(std::ranges::find(stored.components,load.id)==stored.components.end());BoardAttachment board;for(const auto*reference:{"U41","U42"}){PhysicalComponent physical;physical.reference=reference;board.components.push_back(physical);}QVERIFY(service.setBlockBoard(block.id,board).accepted);QVERIFY(service.isBoardAssociationCandidate(block.id,container.id));QVERIFY(service.associateBoardTarget(block.id,"U41",container.id,false).operation.accepted);QVERIFY(service.isBoardAssociationCandidate(block.id,legacyContainer.id));QVERIFY(service.associateBoardTarget(block.id,"U42",legacyContainer.id,false).operation.accepted);}

void ApplicationTests::computesBoardThermalMapAndResidualDensity(){ProjectService service;auto source=makeSource("Source",{12}),a=makeLoad("A",{1}),b=makeLoad("B",{2}),c=makeLoad("C",{3}),residual=makeLoad("Residual",{4});QVERIFY(service.addComponent(source,{0,0}).accepted);for(auto component:{a,b,c,residual})QVERIFY(service.addComponent(component,{0,0}).accepted);for(const auto input:{a.input,b.input,c.input,residual.input})QVERIFY(service.dropConnection(*source.output,*input,{0,0}).accepted);Container container{newId<ContainerTag>(),"Package",{}, {b.id}};QVERIFY(service.createContainer(container).accepted);HierarchicalBlock boardBlock{newId<BlockTag>(),"Board"};boardBlock.components={a.id,residual.id};boardBlock.containers={container.id};QVERIFY(service.createBlock(boardBlock).accepted);HierarchicalBlock child{newId<BlockTag>(),"Child",boardBlock.id};child.components={c.id};QVERIFY(service.createBlock(child).accepted);BoardAttachment board;board.profile={{0,0},{10,0},{10,10},{0,10}};board.profileContours={board.profile,{{4,4},{6,4},{6,6},{4,6}}};PhysicalComponent u1;u1.reference="U1";u1.side="TOP";PhysicalComponent u2;u2.reference="U2";u2.side="TOP";u2.widthMm=2;u2.heightMm=1;PhysicalComponent u3;u3.reference="U3";u3.side="BOTTOM";board.components={u1,u2,u3};board.renderFeatures.push_back({BoardRenderKind::PackageOutline,"U1","TOP",{{0,0},{2,0},{2,1},{0,1}},true});board.renderFeatures.push_back({BoardRenderKind::PackageOutline,"U3","BOTTOM",{{0,0},{3,0},{3,1},{0,1}},true});QVERIFY(service.setBlockBoard(boardBlock.id,board).accepted);QVERIFY(service.associateBoardTarget(boardBlock.id,"U1",a.id,false).operation.accepted);QVERIFY(service.associateBoardTarget(boardBlock.id,"U2",container.id,false).operation.accepted);QVERIFY(service.associateBoardTarget(boardBlock.id,"U3",child.id,false).operation.accepted);const auto thermal=service.computeBoardThermalMap(boardBlock.id);QVERIFY(thermal.operation.accepted);QCOMPARE(thermal.blockLoss.value,10.0);QCOMPARE(thermal.associatedLoss.value,6.0);QCOMPARE(thermal.residualLoss.value,4.0);QCOMPARE(thermal.boardAreaMm2,96.0);QCOMPARE(thermal.residualDensityWPerMm2,4.0/96.0);QCOMPARE(thermal.maximumDensityWPerMm2,1.0);QCOMPARE(thermal.references.size(),size_t(3));QVERIFY(thermal.references[1].fallbackArea);auto mode=newId<ModeTag>();QVERIFY(service.createMode(mode,"Sans C").accepted);QVERIFY(service.setComponentEnabled(c.id,false,mode).accepted);const auto modeThermal=service.computeBoardThermalMap(boardBlock.id,mode);QVERIFY(modeThermal.operation.accepted);QCOMPARE(modeThermal.blockLoss.value,7.0);QCOMPARE(modeThermal.associatedLoss.value,3.0);QCOMPARE(modeThermal.residualLoss.value,4.0);BoardAttachment invalid=board;invalid.profile.clear();invalid.profileContours.clear();QVERIFY(service.setBlockBoard(boardBlock.id,invalid).accepted);QVERIFY(!service.computeBoardThermalMap(boardBlock.id).operation.accepted);}

void ApplicationTests::editsConnectionsOnlyInsideTheirScope(){ProjectService service;HierarchicalBlock block{newId<BlockTag>(),"B"};QVERIFY(service.createBlock(block).accepted);auto source=makeSource("S",{12}),first=makeLoad("L1",{2}),second=makeLoad("L2",{3}),outside=makeLoad("Outside",{1});QVERIFY(service.addComponent(source,{0,0},block.id).accepted);QVERIFY(service.addComponent(first,{250,0},block.id).accepted);QVERIFY(service.addComponent(second,{250,140},block.id).accepted);QVERIFY(service.addComponent(outside,{600,0}).accepted);QVERIFY(service.dropConnection(*first.input,*source.output,{100,0}).accepted);const auto railId=service.project().schematic.nets().begin()->first;QCOMPARE(service.project().schematic.nets().at(railId).scope,std::optional<BlockId>{block.id});QVERIFY(service.dropConnection(*source.output,*second.input,{250,140}).accepted);QCOMPARE(service.analyze().components.at(first.id).state,EntityState::Powered);QCOMPARE(service.analyze().components.at(second.id).state,EntityState::Powered);QVERIFY(!service.dropConnection(*source.output,*outside.input,{600,0}).accepted);QCOMPARE(service.project().schematic.nets().size(),size_t(1));const auto connection=service.project().schematic.nets().at(railId).connections.front();const int inputIndex=connection.endpointA==first.input?0:1;QVERIFY(!service.dropEndpoint(connection.id,inputIndex,*outside.input,{600,0}).accepted);QCOMPARE(service.project().schematic.nets().at(railId).scope,std::optional<BlockId>{block.id});}

void ApplicationTests::createsReliableBlockFromMixedSelection(){ProjectService service;auto source=makeSource("Source",{12}),converter=makeDcDcConverter("Converter",{5},{{{0},{0.8}}}),internal=makeLoad("Internal",{1}),external=makeLoad("External",{2}),childLoad=makeLoad("Child",{1});QVERIFY(service.addComponent(source,{0,0}).accepted);QVERIFY(service.addComponent(converter,{250,0}).accepted);QVERIFY(service.addComponent(internal,{520,-80}).accepted);QVERIFY(service.addComponent(external,{520,120}).accepted);QVERIFY(service.addComponent(childLoad,{520,260}).accepted);QVERIFY(service.dropConnection(*source.output,*converter.input,{250,0}).accepted);QVERIFY(service.dropConnection(*converter.output,*internal.input,{520,-80}).accepted);QVERIFY(service.dropConnection(*converter.output,*external.input,{520,120}).accepted);const auto before=service.analyze().totalSourcePower.value;Container container{newId<ContainerTag>(),"Loads",{}, {internal.id}};QVERIFY(service.createContainer(container).accepted);HierarchicalBlock child{newId<BlockTag>(),"Child"};child.components={childLoad.id};QVERIFY(service.createBlock(child).accepted);std::vector<RailId>parentRails;for(const auto&[id,rail]:service.project().schematic.nets()){QVERIFY(!rail.scope);parentRails.push_back(id);}auto created=service.createBlockFromSelection("Board",std::nullopt,{converter.id},{container.id},{child.id});QVERIFY2(created.operation.accepted,created.operation.diagnostics.empty()?"":created.operation.diagnostics.front().message.c_str());QVERIFY(created.blockId);const auto blockId=*created.blockId;const auto&block=service.project().blocks.at(blockId);QCOMPARE(block.ports.size(),size_t(2));QCOMPARE(block.components.size(),size_t(1));QCOMPARE(block.components.front(),converter.id);QCOMPARE(block.containers.front(),container.id);QCOMPARE(service.project().blocks.at(child.id).parent,std::optional<BlockId>{blockId});for(const auto id:parentRails)QVERIFY(service.project().schematic.nets().contains(id));QCOMPARE(service.analyze().totalSourcePower.value,before);QCOMPARE(service.analyze().components.at(internal.id).state,EntityState::Powered);QCOMPARE(service.analyze().components.at(external.id).state,EntityState::Powered);for(const auto&port:block.ports){QCOMPARE(service.project().schematic.nets().at(port.internalRail).scope,std::optional<BlockId>{blockId});QVERIFY(service.project().presentation.blockPorts.contains(port.id));if(port.direction==PortDirection::Output){QCOMPARE(resolvedRailIdentity(service.project(),port.internalRail),std::optional<std::string>{"5V"});for(const auto&[railId,rail]:service.project().schematic.nets())if(!rail.scope&&std::ranges::any_of(rail.connections,[&](const auto&connection){return connection.blockEndpointA==port.id||connection.blockEndpointB==port.id;}))QCOMPARE(resolvedRailIdentity(service.project(),railId),std::optional<std::string>{"5V"});}}QVERIFY(service.undo());QVERIFY(!service.project().blocks.contains(blockId));QVERIFY(!service.project().blocks.at(child.id).parent);QCOMPARE(service.analyze().totalSourcePower.value,before);QVERIFY(service.redo());QVERIFY(service.project().blocks.contains(blockId));}

void ApplicationTests::publishesAndConnectsScopedHierarchicalRail() {
  ProjectService service;
  auto source = makeSource("Source", {12});
  auto load = makeLoad("Load", {5});
  QVERIFY(service.addComponent(source, {0, 0}).accepted);
  QVERIFY(service.addComponent(load, {200, 0}).accepted);
  QVERIFY(service.dropConnection(*load.input, std::nullopt, {100, 0}).accepted);
  const auto localRail = service.project().schematic.nets().begin()->first;
  HierarchicalBlock block{newId<BlockTag>(), "B"};
  block.components = {load.id};
  QVERIFY(service.createBlock(block).accepted);
  QVERIFY(service.addBlockPort(block.id, localRail, PortDirection::Input, "VIN")
              .accepted);
  const auto published = service.project().blocks.at(block.id).ports.front();
  QCOMPARE(service.project().schematic.nets().at(localRail).name,
           std::string("VIN"));
  auto renamedPort = published;
  renamedPort.name = "POWER_INPUT";
  QVERIFY(service.updateBlockPort(block.id, renamedPort).accepted);
  QCOMPARE(service.project().schematic.nets().at(localRail).name,
           std::string("POWER_INPUT"));
  QVERIFY(service.renameRail(localRail, "VIN").accepted);
  QCOMPARE(service.project().blocks.at(block.id).ports.front().name,
           std::string("VIN"));
  QCOMPARE(service.project().schematic.nets().at(localRail).scope,
           std::optional<BlockId>{block.id});
  QVERIFY(std::ranges::any_of(
      service.project().schematic.nets().at(localRail).connections,
      [&](const auto &connection) {
        return connection.blockEndpointA == published.id ||
               connection.blockEndpointB == published.id;
      }));
  QVERIFY(service.connectToBlockPort(block.id, published.id, *source.output)
              .accepted);
  QCOMPARE(service.project().schematic.nets().at(localRail).name,
           std::string("VIN"));
  QCOMPARE(resolvedRailIdentity(service.project(), localRail),
           std::optional<std::string>{"12V"});
  QVERIFY(std::ranges::any_of(
      service.project().schematic.nets(), [&](const auto &entry) {
        if (entry.second.scope)
          return false;
        return std::ranges::any_of(entry.second.connections,
                                   [&](const auto &connection) {
                                     return connection.blockEndpointA ==
                                                published.id ||
                                            connection.blockEndpointB ==
                                                published.id;
                                   });
      }));

  ConnectionId hierarchicalConnection;
  for (const auto &[railId, rail] : service.project().schematic.nets()) {
    (void)railId;
    if (rail.scope)
      continue;
    for (const auto &connection : rail.connections)
      if (connection.blockEndpointA == published.id ||
          connection.blockEndpointB == published.id)
        hierarchicalConnection = connection.id;
  }
  QVERIFY(!hierarchicalConnection.empty());
  const auto scenario = newId<ScenarioTag>();
  QVERIFY(service.createScenario(scenario, "Mission").accepted);
  QVERIFY(service
              .setPowerEntityStyle(
                  scenario,
                  {PowerSeriesEntity::Connection,
                   hierarchicalConnection.value()},
                  {true, {12, 34, 56}})
              .accepted);

  const auto analysis = service.analyze();
  QCOMPARE(analysis.connections.at(hierarchicalConnection).power.value, 5.0);
  QCOMPARE(analysis.components.at(load.id).state, EntityState::Powered);
  QCOMPARE(analysis.blocks.at(block.id).input.value, 5.0);
  auto secondLoad = makeLoad("Load 2", {2});
  QVERIFY(service.addComponent(secondLoad, {250, 100}).accepted);
  auto edited = service.project().blocks.at(block.id);
  edited.components.push_back(secondLoad.id);
  QVERIFY(service.updateBlock(edited).accepted);
  QVERIFY(service
              .connectInternalBlockPort(block.id, published.id,
                                        *secondLoad.input)
              .accepted);
  QVERIFY(std::ranges::any_of(
      service.project().schematic.nets().at(localRail).connections,
      [&](const auto &connection) {
        return (connection.blockEndpointA == published.id ||
                connection.blockEndpointB == published.id) &&
               (connection.endpointA == secondLoad.input ||
                connection.endpointB == secondLoad.input);
      }));
  QCOMPARE(service.analyze().components.at(secondLoad.id).state,
           EntityState::Powered);
  QVERIFY(service.deleteBlockPort(block.id, published.id).accepted);
  QVERIFY(std::ranges::any_of(
      service.project().schematic.nets().at(localRail).connections,
      [](const auto &connection) {
        return (!connection.endpointA && !connection.blockEndpointA) ||
               (!connection.endpointB && !connection.blockEndpointB);
      }));
  QVERIFY(service.undo());
  QCOMPARE(service.project().blocks.at(block.id).ports.front().id,
           published.id);
}

void ApplicationTests::togglesNestedBlockMembersAtomically(){Project project;auto first=makeLoad("First",{1}),second=makeLoad("Second",{1});QVERIFY(project.schematic.addComponent(first).accepted);QVERIFY(project.schematic.addComponent(second).accepted);Container container{newId<ContainerTag>(),"C",{}, {second.id}};QVERIFY(project.schematic.addContainer(container).accepted);HierarchicalBlock child{newId<BlockTag>(),"Child"};child.containers={container.id};HierarchicalBlock root{newId<BlockTag>(),"Root"};root.components={first.id};child.parent=root.id;project.blocks[root.id]=root;project.blocks[child.id]=child;ProjectService service;service.replaceProject(project);QVERIFY(service.toggleBlockEnabled(root.id).accepted);QVERIFY(!service.project().schematic.components().at(first.id).enabled);QVERIFY(!service.project().schematic.components().at(second.id).enabled);QVERIFY(service.undo());QVERIFY(service.project().schematic.components().at(first.id).enabled);QVERIFY(service.project().schematic.components().at(second.id).enabled);QVERIFY(service.toggleBlockEnabled(root.id).accepted);QVERIFY(service.toggleBlockEnabled(root.id).accepted);QVERIFY(service.project().schematic.components().at(first.id).enabled);QVERIFY(service.project().schematic.components().at(second.id).enabled);}

void ApplicationTests::persistsAndCleansBlockPortPosition(){Project project;auto rail=makeNet("BUS");QVERIFY(project.schematic.addNet(rail).accepted);HierarchicalBlock block{newId<BlockTag>(),"B"};BlockPort port{newId<BlockPortTag>(),"BUS",PortDirection::Input,rail.id};block.ports.push_back(port);project.blocks[block.id]=block;ProjectService service;service.replaceProject(project);QVERIFY(service.setBlockPortPosition(block.id,port.id,{12.5,-7}).accepted);QCOMPARE(service.project().presentation.blockPorts.at(port.id).position.x,12.5);QVERIFY(service.deleteBlockPort(block.id,port.id).accepted);QVERIFY(!service.project().presentation.blockPorts.contains(port.id));QVERIFY(service.undo());QVERIFY(service.project().presentation.blockPorts.contains(port.id));}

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

void ApplicationTests::reportsGroupedBlocksWithoutChangingHierarchy() {
    ProjectService service;
    const auto source = makeSource("Source", {12});
    const auto converter = makeDcDcConverter("Convertisseur", {5}, {{{0}, {0.5}}});
    const auto load = makeLoad("Charge", {5});
    QVERIFY(service.addComponent(source, {0, 0}).accepted);
    QVERIFY(service.addComponent(converter, {300, 0}).accepted);
    QVERIFY(service.addComponent(load, {600, 0}).accepted);
    QVERIFY(service.dropConnection(*source.output, *converter.input, {}).accepted);
    QVERIFY(service.dropConnection(*converter.output, *load.input, {}).accepted);
    const auto first = service.createBlockFromSelection("Alimentation", {}, {converter.id}, {}, {});
    const auto second = service.createBlockFromSelection("Charge", {}, {load.id}, {}, {});
    QVERIFY(first.operation.accepted);
    QVERIFY(second.operation.accepted);
    const Container group{newId<ContainerTag>(), "Groupe", {}, {}, {*first.blockId, *second.blockId}};
    QVERIFY(service.createContainer(group).accepted);
    QCOMPARE(service.project().blocks.at(*first.blockId).parent, std::optional<BlockId>{});
    QCOMPARE(service.project().blocks.at(*second.blockId).parent, std::optional<BlockId>{});
    const auto result = service.analyze().containers.at(group.id);
    QCOMPARE(result.input.value, 10.0);
    QCOMPARE(result.output.value, 0.0);
    QCOMPARE(result.loss.value, 10.0);
    QVERIFY(service.deleteContainer(group.id).accepted);
    QVERIFY(service.project().blocks.contains(*first.blockId));
    QVERIFY(service.project().blocks.contains(*second.blockId));
    QVERIFY(service.undo());
    QVERIFY(service.deleteBlock(*second.blockId, ProjectService::BlockDeletion::DeleteContents).accepted);
    QCOMPARE(service.project().schematic.containers().at(group.id).blocks,
             std::vector<BlockId>{*first.blockId});
}

void ApplicationTests::copiesCurrentStateAndSavedModesExplicitly() {
    ProjectService service;
    const auto source = makeSource("Source", {12});
    const auto load = makeLoad("Charge", {5});
    QVERIFY(service.addComponent(source, {}).accepted);
    QVERIFY(service.addComponent(load, {}).accepted);
    QVERIFY(service.dropConnection(*source.output, *load.input, {}).accepted);
    const auto mode = newId<ModeTag>();
    const auto scenario = newId<ScenarioTag>();
    QVERIFY(service.createMode(mode, "Service").accepted);
    QVERIFY(service.createScenario(scenario, "Mission").accepted);
    QVERIFY(service.addScenarioSegment(scenario, mode, {10}).accepted);
    QVERIFY(service.createScenarioRepeatBlock(scenario, 0, 1, 2).accepted);
    QCOMPARE(service.scenariosUsingMode(mode), std::vector<ScenarioId>{scenario});

    QVERIFY(service.setComponentEnabled(load.id, false, std::nullopt).accepted);
    QCOMPARE(service.analyze().totalSourcePower.value, 0.0);
    QCOMPARE(service.analyze(mode).totalSourcePower.value, 5.0);
    QCOMPARE(Calculator{}.calculateScenarios(service.project()).front().nominalEnergyJ, 100.0);

    QVERIFY(service.saveCurrentStateIntoMode(mode).accepted);
    QCOMPARE(service.project().modes.at(mode).name, std::string("Service"));
    QCOMPARE(Calculator{}.calculateScenarios(service.project()).front().nominalEnergyJ, 0.0);
    QVERIFY(service.undo());
    QVERIFY(!service.project().schematic.components().at(load.id).enabled);
    QCOMPARE(Calculator{}.calculateScenarios(service.project()).front().nominalEnergyJ, 100.0);

    QVERIFY(service.loadModeIntoCurrentState(mode).accepted);
    QCOMPARE(service.analyze().totalSourcePower.value, 5.0);
    QCOMPARE(Calculator{}.calculateScenarios(service.project()).front().nominalEnergyJ, 100.0);
    QVERIFY(service.undo());
    QCOMPARE(service.analyze().totalSourcePower.value, 0.0);
    QVERIFY(!service.loadModeIntoCurrentState(newId<ModeTag>()).accepted);
    QVERIFY(!service.saveCurrentStateIntoMode(newId<ModeTag>()).accepted);
}

void ApplicationTests::marksBlockPortFacesNoConnect() {
    ProjectService service;
    const auto source = makeSource("Source", {12});
    const auto load = makeLoad("Charge", {5});
    const HierarchicalBlock block{newId<BlockTag>(), "Bloc"};
    QVERIFY(service.createBlock(block).accepted);
    QVERIFY(service.addComponent(source, {0, 0}).accepted);
    QVERIFY(service.addComponent(load, {300, 0}, block.id).accepted);
    QVERIFY(service.dropConnection(*load.input, std::nullopt, {}).accepted);
    const auto rail = service.project().schematic.nets().begin()->first;
    QVERIFY(service.addBlockPort(block.id, rail, PortDirection::Input, "VIN").accepted);
    const auto port = service.project().blocks.at(block.id).ports.front().id;

    QVERIFY(!service.setBlockPortNoConnect(block.id, port, true, true).accepted);
    QVERIFY(service.setBlockPortNoConnect(block.id, port, false, true).accepted);
    const auto analysis = service.analyze();
    QVERIFY(std::ranges::none_of(analysis.diagnostics, [](const auto& diagnostic) {
        return diagnostic.code == "block.port.input.unconnected";
    }));
    QVERIFY(analysis.components.at(load.id).state != EntityState::Powered);
    QVERIFY(!service.connectToBlockPort(block.id, port, *source.output).accepted);
    QVERIFY(service.setBlockPortNoConnect(block.id, port, false, false).accepted);
    QVERIFY(service.connectToBlockPort(block.id, port, *source.output).accepted);
    QCOMPARE(service.analyze().components.at(load.id).state, EntityState::Powered);
}

void ApplicationTests::reusesRailThroughReferences() {
    ProjectService service;
    const auto source = makeSource("Source", {12});
    const auto load = makeLoad("Charge interne", {2});
    const auto secondLoad = makeLoad("Seconde charge", {3});
    const auto externalLoad = makeLoad("Charge externe", {1});
    QVERIFY(service.addComponent(source, {0, 0}).accepted);
    QVERIFY(service.addComponent(load, {200, 0}).accepted);
    QVERIFY(service.addComponent(secondLoad, {200, 200}).accepted);
    QVERIFY(service.addComponent(externalLoad, {500, 0}).accepted);
    QVERIFY(service.dropConnection(*source.output, *load.input, {200, 0}).accepted);
    const auto parentRail = service.project().schematic.nets().begin()->first;
    QVERIFY(service.connectViaRailReference(parentRail, *externalLoad.input, {400, 0}).accepted);
    QCOMPARE(service.analyze().components.at(externalLoad.id).state, EntityState::Powered);

    const auto created = service.createBlockFromSelection("Bloc", std::nullopt, {load.id, secondLoad.id}, {}, {});
    QVERIFY(created.operation.accepted);
    const auto published = service.project().blocks.at(*created.blockId).ports.front();
    QCOMPARE(published.direction, PortDirection::Input);
    QVERIFY(!service.connectViaRailReference(published.internalRail, *externalLoad.input, {}).accepted);
    QVERIFY(service.connectViaRailReference(published.internalRail, *secondLoad.input, {150, 200}).accepted);
    const auto& branch = service.project().schematic.nets().at(published.internalRail).connections.back();
    QCOMPARE(branch.blockEndpointA, std::optional<BlockPortId>{published.id});
    QCOMPARE(branch.endpointB, secondLoad.input);
    const auto id = branch.id;
    QCOMPARE(service.project().presentation.connections.at(id).referenceA->x, 150.0);
    QCOMPARE(service.analyze().components.at(secondLoad.id).state, EntityState::Powered);
    QVERIFY(service.setRailReferencePosition(id, 0, std::nullopt).accepted);
    QVERIFY(!service.project().presentation.connections.at(id).referenceA);
    QCOMPARE(service.analyze().components.at(secondLoad.id).state, EntityState::Powered);

    const auto producerBlock = service.createBlockFromSelection("Source interne", std::nullopt, {source.id}, {}, {});
    QVERIFY(producerBlock.operation.accepted);
    const auto output = service.project().blocks.at(*producerBlock.blockId).ports.front();
    QCOMPARE(output.direction, PortDirection::Output);
    const auto previousCount = service.project().schematic.nets().at(output.internalRail).connections.size();
    QVERIFY(service.connectViaRailReference(output.internalRail, *source.output, {290, 40}).accepted);
    const auto& local = service.project().schematic.nets().at(output.internalRail);
    QCOMPARE(local.connections.size(), previousCount);
    QVERIFY(service.project().presentation.connections.at(local.connections.front().id).referenceB);
}

void ApplicationTests::removingLastBlockPortEndpointIsUndoable() {
    Project project;
    HierarchicalBlock block{newId<BlockTag>(), "EP"};
    auto rail = makeNet("5V");
    rail.scope = block.id;
    const BlockPort port{newId<BlockPortTag>(), "VIN", PortDirection::Input, rail.id};
    block.ports.push_back(port);
    project.blocks.emplace(block.id, block);
    QVERIFY(project.schematic.addNet(rail).accepted);
    Connection edge{newId<ConnectionTag>()};
    edge.blockEndpointB = port.id;
    QVERIFY(project.schematic.addConnection(rail.id, edge).accepted);
    project.presentation.connections[edge.id].danglingA = Point{20, 30};

    ProjectService service;
    service.replaceProject(std::move(project), false);
    QVERIFY(service.deleteBlockPort(block.id, port.id).accepted);
    QVERIFY(service.project().blocks.at(block.id).ports.empty());
    QVERIFY(!service.project().schematic.nets().contains(rail.id));
    QVERIFY(!service.project().presentation.connections.contains(edge.id));
    QVERIFY(service.undo());
    QCOMPARE(service.project().blocks.at(block.id).ports.front().id, port.id);
    QCOMPARE(service.project().schematic.nets().at(rail.id).connections.front().blockEndpointB, std::optional{port.id});
    QCOMPARE(service.project().presentation.connections.at(edge.id).danglingA->x, 20.0);
    QVERIFY(service.redo());
    QVERIFY(!service.project().schematic.nets().contains(rail.id));
}

void ApplicationTests::editsRailLabelAndPositionWithUndo(){ProjectService service;auto source=makeSource("S",{12}),load=makeLoad("L",{6});QVERIFY(service.addComponent(source,{0,0}).accepted);QVERIFY(service.addComponent(load,{200,0}).accepted);QVERIFY(service.dropConnection(*source.output,*load.input,{200,0}).accepted);const auto railId=service.project().schematic.nets().begin()->first;QCOMPARE(service.project().schematic.nets().at(railId).name,std::string("12V"));QVERIFY(service.project().schematic.nets().at(railId).automaticName);QVERIFY(service.renameRail(railId,"12 V avionique").accepted);QCOMPARE(service.project().schematic.nets().at(railId).name,std::string("12 V avionique"));QVERIFY(!service.project().schematic.nets().at(railId).automaticName);QVERIFY(service.setRailLabelPosition(railId,{42,84}).accepted);QCOMPARE(service.project().presentation.rails.at(railId).labelPosition->x,42.0);QVERIFY(service.undo());QVERIFY(!service.project().presentation.rails.contains(railId));QVERIFY(service.undo());QCOMPARE(service.project().schematic.nets().at(railId).name,std::string("12V"));QVERIFY(service.redo());QCOMPARE(service.project().schematic.nets().at(railId).name,std::string("12 V avionique"));}
void ApplicationTests::createsParentFromComponentsAndContainers(){ProjectService service;auto first=makeLoad("A",{1}),second=makeLoad("B",{2});auto firstId=first.id,secondId=second.id;QVERIFY(service.addComponent(first,{0,0}).accepted);QVERIFY(service.addComponent(second,{100,0}).accepted);Container child{newId<ContainerTag>(),"Child",{}, {firstId}};auto childId=child.id;QVERIFY(service.createContainer(child).accepted);Container parent{newId<ContainerTag>(),"Parent",{}, {secondId}};auto parentId=parent.id;QVERIFY(service.createContainer(parent,{childId}).accepted);QCOMPARE(service.project().schematic.containers().at(childId).parent,std::optional<ContainerId>{parentId});QCOMPARE(service.project().schematic.containers().at(parentId).components.front(),secondId);QVERIFY(service.undo());QVERIFY(!service.project().schematic.containers().contains(parentId));QVERIFY(!service.project().schematic.containers().at(childId).parent);QVERIFY(service.redo());QCOMPARE(service.project().schematic.containers().at(childId).parent,std::optional<ContainerId>{parentId});}

void ApplicationTests::addsComponentsToAndDissolvesBlocks(){ProjectService service;HierarchicalBlock parent{newId<BlockTag>(),"Parent"};auto parentId=parent.id;QVERIFY(service.createBlock(parent).accepted);HierarchicalBlock child{newId<BlockTag>(),"Child",parentId};auto childId=child.id;QVERIFY(service.createBlock(child).accepted);auto load=makeLoad("Load",{2});auto loadId=load.id;QVERIFY(service.addComponent(load,{10,20},childId).accepted);QCOMPARE(service.project().blocks.at(childId).components.front(),loadId);QCOMPARE(service.analyze().blocks.at(childId).totalComponents,size_t(1));QCOMPARE(service.analyze().blocks.at(childId).poweredComponents,size_t(0));QVERIFY(service.deleteBlock(childId).accepted);QVERIFY(!service.project().blocks.contains(childId));QCOMPARE(service.project().blocks.at(parentId).components.front(),loadId);QVERIFY(service.undo());QVERIFY(service.project().blocks.contains(childId));}

void ApplicationTests::promotesContainerToBlockWithAutomaticPorts(){ProjectService service;auto source=makeSource("Source",{12}),converter=makeDcDcConverter("Converter",{5},{{{0},{0.8}}}),internalLoad=makeLoad("Internal",{1}),externalLoad=makeLoad("External",{2});auto converterId=converter.id,childLoadId=internalLoad.id;QVERIFY(service.addComponent(source,{0,0}).accepted);QVERIFY(service.addComponent(converter,{100,0}).accepted);QVERIFY(service.addComponent(internalLoad,{200,-50}).accepted);QVERIFY(service.addComponent(externalLoad,{300,0}).accepted);QVERIFY(service.dropConnection(*source.output,*converter.input,{100,0}).accepted);QVERIFY(service.dropConnection(*converter.output,*internalLoad.input,{200,-50}).accepted);QVERIFY(service.dropConnection(*converter.output,*externalLoad.input,{300,0}).accepted);Container child{newId<ContainerTag>(),"Child",{}, {childLoadId}};auto childId=child.id;QVERIFY(service.createContainer(child).accepted);Container parent{newId<ContainerTag>(),"Promoted",{}, {converterId}};auto parentId=parent.id;QVERIFY(service.createContainer(parent,{childId}).accepted);QVERIFY(service.mutate([&](Project&project){project.presentation.containers[parentId]={{42,84},7};return OperationResult{};}).accepted);auto profileId=newId<ProfileTag>();QVERIFY(service.createProfile(profileId,"Limits").accepted);auto profile=service.project().profiles.at(profileId);profile.containerLossMax[parentId]={3};QVERIFY(service.updateProfile(profile).accepted);auto promotion=service.promoteContainerToBlock(parentId);QVERIFY2(promotion.operation.accepted,promotion.operation.diagnostics.empty()?"":promotion.operation.diagnostics.front().message.c_str());QVERIFY(promotion.blockId);const auto blockId=*promotion.blockId;QVERIFY(!service.project().schematic.containers().contains(parentId));QVERIFY(service.project().schematic.containers().contains(childId));QVERIFY(!service.project().schematic.containers().at(childId).parent);const auto&block=service.project().blocks.at(blockId);QCOMPARE(block.components.front(),converterId);QCOMPARE(block.containers.front(),childId);QCOMPARE(block.ports.size(),size_t(2));QVERIFY(std::ranges::any_of(block.ports,[](const auto&p){return p.direction==PortDirection::Input;}));QVERIFY(std::ranges::any_of(block.ports,[](const auto&p){return p.direction==PortDirection::Output;}));QCOMPARE(service.project().presentation.blocks.at(blockId).position.x,42.0);QCOMPARE(service.project().profiles.at(profileId).blockLossMax.at(blockId).value,3.0);const auto preserved=block.ports.front().id;QVERIFY(service.synchronizeBlockPorts(blockId,false).accepted);QVERIFY(std::ranges::any_of(service.project().blocks.at(blockId).ports,[&](const auto&p){return p.id==preserved;}));QCOMPARE(service.analyze().blocks.at(blockId).totalComponents,size_t(2));QVERIFY(service.undo());QVERIFY(service.undo());QVERIFY(service.project().schematic.containers().contains(parentId));QVERIFY(!service.project().blocks.contains(blockId));}

void ApplicationTests::connectsSiblingBlockPortsInBothDirections() {
    ProjectService service;
    HierarchicalBlock producerBlock{newId<BlockTag>(), "Producer"};
    HierarchicalBlock consumerBlock{newId<BlockTag>(), "Consumer"};
    QVERIFY(service.createBlock(producerBlock).accepted);
    QVERIFY(service.createBlock(consumerBlock).accepted);
    auto converter = makeDcDcConverter("Converter", {3.3}, {{{0}, {0.9}}});
    auto load = makeLoad("Load", {1});
    QVERIFY(service.addComponent(converter, {0, 0}, producerBlock.id).accepted);
    QVERIFY(service.addComponent(load, {200, 0}, consumerBlock.id).accepted);
    QVERIFY(service.dropConnection(*converter.output, std::nullopt, {100, 0}).accepted);
    QVERIFY(service.dropConnection(*load.input, std::nullopt, {100, 0}).accepted);

    RailId producerRail, consumerRail;
    for (const auto& [railId, rail] : service.project().schematic.nets()) {
        if (rail.scope == producerBlock.id) producerRail = railId;
        if (rail.scope == consumerBlock.id) consumerRail = railId;
    }
    QVERIFY(!producerRail.empty());
    QVERIFY(!consumerRail.empty());
    QVERIFY(service.renameRail(producerRail, "P3V3_DIG").accepted);
    QVERIFY(service.renameRail(consumerRail, "P3V3_DIG").accepted);
    QVERIFY(service.addBlockPort(producerBlock.id, producerRail, PortDirection::Output, "P3V3_DIG").accepted);
    QVERIFY(service.addBlockPort(consumerBlock.id, consumerRail, PortDirection::Input, "P3V3_DIG").accepted);
    const auto output = service.project().blocks.at(producerBlock.id).ports.front().id;
    const auto input = service.project().blocks.at(consumerBlock.id).ports.front().id;

    QVERIFY(service.connectBlockPorts(producerBlock.id, output, consumerBlock.id, input).accepted);
    RailId parentRail;
    QVERIFY(std::ranges::any_of(service.project().schematic.nets(), [&](const auto& entry) {
        if (!entry.second.scope) parentRail = entry.first;
        return !entry.second.scope && std::ranges::any_of(entry.second.connections, [&](const auto& connection) {
            return connection.blockEndpointA == output && connection.blockEndpointB == input;
        });
    }));
    auto renamedOutput = service.project().blocks.at(producerBlock.id).ports.front();
    renamedOutput.name = "P3V3_MAIN";
    QVERIFY(service.updateBlockPort(producerBlock.id, renamedOutput).accepted);
    QCOMPARE(service.project().schematic.nets().at(producerRail).name, std::string("P3V3_MAIN"));
    QCOMPARE(resolvedRailIdentity(service.project(), parentRail), std::optional<std::string>{"P3V3_MAIN"});
    QVERIFY(service.undo());
    QVERIFY(service.undo());
    QVERIFY(service.connectBlockPorts(consumerBlock.id, input, producerBlock.id, output).accepted);
    QVERIFY(service.undo());

    QVERIFY(service.dropBlockPortConnection(consumerBlock.id, input, {300, 30}).accepted);
    const auto& nets = service.project().schematic.nets();
    const auto dangling = std::ranges::find_if(nets, [](const auto& entry) { return !entry.second.scope; });
    QVERIFY(dangling != nets.end());
    const auto pendingRail = dangling->first;
    const auto pendingEdge = dangling->second.connections.front().id;
    QVERIFY(service.renameRail(pendingRail, "Nom conservé").accepted);
    QVERIFY(service.connectBlockPorts(producerBlock.id, output, consumerBlock.id, input).accepted);
    const auto& connected = service.project().schematic.nets().at(pendingRail);
    QCOMPARE(connected.name, std::string("Nom conservé"));
    QCOMPARE(connected.connections.size(), size_t(1));
    QCOMPARE(connected.connections.front().id, pendingEdge);
    QVERIFY(!service.project().presentation.connections.at(pendingEdge).danglingB);
    QVERIFY(!service.connectBlockPorts(producerBlock.id, output, consumerBlock.id, input).accepted);
    QVERIFY(service.undo());
    QVERIFY(service.project().presentation.connections.at(pendingEdge).danglingB);

    QVERIFY(service.dropBlockPortConnection(producerBlock.id, output, {320, 30}).accepted);
    QVERIFY(service.connectBlockPorts(consumerBlock.id, input, producerBlock.id, output).accepted);
    QVERIFY(!service.project().schematic.nets().contains(pendingRail));
    const auto& joinedNets = service.project().schematic.nets();
    const auto joined = std::ranges::find_if(joinedNets, [](const auto& entry) { return !entry.second.scope; });
    QVERIFY(joined != joinedNets.end());
    QCOMPARE(joined->second.connections.size(), size_t(1));
    QCOMPARE(joined->second.connections.front().id, pendingEdge);
}

QTEST_APPLESS_MAIN(ApplicationTests)
#include "application_tests.moc"
