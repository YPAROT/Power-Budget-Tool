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

} // namespace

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
        if (firstBlock.parent != secondBlock.parent)
            return failure("block.port.scope", "Les deux blocs ne sont pas visibles dans la même portée");
        const auto first = std::ranges::find_if(firstBlock.ports, [&](const auto& port) { return port.id == firstPortId; });
        const auto second = std::ranges::find_if(secondBlock.ports, [&](const auto& port) { return port.id == secondPortId; });
        if (first == firstBlock.ports.end() || second == secondBlock.ports.end())
            return failure("block.port.missing", "Port de bloc absent");
        if (first->direction == second->direction)
            return failure("block.port.direction", "Deux ports de bloc de même direction ne peuvent pas être raccordés");

        const auto alreadyConnected = [&](const BlockPortId& portId) {
            for (const auto& [railId, rail] : project.schematic.nets()) {
                (void)railId;
                if (rail.scope != firstBlock.parent) continue;
                for (const auto& connection : rail.connections)
                    if (connection.blockEndpointA == portId || connection.blockEndpointB == portId)
                        return true;
            }
            return false;
        };
        if (alreadyConnected(firstPortId) || alreadyConnected(secondPortId))
            return failure("block.port.connected", "Un des ports est déjà raccordé au niveau parent");

        auto rail = makeNet("");
        rail.scope = firstBlock.parent;
        const auto railId = rail.id;
        auto result = project.schematic.addNet(std::move(rail));
        if (!result.accepted) return result;
        Connection connection{newId<ConnectionTag>()};
        if (first->direction == PortDirection::Output) {
            connection.blockEndpointA = firstPortId;
            connection.blockEndpointB = secondPortId;
        } else {
            connection.blockEndpointA = secondPortId;
            connection.blockEndpointB = firstPortId;
        }
        return project.schematic.addConnection(railId, std::move(connection));
    });
}

} // namespace pbt::application
