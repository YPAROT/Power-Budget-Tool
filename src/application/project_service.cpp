// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "application/project_service.h"

#include <algorithm>

namespace pbt::application {
namespace {

using namespace domain;

Diagnostic error(std::string code, std::string message, std::string entity = {}) {
    return {std::move(code), Severity::Error, std::move(message), std::move(entity)};
}

class StateCommand final : public Command {
public:
    StateCommand(Project before, Project after)
        : before_(std::move(before)), after_(std::move(after)) {}

    OperationResult apply(Project& project) override {
        project = after_;
        return OperationResult{};
    }

    void undo(Project& project) override { project = before_; }

private:
    Project before_;
    Project after_;
};

} // namespace

void ProjectService::replaceProject(Project project,bool modified) {
    project_ = std::move(project);
    undo_.clear();
    redo_.clear();
    modified_=modified;
    ++changeSerial_;
}

OperationResult ProjectService::mutate(const std::function<OperationResult(Project&)>& mutation) {
    auto next = project_;
    auto result = mutation(next);
    if (!result.accepted) return result;
    return execute(std::make_unique<StateCommand>(project_, std::move(next)));
}

OperationResult ProjectService::addComponent(Component component, Point position) {
    return mutate([component = std::move(component), position](Project& project) {
        const auto id = component.id;
        auto result = project.schematic.addComponent(component);
        if (!result.accepted) return result;
        project.presentation.components[id] = {position};
        for (auto& [modeId, mode] : project.modes) {
            (void)modeId;
            mode.states[id] = true;
        }
        return validateModes(project);
    });
}

OperationResult ProjectService::deleteComponent(const ComponentId& id){return mutate([&](Project& project){if(!project.schematic.components().contains(id))return OperationResult{false,{error("component.missing","Composant absent",id.value())}};std::vector<ConnectionId> removedConnections;for(const auto&[railId,rail]:project.schematic.nets()){(void)railId;for(const auto& connection:rail.connections){auto belongs=[&](const std::optional<PortId>& endpoint){return endpoint&&project.schematic.ports().at(*endpoint).owner==id;};if(belongs(connection.endpointA)||belongs(connection.endpointB))removedConnections.push_back(connection.id);}}auto result=project.schematic.removeComponent(id);if(!result.accepted)return result;project.presentation.components.erase(id);for(auto connectionId:removedConnections)project.presentation.connections.erase(connectionId);std::erase_if(project.presentation.rails,[&](const auto& entry){return!project.schematic.nets().contains(entry.first);});for(auto&[scenarioId,layout]:project.presentation.scenarioCharts){(void)scenarioId;std::erase_if(layout.entities,[&](const auto& entry){const auto& key=entry.first;if((key.entity==PowerSeriesEntity::Component||key.entity==PowerSeriesEntity::Source)&&key.entityId==id.value())return true;if(key.entity==PowerSeriesEntity::Connection)return std::ranges::any_of(removedConnections,[&](const auto& removed){return removed.value()==key.entityId;});return key.entity==PowerSeriesEntity::Rail&&!project.schematic.nets().contains(RailId{key.entityId});});}for(auto&[modeId,mode]:project.modes){(void)modeId;mode.states.erase(id);}for(auto&[profileId,profile]:project.profiles){(void)profileId;profile.sourceCurrentMax.erase(id);profile.sourcePowerMax.erase(id);profile.componentLossMax.erase(id);}auto modeValidation=validateModes(project);if(!modeValidation.accepted)return modeValidation;return validateProfiles(project);});}

OperationResult ProjectService::addConnection(Net net, const PortId& producer, const PortId& consumer) {
    return mutate([net = std::move(net), producer, consumer](Project& project) {
        const auto id = net.id;
        auto result = project.schematic.addNet(net);
        if (result.accepted) result = project.schematic.addConnection(id, {newId<ConnectionTag>(), producer, consumer});
        return result;
    });
}

OperationResult ProjectService::deleteNet(const NetId& id) {
    return mutate([&](Project& project) {
        if(!project.schematic.nets().contains(id))return OperationResult{false,{error("rail.missing","Rail absent",id.value())}};
        std::vector<ConnectionId> connections;for(const auto& connection:project.schematic.nets().at(id).connections)connections.push_back(connection.id);
        auto result = project.schematic.removeNet(id);
        if (result.accepted) {
            for (const auto& connectionId : connections) project.presentation.connections.erase(connectionId);
            project.presentation.rails.erase(id);
            for(auto&[scenarioId,layout]:project.presentation.scenarioCharts){(void)scenarioId;std::erase_if(layout.entities,[&](const auto& entry){if(entry.first.entity==PowerSeriesEntity::Rail&&entry.first.entityId==id.value())return true;if(entry.first.entity!=PowerSeriesEntity::Connection)return false;return std::ranges::any_of(connections,[&](const auto& connection){return connection.value()==entry.first.entityId;});});}
        }
        return result;
    });
}

OperationResult ProjectService::renameRail(const RailId& id,std::string label){return mutate([&](Project& project){return project.schematic.renameNet(id,std::move(label));});}

OperationResult ProjectService::setRailLabelPosition(const RailId& id,Point position){return mutate([&](Project& project){if(!project.schematic.nets().contains(id))return OperationResult{false,{error("rail.missing","Rail absent",id.value())}};project.presentation.rails[id].labelPosition=position;return OperationResult{};});}

OperationResult ProjectService::setConnectionWaypoints(const ConnectionId& connectionId, std::vector<Point> waypoints) {
    return mutate([&](Project& project) {
        bool found=false;for(const auto&[id,rail]:project.schematic.nets()){(void)id;found|=std::ranges::any_of(rail.connections,[&](const auto& c){return c.id==connectionId;});}
        if(!found)return OperationResult{false,{error("connection.missing","Connexion absente",connectionId.value())}};
        project.presentation.connections[connectionId].waypoints = std::move(waypoints);
        return OperationResult{};
    });
}

OperationResult ProjectService::dropConnection(const PortId& start, std::optional<PortId> target,
                                               Point dropPosition) {
    const auto existingPort=project_.schematic.ports().find(start);
    if(existingPort!=project_.schematic.ports().end()&&existingPort->second.direction==PortDirection::Input)
        for(const auto&[railId,rail]:project_.schematic.nets()){(void)railId;for(const auto& connection:rail.connections){if(connection.endpointA==start)return dropEndpoint(connection.id,0,target,dropPosition);if(connection.endpointB==start)return dropEndpoint(connection.id,1,target,dropPosition);}}
    return mutate([&](Project& project) {
        const auto startPort = project.schematic.ports().find(start);
        if (startPort == project.schematic.ports().end()) return OperationResult{false,{error("port.missing","Port absent",start.value())}};
        std::optional<PortId> other;
        if(target){auto found=project.schematic.ports().find(*target);if(found!=project.schematic.ports().end()&&found->second.direction!=startPort->second.direction)other=*target;}
        NetId railId;
        const auto output=startPort->second.direction==PortDirection::Output?std::optional<PortId>{start}:other;
        if(output)for(const auto&[id,rail]:project.schematic.nets())for(const auto& c:rail.connections)if(c.endpointA==output||c.endpointB==output)railId=id;
        if(railId.empty()){auto rail=makeNet("");railId=rail.id;auto r=project.schematic.addNet(rail);if(!r.accepted)return r;}
        Connection connection{newId<ConnectionTag>(),start,other};
        auto r=project.schematic.addConnection(railId,connection);
        if(!r.accepted){connection.endpointB.reset();r=project.schematic.addConnection(railId,connection);}
        if(!r.accepted)return r;
        auto& layout=project.presentation.connections[connection.id];
        if(!connection.endpointB)layout.danglingB=dropPosition;
        return OperationResult{};
    });
}

OperationResult ProjectService::dropEndpoint(const ConnectionId& connectionId, int endpoint,
                                             std::optional<PortId> target, Point position) {
    return mutate([&](Project& project) {
        NetId oldRail;
        Connection updated;
        for (const auto& [id, rail] : project.schematic.nets()) {
            for (const auto& connection : rail.connections) {
                if (connection.id == connectionId) { oldRail = id; updated = connection; }
            }
        }
        if (oldRail.empty()) return OperationResult{false, {error("connection.missing", "Connexion absente", connectionId.value())}};
        auto accepted = target;
        if (accepted && !project.schematic.ports().contains(*accepted)) accepted.reset();
        const auto other = endpoint == 0 ? updated.endpointB : updated.endpointA;
        if (accepted && other && project.schematic.ports().at(*accepted).direction == project.schematic.ports().at(*other).direction) accepted.reset();
        if (endpoint == 0) updated.endpointA = accepted; else updated.endpointB = accepted;
        project.schematic.removeConnection(oldRail, connectionId);

        NetId destination;
        std::optional<PortId> output;
        for (const auto candidate : {updated.endpointA, updated.endpointB}) {
            if (candidate && project.schematic.ports().at(*candidate).direction == PortDirection::Output) output = candidate;
        }
        if (output) {
            for (const auto& [id, rail] : project.schematic.nets()) {
                for (const auto& connection : rail.connections) {
                    if (connection.endpointA == output || connection.endpointB == output) destination = id;
                }
            }
        }
        if (destination.empty()) {
            bool oldCompatible = true;
            if (output) {
                for (const auto& connection : project.schematic.nets().at(oldRail).connections) {
                    for (const auto candidate : {connection.endpointA, connection.endpointB}) {
                        if (candidate && project.schematic.ports().at(*candidate).direction == PortDirection::Output && candidate != output) oldCompatible = false;
                    }
                }
            }
            if (oldCompatible) destination = oldRail;
            else {
                auto rail = makeNet("");
                destination = rail.id;
                if (auto added = project.schematic.addNet(rail); !added.accepted) return added;
            }
        }
        auto result = project.schematic.addConnection(destination, updated);
        if (!result.accepted) {
            accepted.reset();
            if (endpoint == 0) updated.endpointA.reset(); else updated.endpointB.reset();
            destination = oldRail;
            result = project.schematic.addConnection(destination, updated);
        }
        if (!result.accepted) return result;
        if (destination != oldRail && project.schematic.nets().at(oldRail).connections.empty()) {
            project.schematic.removeNet(oldRail);
            project.presentation.rails.erase(oldRail);
            for(auto&[scenarioId,layout]:project.presentation.scenarioCharts){(void)scenarioId;std::erase_if(layout.entities,[&](const auto& entry){return entry.first.entity==PowerSeriesEntity::Rail&&entry.first.entityId==oldRail.value();});}
        }
        auto& dangling = endpoint == 0 ? project.presentation.connections[connectionId].danglingA
                                       : project.presentation.connections[connectionId].danglingB;
        if (accepted) dangling.reset(); else dangling = position;
        return OperationResult{};
    });
}

OperationResult ProjectService::deleteConnection(const ConnectionId& connectionId){return mutate([&](Project& project){for(const auto&[id,rail]:project.schematic.nets())if(std::ranges::any_of(rail.connections,[&](const auto& c){return c.id==connectionId;})){auto r=project.schematic.removeConnection(id,connectionId);if(!r.accepted)return r;project.presentation.connections.erase(connectionId);for(auto&[scenarioId,layout]:project.presentation.scenarioCharts){(void)scenarioId;layout.entities.erase({PowerSeriesEntity::Connection,connectionId.value()});}if(project.schematic.nets().at(id).connections.empty()){project.schematic.removeNet(id);project.presentation.rails.erase(id);for(auto&[scenarioId,layout]:project.presentation.scenarioCharts){(void)scenarioId;layout.entities.erase({PowerSeriesEntity::Rail,id.value()});}}return OperationResult{};}return OperationResult{false,{error("connection.missing","Connexion absente",connectionId.value())}};});}

OperationResult ProjectService::updateComponent(Component component, std::optional<ModeId> modeId,
                                                std::optional<bool> contextualEnabled) {
    return mutate([component = std::move(component), modeId, contextualEnabled](Project& project) mutable {
        const auto current = project.schematic.components().find(component.id);
        if (current == project.schematic.components().end()) {
            return OperationResult{false, {error("component.missing", "Composant absent", component.id.value())}};
        }
        if (modeId) {
            const auto mode = project.modes.find(*modeId);
            if (mode == project.modes.end()) {
                return OperationResult{false, {error("mode.missing", "Mode absent", modeId->value())}};
            }
            if (!mode->second.states.contains(component.id)) {
                return OperationResult{false, {error("mode.incomplete", "État de composant absent du mode", modeId->value())}};
            }
            component.enabled = current->second.enabled;
        } else if (contextualEnabled) {
            component.enabled = *contextualEnabled;
        }
        auto result = project.schematic.updateComponent(component);
        if (!result.accepted) return result;
        if (modeId && contextualEnabled) project.modes.at(*modeId).states[component.id] = *contextualEnabled;
        return validateModes(project);
    });
}

OperationResult ProjectService::createMode(ModeId id, std::string name, std::optional<ModeId> sourceMode) {
    return mutate([id = std::move(id), name = std::move(name), sourceMode](Project& project) {
        if (id.empty() || project.modes.contains(id)) {
            return OperationResult{false, {error("mode.id", "Identifiant de mode invalide", id.value())}};
        }
        OperatingMode mode{id, std::move(name)};
        if (sourceMode) {
            const auto source = project.modes.find(*sourceMode);
            if (source == project.modes.end()) {
                return OperationResult{false, {error("mode.missing", "Mode source absent", sourceMode->value())}};
            }
            mode.states = source->second.states;
        } else {
            for (const auto& [componentId, component] : project.schematic.components()) {
                mode.states[componentId] = component.enabled;
            }
        }
        project.modes.emplace(id, std::move(mode));
        return validateModes(project);
    });
}

OperationResult ProjectService::renameMode(const ModeId& id, std::string name) {
    return mutate([&](Project& project) {
        const auto mode = project.modes.find(id);
        if (mode == project.modes.end()) {
            return OperationResult{false, {error("mode.missing", "Mode absent", id.value())}};
        }
        mode->second.name = std::move(name);
        return OperationResult{};
    });
}

OperationResult ProjectService::setComponentEnabled(const ComponentId& componentId, bool enabled,
                                                     std::optional<ModeId> modeId) {
    return mutate([&](Project& project) {
        const auto component = project.schematic.components().find(componentId);
        if (component == project.schematic.components().end()) {
            return OperationResult{false, {error("component.missing", "Composant absent", componentId.value())}};
        }
        if (!modeId) {
            auto updated = component->second;
            updated.enabled = enabled;
            return project.schematic.updateComponent(std::move(updated));
        }
        const auto mode = project.modes.find(*modeId);
        if (mode == project.modes.end()) {
            return OperationResult{false, {error("mode.missing", "Mode absent", modeId->value())}};
        }
        if (!mode->second.states.contains(componentId)) {
            return OperationResult{false, {error("mode.incomplete", "État de composant absent du mode", modeId->value())}};
        }
        mode->second.states[componentId] = enabled;
        return validateModes(project);
    });
}

OperationResult ProjectService::deleteMode(const ModeId& id, bool deleteReferencingScenarios) {
    return mutate([&](Project& project) {
        if (!project.modes.contains(id)) {
            return OperationResult{false, {error("mode.missing", "Mode absent", id.value())}};
        }
        std::vector<ScenarioId> referencedBy;
        for (const auto& [scenarioId, scenario] : project.scenarios) {
            if (std::ranges::any_of(scenario.timeline, [&](const auto& item) { return std::visit([&](const auto& value){using T=std::decay_t<decltype(value)>;if constexpr(std::is_same_v<T,TimelineSegment>)return value.mode==id;else return std::ranges::any_of(value.segments,[&](const auto& segment){return segment.mode==id;});},item); })) {
                referencedBy.push_back(scenarioId);
            }
        }
        if (!referencedBy.empty() && !deleteReferencingScenarios) {
            return OperationResult{false, {error("mode.referenced", "Mode référencé par un scénario", id.value())}};
        }
        if (deleteReferencingScenarios) {
            for (const auto& scenarioId : referencedBy) {
                project.scenarios.erase(scenarioId);
                project.presentation.scenarioCharts.erase(scenarioId);
            }
        }
        project.modes.erase(id);
        return validateModes(project);
    });
}

OperationResult ProjectService::createScenario(ScenarioId id,std::string name,double marginFactor){return mutate([id=std::move(id),name=std::move(name),marginFactor](Project& project){if(id.empty()||project.scenarios.contains(id))return OperationResult{false,{error("scenario.id","Identifiant de scénario invalide",id.value())}};project.scenarios.emplace(id,OperationalScenario{id,std::move(name),marginFactor,{}});return validateScenarios(project);});}

OperationResult ProjectService::renameScenario(const ScenarioId& id,std::string name){return mutate([&](Project& project){auto scenario=project.scenarios.find(id);if(scenario==project.scenarios.end())return OperationResult{false,{error("scenario.missing","Scénario absent",id.value())}};scenario->second.name=std::move(name);return OperationResult{};});}

OperationResult ProjectService::setScenarioMargin(const ScenarioId& id,double marginFactor){return mutate([&](Project& project){auto scenario=project.scenarios.find(id);if(scenario==project.scenarios.end())return OperationResult{false,{error("scenario.missing","Scénario absent",id.value())}};scenario->second.marginFactor=marginFactor;return validateScenarios(project);});}

OperationResult ProjectService::addScenarioSegment(const ScenarioId& id,ModeId mode,DurationS duration,std::optional<std::size_t> index){return mutate([&](Project& project){auto scenario=project.scenarios.find(id);if(scenario==project.scenarios.end())return OperationResult{false,{error("scenario.missing","Scénario absent",id.value())}};auto position=index.value_or(scenario->second.timeline.size());if(position>scenario->second.timeline.size())return OperationResult{false,{error("scenario.segment.index","Position de segment invalide",id.value())}};scenario->second.timeline.insert(scenario->second.timeline.begin()+static_cast<std::ptrdiff_t>(position),TimelineSegment{mode,duration});return validateScenarios(project);});}

OperationResult ProjectService::updateScenarioSegment(const ScenarioId& id,std::size_t index,ModeId mode,DurationS duration){return mutate([&](Project& project){auto scenario=project.scenarios.find(id);if(scenario==project.scenarios.end()||index>=scenario->second.timeline.size()||!std::holds_alternative<TimelineSegment>(scenario->second.timeline[index]))return OperationResult{false,{error("scenario.segment.missing","Segment absent",id.value())}};scenario->second.timeline[index]=TimelineSegment{mode,duration};return validateScenarios(project);});}

OperationResult ProjectService::moveScenarioSegment(const ScenarioId& id,std::size_t from,std::size_t to){return mutate([&](Project& project){auto scenario=project.scenarios.find(id);if(scenario==project.scenarios.end()||from>=scenario->second.timeline.size()||to>=scenario->second.timeline.size())return OperationResult{false,{error("scenario.segment.missing","Segment absent",id.value())}};if(from==to)return OperationResult{};auto segment=scenario->second.timeline[from];scenario->second.timeline.erase(scenario->second.timeline.begin()+static_cast<std::ptrdiff_t>(from));scenario->second.timeline.insert(scenario->second.timeline.begin()+static_cast<std::ptrdiff_t>(to),segment);return OperationResult{};});}

OperationResult ProjectService::removeScenarioSegment(const ScenarioId& id,std::size_t index){return mutate([&](Project& project){auto scenario=project.scenarios.find(id);if(scenario==project.scenarios.end()||index>=scenario->second.timeline.size())return OperationResult{false,{error("scenario.segment.missing","Segment absent",id.value())}};scenario->second.timeline.erase(scenario->second.timeline.begin()+static_cast<std::ptrdiff_t>(index));return OperationResult{};});}

OperationResult ProjectService::createScenarioRepeatBlock(const ScenarioId& id,std::size_t first,std::size_t count,std::size_t repetitions){return mutate([&](Project& project){auto scenario=project.scenarios.find(id);if(scenario==project.scenarios.end())return OperationResult{false,{error("scenario.missing","Scénario absent",id.value())}};if(count==0||repetitions==0||first>scenario->second.timeline.size()||count>scenario->second.timeline.size()-first)return OperationResult{false,{error("scenario.repeat.invalid","Bloc répété invalide",id.value())}};TimelineRepeatBlock block;block.repetitions=repetitions;for(std::size_t i=0;i<count;++i){const auto& item=scenario->second.timeline[first+i];if(!std::holds_alternative<TimelineSegment>(item))return OperationResult{false,{error("scenario.repeat.nested","Les blocs répétés ne peuvent pas être imbriqués",id.value())}};block.segments.push_back(std::get<TimelineSegment>(item));}auto begin=scenario->second.timeline.begin()+static_cast<std::ptrdiff_t>(first);auto end=begin+static_cast<std::ptrdiff_t>(count);scenario->second.timeline.erase(begin,end);scenario->second.timeline.insert(scenario->second.timeline.begin()+static_cast<std::ptrdiff_t>(first),std::move(block));return validateScenarios(project);});}

OperationResult ProjectService::setScenarioRepeatCount(const ScenarioId& id,std::size_t index,std::size_t repetitions){return mutate([&](Project& project){auto scenario=project.scenarios.find(id);if(scenario==project.scenarios.end()||index>=scenario->second.timeline.size()||!std::holds_alternative<TimelineRepeatBlock>(scenario->second.timeline[index])||repetitions==0)return OperationResult{false,{error("scenario.repeat.invalid","Bloc répété invalide",id.value())}};std::get<TimelineRepeatBlock>(scenario->second.timeline[index]).repetitions=repetitions;return OperationResult{};});}

OperationResult ProjectService::dissolveScenarioRepeatBlock(const ScenarioId& id,std::size_t index){return mutate([&](Project& project){auto scenario=project.scenarios.find(id);if(scenario==project.scenarios.end()||index>=scenario->second.timeline.size()||!std::holds_alternative<TimelineRepeatBlock>(scenario->second.timeline[index]))return OperationResult{false,{error("scenario.repeat.missing","Bloc répété absent",id.value())}};auto segments=std::get<TimelineRepeatBlock>(scenario->second.timeline[index]).segments;auto position=scenario->second.timeline.begin()+static_cast<std::ptrdiff_t>(index);position=scenario->second.timeline.erase(position);for(auto it=segments.rbegin();it!=segments.rend();++it)position=scenario->second.timeline.insert(position,*it);return OperationResult{};});}

OperationResult ProjectService::deleteScenario(const ScenarioId& id){return mutate([&](Project& project){if(!project.scenarios.erase(id))return OperationResult{false,{error("scenario.missing","Scénario absent",id.value())}};project.presentation.scenarioCharts.erase(id);return OperationResult{};});}

OperationResult ProjectService::setPowerEntityStyle(const ScenarioId& scenarioId,PowerEntityKey key,PowerEntityStyle style){return mutate([&](Project& project){if(!project.scenarios.contains(scenarioId))return OperationResult{false,{error("scenario.missing","Scénario absent",scenarioId.value())}};auto validEntity=[&]{switch(key.entity){case PowerSeriesEntity::System:return key.entityId.empty();case PowerSeriesEntity::Source:{auto id=ComponentId{key.entityId};return project.schematic.components().contains(id)&&std::holds_alternative<SourceSpec>(project.schematic.components().at(id).spec);}case PowerSeriesEntity::Component:return project.schematic.components().contains(ComponentId{key.entityId});case PowerSeriesEntity::Container:return project.schematic.containers().contains(ContainerId{key.entityId});case PowerSeriesEntity::Rail:return project.schematic.nets().contains(RailId{key.entityId});case PowerSeriesEntity::Connection:for(const auto&[railId,rail]:project.schematic.nets()){(void)railId;for(const auto& connection:rail.connections)if(connection.id.value()==key.entityId&&connection.endpointA&&connection.endpointB)return true;}return false;}return false;};if(!validEntity()||style.color.red<0||style.color.red>255||style.color.green<0||style.color.green>255||style.color.blue<0||style.color.blue>255)return OperationResult{false,{error("chart.entity.invalid","Entité d'analyse invalide",key.entityId)}};project.presentation.scenarioCharts[scenarioId].entities[std::move(key)]=style;return OperationResult{};});}
OperationResult ProjectService::setPowerMetricVisible(const ScenarioId& scenarioId,PowerSeriesMetric metric,bool visible){return mutate([&](Project& project){if(!project.scenarios.contains(scenarioId))return OperationResult{false,{error("scenario.missing","Scénario absent",scenarioId.value())}};auto& layout=project.presentation.scenarioCharts[scenarioId];switch(metric){case PowerSeriesMetric::Input:layout.showInput=visible;break;case PowerSeriesMetric::Output:layout.showOutput=visible;break;case PowerSeriesMetric::Loss:layout.showLoss=visible;break;case PowerSeriesMetric::Power:return OperationResult{false,{error("chart.metric.invalid","Mesure globale invalide")}};}return OperationResult{};});}

OperationResult ProjectService::createProfile(ProfileId id,std::string name){return mutate([id=std::move(id),name=std::move(name)](Project& project){if(id.empty()||project.profiles.contains(id))return OperationResult{false,{error("profile.id","Identifiant de profil invalide",id.value())}};project.profiles.emplace(id,AnalysisProfile{id,std::move(name)});return validateProfiles(project);});}

OperationResult ProjectService::updateProfile(AnalysisProfile profile){return mutate([profile=std::move(profile)](Project& project)mutable{if(!project.profiles.contains(profile.id))return OperationResult{false,{error("profile.missing","Profil absent",profile.id.value())}};project.profiles[profile.id]=std::move(profile);return validateProfiles(project);});}

OperationResult ProjectService::deleteProfile(const ProfileId& id){return mutate([&](Project& project){if(!project.profiles.erase(id))return OperationResult{false,{error("profile.missing","Profil absent",id.value())}};return OperationResult{};});}

OperationResult ProjectService::createSnapshot(SnapshotId id,std::string name,std::string timestamp,std::string comment,std::optional<ProfileId> profile){return mutate([&](Project& project){if(id.empty()||name.empty()||std::ranges::any_of(project.snapshots,[&](const auto& snapshot){return snapshot.id==id;}))return OperationResult{false,{error("snapshot.invalid","Instantané invalide",id.value())}};if(profile&&!project.profiles.contains(*profile))return OperationResult{false,{error("profile.missing","Profil absent",profile->value())}};AnalysisSnapshot snapshot{id,std::move(name),std::move(timestamp),std::move(comment),profile};Calculator calculator;snapshot.nominal=calculator.calculate(project,std::nullopt,profile);for(auto& result:calculator.calculateScenarios(project,profile))snapshot.scenarios.emplace(result.scenario,std::move(result));project.snapshots.push_back(std::move(snapshot));return OperationResult{};});}

OperationResult ProjectService::deleteSnapshot(const SnapshotId& id){return mutate([&](Project& project){const auto count=std::erase_if(project.snapshots,[&](const auto& snapshot){return snapshot.id==id;});return count?OperationResult{}:OperationResult{false,{error("snapshot.missing","Instantané absent",id.value())}};});}

OperationResult ProjectService::createContainer(Container container,std::vector<ContainerId> children,double extraMargin){return mutate([container=std::move(container),children=std::move(children),extraMargin](Project& project){if(container.components.empty()&&children.empty())return OperationResult{false,{error("container.empty","Le conteneur doit avoir au moins un membre",container.id.value())}};for(auto child:children)if(!project.schematic.containers().contains(child)||child==container.id)return OperationResult{false,{error("container.child.missing","Sous-conteneur absent",child.value())}};auto id=container.id;for(const auto&[otherId,other]:project.schematic.containers()){auto updated=other;std::erase_if(updated.components,[&](auto component){return std::ranges::find(container.components,component)!=container.components.end();});if(updated.components!=other.components){auto result=project.schematic.updateContainer(updated);if(!result.accepted)return result;}}auto result=project.schematic.addContainer(container);if(!result.accepted)return result;for(auto child:children){auto updated=project.schematic.containers().at(child);updated.parent=id;result=project.schematic.updateContainer(std::move(updated));if(!result.accepted)return result;}project.presentation.containers[id]={{},extraMargin};return OperationResult{};});}

OperationResult ProjectService::updateContainer(Container container,double extraMargin){return mutate([container=std::move(container),extraMargin](Project& project){auto id=container.id;for(const auto&[otherId,other]:project.schematic.containers())if(otherId!=id){auto updated=other;std::erase_if(updated.components,[&](auto component){return std::ranges::find(container.components,component)!=container.components.end();});if(updated.components!=other.components){auto result=project.schematic.updateContainer(updated);if(!result.accepted)return result;}}auto result=project.schematic.updateContainer(container);if(!result.accepted)return result;project.presentation.containers[id].extraMargin=extraMargin;return OperationResult{};});}

OperationResult ProjectService::deleteContainer(const ContainerId& id){return mutate([&](Project& project){auto result=project.schematic.removeContainer(id);if(!result.accepted)return result;project.presentation.containers.erase(id);for(auto&[scenarioId,layout]:project.presentation.scenarioCharts){(void)scenarioId;std::erase_if(layout.entities,[&](const auto& entry){return entry.first.entity==PowerSeriesEntity::Container&&entry.first.entityId==id.value();});}for(auto&[profileId,profile]:project.profiles){(void)profileId;profile.containerLossMax.erase(id);}return OperationResult{};});}

OperationResult ProjectService::setContainerEnabled(const ContainerId& id,bool enabled,std::optional<ModeId> modeId){return mutate([&](Project& project){if(!project.schematic.containers().contains(id))return OperationResult{false,{error("container.missing","Conteneur absent",id.value())}};if(modeId&&!project.modes.contains(*modeId))return OperationResult{false,{error("mode.missing","Mode absent",modeId->value())}};std::vector<ComponentId> members;std::function<void(ContainerId)>collect=[&](ContainerId current){const auto& container=project.schematic.containers().at(current);members.insert(members.end(),container.components.begin(),container.components.end());for(const auto&[childId,child]:project.schematic.containers())if(child.parent==current)collect(childId);};collect(id);for(auto componentId:members){if(modeId)project.modes.at(*modeId).states[componentId]=enabled;else{auto component=project.schematic.components().at(componentId);component.enabled=enabled;auto result=project.schematic.updateComponent(std::move(component));if(!result.accepted)return result;}}return modeId?validateModes(project):OperationResult{};});}

OperationResult ProjectService::execute(std::unique_ptr<Command> command) {
    auto result = command->apply(project_);
    if (result.accepted) {
        undo_.push_back(std::move(command));
        redo_.clear();
        modified_=true;
        ++changeSerial_;
    }
    return result;
}

bool ProjectService::undo() {
    if (undo_.empty()) return false;
    auto command = std::move(undo_.back());
    undo_.pop_back();
    command->undo(project_);
    redo_.push_back(std::move(command));
    modified_=true;
    ++changeSerial_;
    return true;
}

bool ProjectService::redo() {
    if (redo_.empty()) return false;
    auto command = std::move(redo_.back());
    redo_.pop_back();
    auto result = command->apply(project_);
    if (!result.accepted) return false;
    undo_.push_back(std::move(command));
    modified_=true;
    ++changeSerial_;
    return true;
}

AnalysisResult ProjectService::analyze(std::optional<ModeId> mode, std::optional<ProfileId> profile) const {
    return Calculator{}.calculate(project_, mode, profile);
}

} // namespace pbt::application
