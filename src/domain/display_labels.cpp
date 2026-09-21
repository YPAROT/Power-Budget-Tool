// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "domain/display_labels.h"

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

std::string entityDisplayName(const Project& project,LimitEntity entity,const std::string& entityId){
    if(entity==LimitEntity::System)return "Système";
    if(entity==LimitEntity::Component){const auto found=project.schematic.components().find(ComponentId{entityId});return found==project.schematic.components().end()?"Composant absent":found->second.name;}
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
    return rail->name+" — "+producer+" → "+consumer;
}
}
