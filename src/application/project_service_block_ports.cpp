// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "application/project_service.h"

#include <algorithm>
#include <utility>

namespace pbt::application {
namespace {

domain::OperationResult failure(std::string code, std::string message) {
    return {false, {{std::move(code), domain::Severity::Error, std::move(message), {}}}};
}

domain::OperationResult connectBlockInput(domain::Project& project, std::optional<domain::BlockId> scope,
                                          domain::BlockPortId output, domain::BlockPortId input,
                                          std::optional<domain::RailId> fixedRail = std::nullopt) {
    using namespace domain;
    struct Pending {
        RailId rail;
        Connection edge;
        int freeEnd;
    };
    std::optional<Pending> pendingInput, pendingOutput;
    auto outputRail = fixedRail;
    for (const auto& [railId, rail] : project.schematic.nets()) {
        if (rail.scope != scope) continue;
        for (const auto& edge : rail.connections) {
            const auto freeEnd = [&](BlockPortId port) -> std::optional<int> {
                if (edge.blockEndpointA == port && !edge.endpointB && !edge.blockEndpointB) return 1;
                if (edge.blockEndpointB == port && !edge.endpointA && !edge.blockEndpointA) return 0;
                return std::nullopt;
            };
            if (edge.blockEndpointA == input || edge.blockEndpointB == input) {
                const auto free = freeEnd(input);
                if (!free || pendingInput)
                    return failure("block.port.connected", "Le port d’entrée est déjà raccordé");
                pendingInput = Pending{railId, edge, *free};
            }
            if (edge.blockEndpointA == output || edge.blockEndpointB == output) {
                if (outputRail && *outputRail != railId)
                    return failure("block.port.scope", "Le port producteur est raccordé à plusieurs rails");
                outputRail = railId;
                if (!pendingOutput)
                    if (const auto free = freeEnd(output)) pendingOutput = Pending{railId, edge, *free};
            }
        }
    }

    auto railId = outputRail ? *outputRail : pendingInput ? pendingInput->rail : RailId{};
    if (railId.empty()) {
        auto rail = makeNet("");
        railId = rail.id;
        rail.scope = scope;
        auto added = project.schematic.addNet(std::move(rail));
        if (!added.accepted) return added;
    }
    const auto pending = pendingInput ? pendingInput : pendingOutput;
    if (!pending) {
        Connection edge{newId<ConnectionTag>()};
        edge.blockEndpointA = output;
        edge.blockEndpointB = input;
        return project.schematic.addConnection(railId, std::move(edge));
    }

    auto edge = pending->edge;
    (pending->freeEnd == 0 ? edge.blockEndpointA : edge.blockEndpointB) = pendingInput ? output : input;
    auto result = project.schematic.removeConnection(pending->rail, edge.id);
    if (!result.accepted) return result;
    result = project.schematic.addConnection(railId, edge);
    if (!result.accepted) return result;
    auto& layout = project.presentation.connections[edge.id];
    (pending->freeEnd == 0 ? layout.danglingA : layout.danglingB).reset();
    if (pendingInput && pendingOutput) {
        const auto redundant = pendingOutput->edge.id;
        result = project.schematic.removeConnection(pendingOutput->rail, redundant);
        if (!result.accepted) return result;
        project.presentation.connections.erase(redundant);
        for (auto& [scenarioId, chart] : project.presentation.scenarioCharts)
            chart.entities.erase({PowerSeriesEntity::Connection, redundant.value()});
    }
    if (pending->rail != railId && project.schematic.nets().at(pending->rail).connections.empty()) {
        const bool published = std::ranges::any_of(project.blocks, [&](const auto& entry) {
            return std::ranges::any_of(entry.second.ports, [&](const auto& port) {
                return port.internalRail == pending->rail;
            });
        });
        if (!published) {
            result = project.schematic.removeNet(pending->rail);
            if (!result.accepted) return result;
            project.presentation.rails.erase(pending->rail);
            for (auto& [scenarioId, chart] : project.presentation.scenarioCharts)
                chart.entities.erase({PowerSeriesEntity::Rail, pending->rail.value()});
        }
    }
    return result;
}

} // namespace

domain::OperationResult ProjectService::moveBlockPort(
    const domain::BlockId& blockId, const domain::BlockPortId& portId, bool up) {
    const auto block = project_.blocks.find(blockId);
    if (block == project_.blocks.end())
        return failure("block.missing", "Bloc absent");
    const auto& ports = block->second.ports;
    const auto selected = std::ranges::find(ports, portId, &domain::BlockPort::id);
    if (selected == ports.end())
        return failure("block.port.missing", "Port de bloc absent");

    const auto index = std::distance(ports.begin(), selected);
    const int step = up ? -1 : 1;
    for (auto next = index + step; next >= 0 && next < std::ssize(ports); next += step) {
        if (ports[next].direction != selected->direction) continue;
        return mutate([&](domain::Project& project) {
            auto& reordered = project.blocks.at(blockId).ports;
            std::swap(reordered[index], reordered[next]);
            return domain::OperationResult{};
        });
    }
    return {};
}

domain::OperationResult ProjectService::dropBlockPortConnection(
    const domain::BlockId& blockId, const domain::BlockPortId& portId, domain::Point position) {
    return mutate([&](domain::Project& project) -> domain::OperationResult {
        using namespace domain;
        const auto block = project.blocks.find(blockId);
        if (block == project.blocks.end())
            return failure("block.missing", "Bloc absent");
        const auto port = std::ranges::find_if(block->second.ports, [&](const auto& candidate) {
            return candidate.id == portId;
        });
        if (port == block->second.ports.end())
            return failure("block.port.missing", "Port de bloc absent");

        RailId railId;
        for (const auto& [id, rail] : project.schematic.nets()) {
            if (rail.scope != block->second.parent) continue;
            for (const auto& edge : rail.connections) {
                const bool startsAtPort = edge.blockEndpointA == portId;
                if (!startsAtPort && edge.blockEndpointB != portId) continue;
                if (port->direction == PortDirection::Output) {
                    railId = id;
                    continue;
                }
                const bool connected = startsAtPort ? edge.endpointB || edge.blockEndpointB
                                                    : edge.endpointA || edge.blockEndpointA;
                if (connected)
                    return failure("block.port.connected", "Ce port d’entrée est déjà raccordé");
                auto& layout = project.presentation.connections[edge.id];
                (startsAtPort ? layout.danglingB : layout.danglingA) = position;
                return {};
            }
        }
        if (railId.empty()) {
            auto rail = makeNet("");
            rail.scope = block->second.parent;
            railId = rail.id;
            auto added = project.schematic.addNet(std::move(rail));
            if (!added.accepted) return added;
        }
        Connection edge{newId<ConnectionTag>()};
        edge.blockEndpointA = portId;
        auto added = project.schematic.addConnection(railId, edge);
        if (added.accepted)
            project.presentation.connections[edge.id].danglingB = position;
        return added;
    });
}

domain::OperationResult ProjectService::connectBlockPorts(
    const domain::BlockId& firstBlockId, const domain::BlockPortId& firstPortId,
    const domain::BlockId& secondBlockId, const domain::BlockPortId& secondPortId) {
    return mutate([&](domain::Project& project) {
        using namespace domain;
        if (firstBlockId == secondBlockId || firstPortId == secondPortId ||
            !project.blocks.contains(firstBlockId) || !project.blocks.contains(secondBlockId))
            return failure("block.port.connection.invalid", "Ports ou blocs invalides");
        const auto& firstBlock = project.blocks.at(firstBlockId);
        const auto& secondBlock = project.blocks.at(secondBlockId);
        const auto first = std::ranges::find_if(firstBlock.ports, [&](const auto& port) { return port.id == firstPortId; });
        const auto second = std::ranges::find_if(secondBlock.ports, [&](const auto& port) { return port.id == secondPortId; });
        if (first == firstBlock.ports.end() || second == secondBlock.ports.end())
            return failure("block.port.missing", "Port de bloc absent");

        const auto connectParentInput = [&](const HierarchicalBlock& parent,
                                            const BlockPort& parentPort,
                                            const BlockPort& childPort) -> OperationResult {
            if (parentPort.direction != PortDirection::Input || childPort.direction != PortDirection::Input)
                return failure("block.port.direction", "Le relais d’alimentation nécessite deux ports d’entrée");
            const auto rail = project.schematic.nets().find(parentPort.internalRail);
            if (rail == project.schematic.nets().end() || rail->second.scope != parent.id)
                return failure("block.port.scope", "Le rail interne du port parent est absent");
            return connectBlockInput(project, parent.id, parentPort.id, childPort.id, rail->first);
        };
        if (secondBlock.parent == firstBlockId)
            return connectParentInput(firstBlock, *first, *second);
        if (firstBlock.parent == secondBlockId)
            return connectParentInput(secondBlock, *second, *first);
        if (firstBlock.parent != secondBlock.parent)
            return failure("block.port.scope", "Les deux blocs ne sont pas visibles dans la même portée");
        if (first->direction == second->direction)
            return failure("block.port.direction", "Deux ports de bloc de même direction ne peuvent pas être raccordés");

        const auto& output = first->direction == PortDirection::Output ? *first : *second;
        const auto& input = first->direction == PortDirection::Input ? *first : *second;
        return connectBlockInput(project, firstBlock.parent, output.id, input.id);
    });
}

} // namespace pbt::application
