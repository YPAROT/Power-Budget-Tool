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
        return {};
    }

    void undo(Project& project) override { project = before_; }

private:
    Project before_;
    Project after_;
};

} // namespace

void ProjectService::replaceProject(Project project) {
    project_ = std::move(project);
    undo_.clear();
    redo_.clear();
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

OperationResult ProjectService::addConnection(Net net, const PortId& producer, const PortId& consumer) {
    return mutate([net = std::move(net), producer, consumer](Project& project) {
        const auto id = net.id;
        auto result = project.schematic.addNet(net);
        if (result.accepted) result = project.schematic.connectProducer(id, producer);
        if (result.accepted) result = project.schematic.connectConsumer(id, consumer);
        return result;
    });
}

OperationResult ProjectService::deleteNet(const NetId& id) {
    return mutate([&](Project& project) {
        auto result = project.schematic.removeNet(id);
        if (result.accepted) project.presentation.nets.erase(id);
        return result;
    });
}

OperationResult ProjectService::setConnectionWaypoints(const NetId& id, const BranchId& branchId, std::vector<Point> waypoints) {
    return mutate([&](Project& project) {
        if (!project.schematic.nets().contains(id)) {
            return OperationResult{false, {error("net.missing", "Rail absent", id.value())}};
        }
        const auto& net=project.schematic.nets().at(id);if(std::ranges::none_of(net.branches,[&](const auto&branch){return branch.id==branchId;}))return OperationResult{false,{error("branch.missing","Connexion absente",branchId.value())}};project.presentation.nets[id].branches[branchId].waypoints = std::move(waypoints);
        return OperationResult{};
    });
}

OperationResult ProjectService::dropConnection(const PortId& start, std::optional<PortId> target,
                                               Point dropPosition) {
    return mutate([&](Project& project) {
        const auto startPort = project.schematic.ports().find(start);
        if (startPort == project.schematic.ports().end()) return OperationResult{false,{error("port.missing","Port absent",start.value())}};
        const Port* targetPort = nullptr;
        if (target) { auto found=project.schematic.ports().find(*target); if(found!=project.schematic.ports().end())targetPort=&found->second; }
        if (startPort->second.direction == PortDirection::Output) {
            NetId netId;
            for (const auto& [id,net]:project.schematic.nets()) if(net.producer==start) netId=id;
            if(netId.empty()){auto net=makeNet("rail");netId=net.id;auto r=project.schematic.addNet(net);if(r.accepted)r=project.schematic.connectProducer(netId,start);if(!r.accepted)return r;}
            auto branchId=newId<BranchTag>();
            std::optional<PortId> consumer;
            if(targetPort&&targetPort->direction==PortDirection::Input)consumer=*target;
            auto r=project.schematic.addBranch(netId,branchId,consumer);
            if(!r.accepted){r=project.schematic.addBranch(netId,branchId,{});consumer.reset();}
            if(!r.accepted)return r;
            if(!consumer)project.presentation.nets[netId].branches[branchId].danglingConsumer=dropPosition;
            return OperationResult{};
        }
        for(const auto&[netId,net]:project.schematic.nets())for(const auto&branch:net.branches)if(branch.consumer==start){
            std::optional<PortId> consumer;if(targetPort&&targetPort->direction==PortDirection::Input)consumer=*target;
            auto r=project.schematic.setConsumer(netId,branch.id,consumer);if(!r.accepted){project.schematic.setConsumer(netId,branch.id,{});consumer.reset();}
            if(consumer)project.presentation.nets[netId].branches[branch.id].danglingConsumer.reset();else project.presentation.nets[netId].branches[branch.id].danglingConsumer=dropPosition;return OperationResult{};
        }
        auto net=makeNet("rail");auto netId=net.id;auto branchId=newId<BranchTag>();auto r=project.schematic.addNet(net);if(r.accepted)r=project.schematic.addBranch(netId,branchId,start);if(!r.accepted)return r;
        if(targetPort&&targetPort->direction==PortDirection::Output)r=project.schematic.connectProducer(netId,*target);
        if(!r.accepted||!targetPort||targetPort->direction!=PortDirection::Output){project.presentation.nets[netId].danglingProducer=dropPosition;return OperationResult{};}
        return r;
    });
}

OperationResult ProjectService::dropProducer(const NetId& netId, std::optional<PortId> target, Point position){return mutate([&](Project&project){std::optional<PortId> accepted;if(target){auto port=project.schematic.ports().find(*target);if(port!=project.schematic.ports().end()&&port->second.direction==PortDirection::Output)accepted=target;}auto result=project.schematic.setProducer(netId,accepted);if(!result.accepted){project.schematic.setProducer(netId,{});accepted.reset();}if(accepted)project.presentation.nets[netId].danglingProducer.reset();else project.presentation.nets[netId].danglingProducer=position;return OperationResult{};});}

OperationResult ProjectService::dropConsumer(const NetId& netId,const BranchId& branchId,std::optional<PortId> target,Point position){return mutate([&](Project&project){std::optional<PortId> accepted;if(target){auto port=project.schematic.ports().find(*target);if(port!=project.schematic.ports().end()&&port->second.direction==PortDirection::Input)accepted=target;}auto result=project.schematic.setConsumer(netId,branchId,accepted);if(!result.accepted){project.schematic.setConsumer(netId,branchId,{});accepted.reset();}if(accepted)project.presentation.nets[netId].branches[branchId].danglingConsumer.reset();else project.presentation.nets[netId].branches[branchId].danglingConsumer=position;return OperationResult{};});}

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
            if (std::ranges::any_of(scenario.timeline, [&](const auto& segment) { return segment.mode == id; })) {
                referencedBy.push_back(scenarioId);
            }
        }
        if (!referencedBy.empty() && !deleteReferencingScenarios) {
            return OperationResult{false, {error("mode.referenced", "Mode référencé par un scénario", id.value())}};
        }
        if (deleteReferencingScenarios) {
            for (const auto& scenarioId : referencedBy) project.scenarios.erase(scenarioId);
        }
        project.modes.erase(id);
        return validateModes(project);
    });
}

OperationResult ProjectService::execute(std::unique_ptr<Command> command) {
    auto result = command->apply(project_);
    if (result.accepted) {
        undo_.push_back(std::move(command));
        redo_.clear();
    }
    return result;
}

bool ProjectService::undo() {
    if (undo_.empty()) return false;
    auto command = std::move(undo_.back());
    undo_.pop_back();
    command->undo(project_);
    redo_.push_back(std::move(command));
    return true;
}

bool ProjectService::redo() {
    if (redo_.empty()) return false;
    auto command = std::move(redo_.back());
    redo_.pop_back();
    auto result = command->apply(project_);
    if (!result.accepted) return false;
    undo_.push_back(std::move(command));
    return true;
}

AnalysisResult ProjectService::analyze(std::optional<ModeId> mode, std::optional<ProfileId> profile) const {
    return Calculator{}.calculate(project_, mode, profile);
}

} // namespace pbt::application
