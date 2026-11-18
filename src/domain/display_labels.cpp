// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "domain/display_labels.h"

#include <algorithm>
#include <functional>
#include <set>

namespace pbt::domain {
namespace {
const Connection* findConnection(const Project& project,const ConnectionId& id,const Net** railOut=nullptr){
    for(const auto&[railId,rail]:project.schematic.nets()){
        (void)railId;
        for(const auto& connection:rail.connections)if(connection.id==id){if(railOut)*railOut=&rail;return &connection;}
    }
    return nullptr;
}
}

std::set<RailId> connectedRailGroup(const Project& project,
                                    const RailId& start) {
    if (!project.schematic.nets().contains(start)) return {};
    std::set<RailId> group;
    std::function<void(RailId)> collect = [&](RailId railId) {
        if (!group.insert(railId).second) return;
        const auto& rail = project.schematic.nets().at(railId);
        for (const auto& connection : rail.connections)
            for (const auto endpoint : {connection.blockEndpointA,
                                        connection.blockEndpointB}) {
                if (!endpoint) continue;
                for (const auto& [blockId, block] : project.blocks) {
                    (void)blockId;
                    const auto port = std::ranges::find_if(
                        block.ports, [&](const auto& candidate) {
                            return candidate.id == *endpoint;
                        });
                    if (port == block.ports.end()) continue;
                    collect(port->internalRail);
                    for (const auto& [otherId, other] :
                         project.schematic.nets())
                        for (const auto& otherConnection : other.connections)
                            if (otherConnection.blockEndpointA == *endpoint ||
                                otherConnection.blockEndpointB == *endpoint)
                                collect(otherId);
                }
            }
    };
    collect(start);
    return group;
}

std::optional<std::string> resolvedRailIdentity(const Project& project,
                                                const RailId& start) {
    const auto group = connectedRailGroup(project, start);
    if (group.empty()) return std::nullopt;
    for (const auto railId : group) {
        const auto& rail = project.schematic.nets().at(railId);
        for (const auto& connection : rail.connections)
            for (const auto endpoint : {connection.endpointA,
                                        connection.endpointB})
                if (endpoint &&
                    project.schematic.ports().at(*endpoint).direction ==
                        PortDirection::Output)
                    return rail.name;
    }
    const auto& fallback = project.schematic.nets().at(start).name;
    return fallback.empty() ? std::nullopt
                            : std::optional<std::string>{fallback};
}

std::string entityDisplayName(const Project& project,LimitEntity entity,const std::string& entityId){
    if(entity==LimitEntity::System)return "Système";
    if(entity==LimitEntity::Component){const auto found=project.schematic.components().find(ComponentId{entityId});return found==project.schematic.components().end()?"Composant absent":found->second.name;}
    if(entity==LimitEntity::Block){const auto found=project.blocks.find(BlockId{entityId});return found==project.blocks.end()?"Bloc absent":found->second.name;}
    const auto found=project.schematic.containers().find(ContainerId{entityId});return found==project.schematic.containers().end()?"Conteneur absent":found->second.name;
}

std::string connectionDisplayName(const Project& project,const ConnectionId& id){
    const Net* rail=nullptr;const auto* connection=findConnection(project,id,&rail);
    if(!connection||!rail)return "Connexion absente";
    std::string producer="Sortie absente",consumer="Entrée absente";
    for(const auto endpoint:{connection->endpointA,connection->endpointB})if(endpoint){
        const auto port=project.schematic.ports().find(*endpoint);if(port==project.schematic.ports().end())continue;
        const auto component=project.schematic.components().find(port->second.owner);if(component==project.schematic.components().end())continue;
        if(port->second.direction==PortDirection::Output)producer=component->second.name;else consumer=component->second.name;
    }
    for(const auto endpoint:{connection->blockEndpointA,connection->blockEndpointB})if(endpoint){
        for(const auto&[blockId,block]:project.blocks){
            const auto port=std::ranges::find_if(block.ports,[&](const auto&candidate){return candidate.id==*endpoint;});
            if(port==block.ports.end())continue;
            const auto label=block.name+" / "+port->name;
            const bool parentFace=rail->scope==block.parent;
            const bool produces=parentFace?(port->direction==PortDirection::Output):(port->direction==PortDirection::Input);
            if(produces)producer=label;else consumer=label;
            (void)blockId;
        }
    }
    return resolvedRailIdentity(project,rail->id).value_or(rail->name)+" — "+producer+" → "+consumer;
}
}
