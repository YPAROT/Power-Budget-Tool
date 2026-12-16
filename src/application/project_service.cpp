// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "application/project_service.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>
#include <type_traits>
#include <utility>

namespace pbt::application {
namespace {

using namespace domain;

Diagnostic error(std::string code, std::string message, std::string entity = {}) {
    return {std::move(code), Severity::Error, std::move(message), std::move(entity)};
}

std::set<ContainerId> containerSubtree(const Project& project, ContainerId root) {
    std::set<ContainerId> result;
    std::function<void(ContainerId)> collect = [&](ContainerId current) {
        if (!result.insert(current).second) return;
        for (const auto& [id, container] : project.schematic.containers())
            if (container.parent == current) collect(id);
    };
    collect(root);
    return result;
}

std::set<ComponentId> containerMembers(const Project& project, ContainerId root) {
    std::set<ComponentId> result;
    for (const auto id : containerSubtree(project, root)) {
        const auto& container = project.schematic.containers().at(id);
        result.insert(container.components.begin(), container.components.end());
    }
    return result;
}

std::set<ComponentId> blockMembers(const Project& project, BlockId root) {
    std::set<ComponentId> result;
    std::function<void(BlockId)> collect = [&](BlockId current) {
        const auto& block = project.blocks.at(current);
        result.insert(block.components.begin(), block.components.end());
        for (const auto container : block.containers) {
            auto members = containerMembers(project, container);
            result.insert(members.begin(), members.end());
        }
        for (const auto& [id, child] : project.blocks)
            if (child.parent == current) collect(id);
    };
    collect(root);
    return result;
}

std::string normalizedReference(std::string value){std::ranges::transform(value,value.begin(),[](unsigned char c){return char(std::toupper(c));});return value;}
const PhysicalComponent* physicalComponent(const BoardAttachment&board,const std::string&reference){const auto key=normalizedReference(reference);const auto found=std::ranges::find_if(board.components,[&](const auto&component){return normalizedReference(component.reference)==key;});return found==board.components.end()?nullptr:&*found;}

void applyEffectiveStackup(BoardAttachment& board) {
    const auto selected=std::ranges::find_if(board.stackupVariants,[&](const auto&variant){return variant.id==board.selectedStackupVariant;});
    for(auto& layer:board.layers){
        layer.thicknessMm.reset();layer.material.clear();layer.copperWeightOzFt2.reset();layer.stackupOrigin=BoardStackupOrigin::Missing;
        if(selected!=board.stackupVariants.end()){
            const auto value=std::ranges::find_if(selected->layers,[&](const auto&candidate){return normalizedReference(candidate.layerName)==normalizedReference(layer.name);});
            if(value!=selected->layers.end()){layer.thicknessMm=value->thicknessMm;layer.material=value->material;layer.copperWeightOzFt2=value->copperWeightOzFt2;layer.stackupOrigin=selected->edaData?BoardStackupOrigin::EdaData:BoardStackupOrigin::SupplierData;}
        }
        if(layer.manualOverride.material){layer.material=*layer.manualOverride.material;layer.stackupOrigin=BoardStackupOrigin::Manual;}
        if(layer.manualOverride.thicknessMm){layer.thicknessMm=layer.manualOverride.thicknessMm;layer.stackupOrigin=BoardStackupOrigin::Manual;}
    }
}

double boardPolygonArea(const std::vector<BoardPoint>& points) {
    if (points.size() < 3) return 0.0;
    double twiceArea = 0.0;
    for (std::size_t index = 0; index < points.size(); ++index) {
        const auto& current = points[index];
        const auto& next = points[(index + 1) % points.size()];
        twiceArea += current.xMm * next.yMm - next.xMm * current.yMm;
    }
    return std::abs(twiceArea) * 0.5;
}

bool boardPointInside(const BoardPoint& point, const std::vector<BoardPoint>& polygon) {
    bool inside = false;
    for (std::size_t current = 0, previous = polygon.size() - 1; current < polygon.size(); previous = current++) {
        const auto& a = polygon[current];
        const auto& b = polygon[previous];
        if ((a.yMm > point.yMm) != (b.yMm > point.yMm)
            && point.xMm < (b.xMm - a.xMm) * (point.yMm - a.yMm) / (b.yMm - a.yMm) + a.xMm)
            inside = !inside;
    }
    return inside;
}

double boardProfileArea(const BoardAttachment& board) {
    const auto& contours = board.profileContours.empty()
        ? std::vector<std::vector<BoardPoint>>{board.profile}
        : board.profileContours;
    double area = 0.0;
    for (std::size_t index = 0; index < contours.size(); ++index) {
        if (contours[index].size() < 3) continue;
        std::size_t depth = 0;
        const auto sample = contours[index].front();
        for (std::size_t other = 0; other < contours.size(); ++other)
            if (other != index && contours[other].size() >= 3 && boardPointInside(sample, contours[other])) ++depth;
        area += (depth % 2 == 0 ? 1.0 : -1.0) * boardPolygonArea(contours[index]);
    }
    return std::max(0.0, area);
}
PhysicalComponent* physicalComponent(BoardAttachment&board,const std::string&reference){return const_cast<PhysicalComponent*>(physicalComponent(std::as_const(board),reference));}
std::set<ComponentId> associationMembers(const Project&project,const BoardAssociationTarget&target){return std::visit([&](const auto&id)->std::set<ComponentId>{using T=std::decay_t<decltype(id)>;if constexpr(std::is_same_v<T,ComponentId>)return project.schematic.components().contains(id)?std::set<ComponentId>{id}:std::set<ComponentId>{};else if constexpr(std::is_same_v<T,ContainerId>)return containerResultMembers(project,id);else return project.blocks.contains(id)?blockMembers(project,id):std::set<ComponentId>{};},target);}
bool strictBlockDescendant(const Project&project,BlockId candidate,BlockId root){if(candidate==root||!project.blocks.contains(candidate))return false;auto parent=project.blocks.at(candidate).parent;while(parent){if(*parent==root)return true;if(!project.blocks.contains(*parent))return false;parent=project.blocks.at(*parent).parent;}return false;}
bool targetInBoardBranch(const Project&project,BlockId owner,const BoardAssociationTarget&target){if(!project.blocks.contains(owner))return false;return std::visit([&](const auto&id){using T=std::decay_t<decltype(id)>;const auto members=associationMembers(project,target);if(members.empty())return false;if constexpr(std::is_same_v<T,BlockId>)return strictBlockDescendant(project,id,owner)&&!project.blocks.at(id).board.has_value();else{const auto branch=blockMembers(project,owner);return std::ranges::all_of(members,[&](ComponentId component){return branch.contains(component);});}},target);}
const BoardDissipationAssociation* associationForPhysical(const BoardAttachment&board,const std::string&reference){const auto key=normalizedReference(reference);const auto found=std::ranges::find_if(board.associations,[&](const auto&association){return normalizedReference(association.reference)==key;});return found==board.associations.end()?nullptr:&*found;}
std::string targetName(const Project&project,const BoardAssociationTarget&target){return std::visit([&](const auto&id)->std::string{using T=std::decay_t<decltype(id)>;if constexpr(std::is_same_v<T,ComponentId>){const auto found=project.schematic.components().find(id);return found==project.schematic.components().end()?id.value():found->second.name;}else if constexpr(std::is_same_v<T,ContainerId>){const auto found=project.schematic.containers().find(id);return found==project.schematic.containers().end()?id.value():found->second.name;}else{const auto found=project.blocks.find(id);return found==project.blocks.end()?id.value():found->second.name;}},target);}
std::string targetTypeName(const BoardAssociationTarget&target){return std::visit([](const auto&id)->std::string{using T=std::decay_t<decltype(id)>;(void)id;if constexpr(std::is_same_v<T,ComponentId>)return "Composant";else if constexpr(std::is_same_v<T,ContainerId>)return "Conteneur";else return "Bloc";},target);}
std::string mappingLabel(const Project&project,const BoardAssociationTarget&target,const std::string&physical){return physical+" ↔ "+targetTypeName(target)+" · "+targetName(project,target);}
std::string blockPath(const Project&project,BlockId id){std::vector<std::string>parts;while(project.blocks.contains(id)){const auto&block=project.blocks.at(id);parts.push_back(block.name);if(!block.parent)break;id=*block.parent;}std::ranges::reverse(parts);std::string path;for(const auto&part:parts){if(!path.empty())path+=" / ";path+=part;}return path;}
std::string containerPath(const Project&project,ContainerId id){if(!project.schematic.containers().contains(id))return id.value();std::vector<std::string>parts;auto current=id;while(project.schematic.containers().contains(current)){const auto&container=project.schematic.containers().at(current);parts.push_back(container.name);if(!container.parent)break;current=*container.parent;}const auto root=current;std::ranges::reverse(parts);std::string path;for(const auto&[blockId,block]:project.blocks)if(std::ranges::find(block.containers,root)!=block.containers.end()){path=blockPath(project,blockId);break;}for(const auto&part:parts){if(!path.empty())path+=" / ";path+=part;}return path;}
std::string componentPath(const Project&project,ComponentId id){if(!project.schematic.components().contains(id))return id.value();for(const auto&[containerId,container]:project.schematic.containers())if(std::ranges::find(container.components,id)!=container.components.end()){auto path=containerPath(project,containerId);return path.empty()?project.schematic.components().at(id).name:path+" / "+project.schematic.components().at(id).name;}for(const auto&[blockId,block]:project.blocks)if(std::ranges::find(block.components,id)!=block.components.end()){auto path=blockPath(project,blockId);return path.empty()?project.schematic.components().at(id).name:path+" / "+project.schematic.components().at(id).name;}return project.schematic.components().at(id).name;}
std::string targetPath(const Project&project,const BoardAssociationTarget&target){return std::visit([&](const auto&id){using T=std::decay_t<decltype(id)>;if constexpr(std::is_same_v<T,ComponentId>)return componentPath(project,id);else if constexpr(std::is_same_v<T,ContainerId>)return containerPath(project,id);else return blockPath(project,id);},target);}

std::optional<BlockId> containerScope(const Project& project, ContainerId id) {
    for (const auto& [owner, block] : project.blocks)
        for (const auto& root : block.containers)
            if (containerSubtree(project, root).contains(id))
                return owner;
    return std::nullopt;
}

OperationResult pruneContainerBlockReferences(Project& project) {
    for (const auto& [id, container] : project.schematic.containers()) {
        if (container.blocks.empty()) continue;
        const auto scope = containerScope(project, id);
        auto updated = container;
        if (std::erase_if(updated.blocks, [&](const auto& member) {
                const auto block = project.blocks.find(member);
                return block == project.blocks.end() || block->second.parent != scope;
            })) {
            const auto result = project.schematic.updateContainer(std::move(updated));
            if (!result.accepted) return result;
        }
    }
    return {};
}

std::optional<BlockId> componentScope(const Project&project,ComponentId component){std::optional<BlockId>best;int bestDepth=-1;for(const auto&[blockId,block]:project.blocks){(void)block;if(!blockMembers(project,blockId).contains(component))continue;int depth=0;auto parent=project.blocks.at(blockId).parent;while(parent){++depth;parent=project.blocks.at(*parent).parent;}if(depth>bestDepth){best=blockId;bestDepth=depth;}}return best;}

OperationResult boundaryDirections(const Project& project, const std::set<ComponentId>& inside,
                                   std::map<RailId, PortDirection>* directions) {
    for (const auto& [railId, rail] : project.schematic.nets()) {
        std::optional<PortDirection> direction;
        for (const auto& connection : rail.connections) {
            if (!connection.endpointA || !connection.endpointB) continue;
            std::optional<ComponentId> producer, consumer;
            for (const auto endpoint : {connection.endpointA, connection.endpointB}) {
                const auto& port = project.schematic.ports().at(*endpoint);
                if (port.direction == PortDirection::Output) producer = port.owner;
                else consumer = port.owner;
            }
            if (!producer || !consumer) continue;
            const bool producerInside = inside.contains(*producer);
            const bool consumerInside = inside.contains(*consumer);
            if (producerInside == consumerInside) continue;
            const auto candidate = consumerInside ? PortDirection::Input : PortDirection::Output;
            if (direction && *direction != candidate)
                return {false, {error("block.boundary.ambiguous",
                                      "Direction de frontière incohérente pour le rail", railId.value())}};
            direction = candidate;
        }
        if (direction) (*directions)[railId] = *direction;
    }
    return {};
}

std::string uniquePortName(const HierarchicalBlock& block, std::string base,
                           const std::vector<BlockPort>& pending = {}) {
    if (base.empty()) base = "Port";
    auto used = [&](const std::string& value) {
        return std::ranges::any_of(block.ports, [&](const auto& port) { return port.name == value; }) ||
               std::ranges::any_of(pending, [&](const auto& port) { return port.name == value; });
    };
    if (!used(base)) return base;
    for (int suffix = 2;; ++suffix) {
        auto candidate = base + " " + std::to_string(suffix);
        if (!used(candidate)) return candidate;
    }
}

struct BoundaryEndpoint {
    std::optional<PortId> component;
    std::optional<BlockPortId> block;
    auto operator<=>(const BoundaryEndpoint&) const = default;
    bool present() const { return component.has_value() || block.has_value(); }
};

struct EndpointSide { bool inside{}; PortDirection direction{PortDirection::Input}; };

BoundaryEndpoint endpointAt(const Connection& connection,int index){return index==0?BoundaryEndpoint{connection.endpointA,connection.blockEndpointA}:BoundaryEndpoint{connection.endpointB,connection.blockEndpointB};}
void setEndpoint(Connection&connection,int index,const BoundaryEndpoint&value){if(index==0){connection.endpointA=value.component;connection.blockEndpointA=value.block;}else{connection.endpointB=value.component;connection.blockEndpointB=value.block;}}
PortDirection reversed(PortDirection direction){return direction==PortDirection::Input?PortDirection::Output:PortDirection::Input;}

std::optional<std::pair<BlockId,const BlockPort*>> findBlockPort(const Project&project,BlockPortId id){for(const auto&[blockId,block]:project.blocks){auto found=std::ranges::find_if(block.ports,[&](const auto&port){return port.id==id;});if(found!=block.ports.end())return std::pair<BlockId,const BlockPort*>{blockId,&*found};}return std::nullopt;}

std::optional<EndpointSide> endpointSide(const Project&project,const Net&rail,const BoundaryEndpoint&endpoint,const std::set<ComponentId>&inside,const std::set<BlockId>&insideBlocks){
    if(endpoint.component){const auto port=project.schematic.ports().find(*endpoint.component);if(port==project.schematic.ports().end())return std::nullopt;return EndpointSide{inside.contains(port->second.owner),port->second.direction};}
    if(endpoint.block){const auto owner=findBlockPort(project,*endpoint.block);if(!owner)return std::nullopt;const auto&block=project.blocks.at(owner->first);if(rail.scope==block.parent)return EndpointSide{insideBlocks.contains(owner->first),owner->second->direction};if(rail.scope==std::optional<BlockId>{owner->first})return EndpointSide{false,reversed(owner->second->direction)};}
    return std::nullopt;
}

struct SelectionBounds { double left{},top{},right{},bottom{};bool valid{}; };
void includePoint(SelectionBounds&bounds,Point point,double width=260,double height=120){if(!bounds.valid){bounds={point.x,point.y,point.x+width,point.y+height,true};return;}bounds.left=std::min(bounds.left,point.x);bounds.top=std::min(bounds.top,point.y);bounds.right=std::max(bounds.right,point.x+width);bounds.bottom=std::max(bounds.bottom,point.y+height);}
SelectionBounds memberBounds(const Project&project,const std::set<ComponentId>&inside,const std::set<BlockId>&insideBlocks){SelectionBounds bounds;for(const auto id:inside){const auto owner=componentScope(project,id);if(owner&&insideBlocks.contains(*owner))continue;if(const auto layout=project.presentation.components.find(id);layout!=project.presentation.components.end())includePoint(bounds,layout->second.position);}for(const auto id:insideBlocks){const auto parent=project.blocks.at(id).parent;if(parent&&insideBlocks.contains(*parent))continue;if(const auto layout=project.presentation.blocks.find(id);layout!=project.presentation.blocks.end())includePoint(bounds,layout->second.position);}return bounds;}
std::optional<Point> endpointPosition(const Project&project,const BoundaryEndpoint&endpoint){if(endpoint.component){const auto port=project.schematic.ports().find(*endpoint.component);if(port==project.schematic.ports().end())return std::nullopt;const auto layout=project.presentation.components.find(port->second.owner);if(layout==project.presentation.components.end())return std::nullopt;return Point{layout->second.position.x+(port->second.direction==PortDirection::Output?260.0:0.0),layout->second.position.y+60.0};}if(endpoint.block){const auto owner=findBlockPort(project,*endpoint.block);if(!owner)return std::nullopt;const auto layout=project.presentation.blocks.find(owner->first);if(layout==project.presentation.blocks.end())return std::nullopt;return Point{layout->second.position.x,layout->second.position.y+90.0};}return std::nullopt;}

OperationResult partitionBoundary(Project&project,BlockId blockId,const std::set<ComponentId>&inside,const std::set<BlockId>&insideBlocks,std::vector<BlockPortId>*createdPorts){
    auto&block=project.blocks.at(blockId);const auto parentScope=block.parent;const auto bounds=memberBounds(project,inside,insideBlocks);std::vector<RailId>railIds;for(const auto&[railId,rail]:project.schematic.nets())if(rail.scope==parentScope)railIds.push_back(railId);
    for(const auto railId:railIds){const auto original=project.schematic.nets().at(railId);bool hasInside=false,hasOutside=false;std::optional<BoundaryEndpoint>producer;std::vector<std::pair<BoundaryEndpoint,Point>>insidePositions;
        for(const auto&connection:original.connections)for(int index=0;index<2;++index){const auto endpoint=endpointAt(connection,index);if(!endpoint.present())continue;const auto side=endpointSide(project,original,endpoint,inside,insideBlocks);if(!side)return OperationResult{false,{error("block.boundary.endpoint","Extrémité de frontière invalide",connection.id.value())}};hasInside|=side->inside;hasOutside|=!side->inside;if(side->inside)if(auto position=endpointPosition(project,endpoint))insidePositions.push_back({endpoint,*position});if(side->direction==PortDirection::Output){if(producer&&*producer!=endpoint)return OperationResult{false,{error("block.boundary.multiple_producers","Plusieurs producteurs sur le rail de frontière",railId.value())}};producer=endpoint;}}
        if(!hasInside)continue;if(!hasOutside){auto result=project.schematic.setNetScope(railId,blockId);if(!result.accepted)return result;continue;}if(!producer)return OperationResult{false,{error("block.boundary.direction","Direction de frontière indéterminable",railId.value())}};
        const auto producerSide=endpointSide(project,original,*producer,inside,insideBlocks);if(!producerSide)return OperationResult{false,{error("block.boundary.direction","Producteur de frontière invalide",railId.value())}};const auto direction=producerSide->inside?PortDirection::Output:PortDirection::Input;
        auto internalRail=makeNet(original.name);internalRail.automaticName=original.automaticName;internalRail.scope=blockId;const auto internalRailId=internalRail.id;auto addRail=project.schematic.addNet(internalRail);if(!addRail.accepted)return addRail;
        const auto publishedName=uniquePortName(block,original.name);auto renameInternal=project.schematic.renameNet(internalRailId,publishedName);if(!renameInternal.accepted)return renameInternal;
        BlockPort published{newId<BlockPortTag>(),project.schematic.nets().at(internalRailId).name,direction,internalRailId};block.ports.push_back(published);createdPorts->push_back(published.id);
        double y=bounds.valid?(bounds.top+bounds.bottom)/2.0:60.0;if(!insidePositions.empty()){y=0;for(const auto&entry:insidePositions)y+=entry.second.y;y/=insidePositions.size();}const double x=direction==PortDirection::Input?(bounds.valid?bounds.left-80.0:-180.0):(bounds.valid?bounds.right+80.0:520.0);project.presentation.blockPorts[published.id]={{x,y}};
        bool bridgeCreated=false;const auto connections=original.connections;for(const auto&source:connections){auto a=endpointAt(source,0),b=endpointAt(source,1);auto sa=a.present()?endpointSide(project,original,a,inside,insideBlocks):std::nullopt;auto sb=b.present()?endpointSide(project,original,b,inside,insideBlocks):std::nullopt;const bool anyInside=(sa&&sa->inside)||(sb&&sb->inside);const bool anyOutside=(sa&&!sa->inside)||(sb&&!sb->inside);if(anyInside&&!anyOutside){auto remove=project.schematic.removeConnection(railId,source.id);if(!remove.accepted)return remove;auto add=project.schematic.addConnection(internalRailId,source);if(!add.accepted)return add;continue;}if(!anyInside||!anyOutside)continue;
            const int insideIndex=sa&&sa->inside?0:1;const int outsideIndex=insideIndex==0?1:0;if(direction==PortDirection::Input){auto updated=source;setEndpoint(updated,outsideIndex,BoundaryEndpoint{{},published.id});auto remove=project.schematic.removeConnection(railId,source.id);if(!remove.accepted)return remove;auto add=project.schematic.addConnection(internalRailId,updated);if(!add.accepted)return add;if(!bridgeCreated){Connection bridge{newId<ConnectionTag>()};setEndpoint(bridge,0,*producer);setEndpoint(bridge,1,BoundaryEndpoint{{},published.id});add=project.schematic.addConnection(railId,bridge);if(!add.accepted)return add;bridgeCreated=true;}}
            else{auto updated=source;setEndpoint(updated,insideIndex,BoundaryEndpoint{{},published.id});auto remove=project.schematic.removeConnection(railId,source.id);if(!remove.accepted)return remove;auto add=project.schematic.addConnection(railId,updated);if(!add.accepted)return add;if(!bridgeCreated){Connection bridge{newId<ConnectionTag>()};setEndpoint(bridge,0,*producer);setEndpoint(bridge,1,BoundaryEndpoint{{},published.id});add=project.schematic.addConnection(internalRailId,bridge);if(!add.accepted)return add;bridgeCreated=true;}}
        }
    }
    return {};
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

template<class Map, class Id>
void copyEntry(Map& values, const Id& source, const Id& target) {
    if (const auto found = values.find(source); found != values.end())
        values.emplace(target, found->second);
}

template<class Id>
std::optional<Id> remap(const std::optional<Id>& id, const std::map<Id, Id>& copies) {
    return id ? std::optional<Id>{copies.at(*id)} : std::nullopt;
}

OperationResult copyComponent(Project& project, ComponentId source, ComponentId target,
                              std::map<PortId, PortId>& ports) {
    auto component = project.schematic.components().at(source);
    component.id = target;
    for (auto* port : {&component.input, &component.output}) {
        if (!*port) continue;
        const auto copy = newId<PortTag>();
        ports.emplace(**port, copy);
        *port = copy;
    }
    auto result = project.schematic.addComponent(std::move(component));
    if (!result.accepted) return result;
    copyEntry(project.presentation.components, source, target);
    for (auto& [id, mode] : project.modes)
        copyEntry(mode.states, source, target);
    for (auto& [id, profile] : project.profiles) {
        copyEntry(profile.sourceCurrentMax, source, target);
        copyEntry(profile.sourcePowerMax, source, target);
        copyEntry(profile.componentLossMax, source, target);
    }
    return result;
}

void offsetCopy(Point& position) {
    position.x += 48;
    position.y += 48;
}

bool isPublishedRail(const Project& project, const RailId& railId) {
    return std::ranges::any_of(project.blocks, [&](const auto& entry) {
        return std::ranges::any_of(entry.second.ports, [&](const auto& port) {
            return port.internalRail == railId;
        });
    });
}

} // namespace

std::optional<BlockId> ProjectService::schematicBlockForComponent(ComponentId id) const
{
    return componentScope(project_, id);
}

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
    if (result.accepted) {
        const auto validation = validateBlockPortNoConnect(next);
        if (!validation.accepted) return validation;
    }
    if (!result.accepted) return result;
    removeOrphanConnections(next);
    return execute(std::make_unique<StateCommand>(project_, std::move(next)));
}

OperationResult ProjectService::duplicateComponent(const ComponentId& id, ComponentId* copy,
                                                   std::optional<Point> position) {
    if (!project_.schematic.components().contains(id))
        return {false, {error("component.missing", "Composant absent", id.value())}};
    const auto target = newId<ComponentTag>();
    auto result = mutate([&](Project& project) {
        std::map<PortId, PortId> ports;
        auto added = copyComponent(project, id, target, ports);
        if (!added.accepted) return added;
        auto& copyPosition = project.presentation.components[target].position;
        if (position)
            copyPosition = *position;
        else
            offsetCopy(copyPosition);
        for (const auto& [containerId, container] : project_.schematic.containers()) {
            if (std::ranges::find(container.components, id) == container.components.end()) continue;
            auto updated = container;
            updated.components.push_back(target);
            added = project.schematic.updateContainer(std::move(updated));
            if (!added.accepted) return added;
            break;
        }
        for (auto& [blockId, block] : project.blocks)
            if (std::ranges::find(block.components, id) != block.components.end())
                block.components.push_back(target);
        return validateBlocks(project);
    });
    if (result.accepted && copy) *copy = target;
    return result;
}

OperationResult ProjectService::duplicateBlock(const BlockId& id, BlockId* copy) {
    if (!project_.blocks.contains(id))
        return {false, {error("block.missing", "Bloc absent", id.value())}};
    const auto target = newId<BlockTag>();
    const auto result = mutate([&](Project& project) -> OperationResult {
        std::map<BlockId, BlockId> blocks{{id, target}};
        std::map<BlockPortId, BlockPortId> blockPorts;
        std::map<ComponentId, ComponentId> components;
        std::map<PortId, PortId> ports;
        std::map<ContainerId, ContainerId> containers;
        std::map<RailId, RailId> rails;
        for (const auto& [blockId, block] : project_.blocks)
            if (strictBlockDescendant(project_, blockId, id))
                blocks.emplace(blockId, newId<BlockTag>());
        for (const auto& [source, destination] : blocks)
            for (const auto& port : project_.blocks.at(source).ports)
                blockPorts.emplace(port.id, newId<BlockPortTag>());

        for (const auto component : blockMembers(project_, id)) {
            const auto destination = newId<ComponentTag>();
            auto added = copyComponent(project, component, destination, ports);
            if (!added.accepted) return added;
            components.emplace(component, destination);
        }

        const auto remapComponents = [&](auto& members) {
            for (auto& member : members) member = components.at(member);
        };
        const auto copyContainer = [&](auto&& recurse, ContainerId source,
                                       std::optional<ContainerId> parent) -> OperationResult {
            auto container = project_.schematic.containers().at(source);
            container.id = newId<ContainerTag>();
            container.parent = parent;
            remapComponents(container.components);
            for (auto& member : container.blocks) member = blocks.at(member);
            auto added = project.schematic.addContainer(container);
            if (!added.accepted) return added;
            containers.emplace(source, container.id);
            copyEntry(project.presentation.containers, source, container.id);
            for (auto& [profileId, profile] : project.profiles)
                copyEntry(profile.containerLossMax, source, container.id);
            for (const auto& [childId, child] : project_.schematic.containers()) {
                if (child.parent != source) continue;
                added = recurse(recurse, childId, container.id);
                if (!added.accepted) return added;
            }
            return added;
        };
        for (const auto& [source, destination] : blocks)
            for (const auto container : project_.blocks.at(source).containers) {
                auto added = copyContainer(copyContainer, container, std::nullopt);
                if (!added.accepted) return added;
            }

        const auto internalEndpoint = [](const auto& endpoint, const auto& ids) {
            return !endpoint || ids.contains(*endpoint);
        };
        for (const auto& [railId, rail] : project_.schematic.nets()) {
            if (!rail.scope || !blocks.contains(*rail.scope)) continue;
            auto newRail = rail;
            newRail.id = newId<NetTag>();
            newRail.scope = blocks.at(*rail.scope);
            newRail.connections.clear();
            for (auto edge : rail.connections) {
                if (!internalEndpoint(edge.endpointA, ports) || !internalEndpoint(edge.endpointB, ports) ||
                    !internalEndpoint(edge.blockEndpointA, blockPorts) ||
                    !internalEndpoint(edge.blockEndpointB, blockPorts)) continue;
                const auto edgeId = edge.id;
                edge.id = newId<ConnectionTag>();
                edge.endpointA = remap(edge.endpointA, ports);
                edge.endpointB = remap(edge.endpointB, ports);
                edge.blockEndpointA = remap(edge.blockEndpointA, blockPorts);
                edge.blockEndpointB = remap(edge.blockEndpointB, blockPorts);
                copyEntry(project.presentation.connections, edgeId, edge.id);
                newRail.connections.push_back(std::move(edge));
            }
            auto added = project.schematic.addNet(newRail);
            if (!added.accepted) return added;
            rails.emplace(railId, newRail.id);
            copyEntry(project.presentation.rails, railId, newRail.id);
        }

        for (const auto& [source, destination] : blocks) {
            auto block = project_.blocks.at(source);
            block.id = destination;
            if (source == id) block.name += " (copie)";
            else block.parent = remap(block.parent, blocks);
            remapComponents(block.components);
            for (auto& container : block.containers) container = containers.at(container);
            for (auto& port : block.ports) {
                if (!rails.contains(port.internalRail))
                    return {false, {error("block.port.invalid", "Rail interne du port absent", port.id.value())}};
                const auto portId = port.id;
                port.id = blockPorts.at(portId);
                port.internalRail = rails.at(port.internalRail);
                copyEntry(project.presentation.blockPorts, portId, port.id);
            }
            if (block.board) {
                for (auto& association : block.board->associations) {
                    const auto copiedTarget = std::visit([&](const auto& sourceId) -> std::optional<BoardAssociationTarget> {
                        const auto findCopy = [&](const auto& copies) -> std::optional<BoardAssociationTarget> {
                            const auto found = copies.find(sourceId);
                            if (found == copies.end()) return std::nullopt;
                            return BoardAssociationTarget{found->second};
                        };
                        using Id = std::decay_t<decltype(sourceId)>;
                        if constexpr (std::is_same_v<Id, ComponentId>) return findCopy(components);
                        else if constexpr (std::is_same_v<Id, ContainerId>) return findCopy(containers);
                        else return findCopy(blocks);
                    }, association.target);
                    if (!copiedTarget)
                        return {false, {error("board.association.scope", "Cible de carte hors du bloc copié", association.reference)}};
                    association.target = *copiedTarget;
                }
            }
            project.blocks.emplace(destination, std::move(block));
            copyEntry(project.presentation.blocks, source, destination);
            for (auto& [profileId, profile] : project.profiles)
                copyEntry(profile.blockLossMax, source, destination);
        }
        offsetCopy(project.presentation.blocks[target].position);
        return validateBlocks(project);
    });
    if (result.accepted && copy) *copy = target;
    return result;
}

OperationResult ProjectService::addComponent(Component component, Point position, std::optional<BlockId> block) {
    return mutate([component = std::move(component), position, block](Project& project) {
        if(block&&!project.blocks.contains(*block))return OperationResult{false,{error("block.missing","Bloc absent",block->value())}};
        const auto id = component.id;
        auto result = project.schematic.addComponent(component);
        if (!result.accepted) return result;
        project.presentation.components[id] = {position};
        if(block)project.blocks.at(*block).components.push_back(id);
        for (auto& [modeId, mode] : project.modes) {
            (void)modeId;
            mode.states[id] = true;
        }
        auto modes=validateModes(project);if(!modes.accepted)return modes;return validateBlocks(project);
    });
}

OperationResult ProjectService::deleteComponent(const ComponentId& id) {
    return mutate([&](Project& project) -> OperationResult {
        if (!project.schematic.components().contains(id))
            return {false, {error("component.missing", "Composant absent", id.value())}};
        std::set<ConnectionId> removedConnections;
        const auto belongs = [&](const std::optional<PortId>& endpoint) {
            return endpoint && project.schematic.ports().at(*endpoint).owner == id;
        };
        for (const auto& [railId, rail] : project.schematic.nets())
            for (const auto& edge : rail.connections)
                if (belongs(edge.endpointA) || belongs(edge.endpointB)) removedConnections.insert(edge.id);

        auto result = project.schematic.removeComponent(id);
        if (!result.accepted) return result;
        for (const auto& [blockId, block] : project.blocks)
            for (const auto& port : block.ports) {
                if (project.schematic.nets().contains(port.internalRail)) continue;
                auto rail = project_.schematic.nets().at(port.internalRail);
                rail.connections.clear();
                result = project.schematic.addNet(std::move(rail));
                if (!result.accepted) return result;
            }
        project.presentation.components.erase(id);
        for (const auto& connection : removedConnections) project.presentation.connections.erase(connection);
        std::erase_if(project.presentation.rails, [&](const auto& entry) {
            return !project.schematic.nets().contains(entry.first);
        });
        for (auto& [scenarioId, layout] : project.presentation.scenarioCharts)
            std::erase_if(layout.entities, [&](const auto& entry) {
                const auto& key = entry.first;
                if (key.entity == PowerSeriesEntity::Component || key.entity == PowerSeriesEntity::Source)
                    return key.entityId == id.value();
                if (key.entity == PowerSeriesEntity::Port)
                    return !project.schematic.ports().contains(PortId{key.entityId});
                if (key.entity == PowerSeriesEntity::Connection)
                    return removedConnections.contains(ConnectionId{key.entityId});
                return key.entity == PowerSeriesEntity::Rail &&
                       !project.schematic.nets().contains(RailId{key.entityId});
            });
        for (auto& [blockId, block] : project.blocks) std::erase(block.components, id);
        for (auto& [blockId, block] : project.blocks)
            if (block.board)
                std::erase_if(block.board->associations, [&](const auto& association) {
                    return !targetInBoardBranch(project, blockId, association.target);
                });
        for (auto& [modeId, mode] : project.modes) mode.states.erase(id);
        for (auto& [profileId, profile] : project.profiles) {
            profile.sourceCurrentMax.erase(id);
            profile.sourcePowerMax.erase(id);
            profile.componentLossMax.erase(id);
        }
        auto modes = validateModes(project);
        if (!modes.accepted) return modes;
        auto blocks = validateBlocks(project);
        return blocks.accepted ? validateProfiles(project) : blocks;
    });
}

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
        if (isPublishedRail(project, id))
            return OperationResult{false, {error("rail.published", "Retirez le port de bloc avant de supprimer son rail", id.value())}};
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

OperationResult ProjectService::renameRail(const RailId& id,std::string label){return mutate([&](Project& project){auto result=project.schematic.renameNet(id,std::move(label));if(!result.accepted)return result;const auto&actual=project.schematic.nets().at(id).name;for(auto&[blockId,block]:project.blocks){(void)blockId;for(auto&port:block.ports)if(port.internalRail==id)port.name=actual;}return validateBlocks(project);});}

OperationResult ProjectService::setRailLabelVisible(const RailId& id, bool visible) {
    return mutate([&](Project& project) {
        if (!project.schematic.nets().contains(id))
            return OperationResult{false, {error("rail.missing", "Rail absent", id.value())}};
        project.presentation.rails[id].labelVisible = visible;
        return OperationResult{};
    });
}

OperationResult ProjectService::setRailLabelPosition(const RailId& id,Point position){return mutate([&](Project& project){if(!project.schematic.nets().contains(id))return OperationResult{false,{error("rail.missing","Rail absent",id.value())}};project.presentation.rails[id].labelPosition=position;return OperationResult{};});}

OperationResult ProjectService::connectViaRailReference(const RailId& railId,
                                                       const PortId& target, Point position) {
    return mutate([&](Project& project) {
        const auto net = project.schematic.nets().find(railId);
        const auto port = project.schematic.ports().find(target);
        if (net == project.schematic.nets().end() || port == project.schematic.ports().end())
            return OperationResult{false, {error("rail.reference.missing", "Rail ou port absent")}};
        const auto& rail = net->second;
        if (componentScope(project, port->second.owner) != rail.scope)
            return OperationResult{false, {error("rail.reference.scope", "Le port et le rail doivent appartenir au même schéma", target.value())}};

        // An existing branch can be shortened without changing its electrical endpoints.
        for (const auto& connection : rail.connections) {
            for (int end = 0; end < 2; ++end) {
                if (endpointAt(connection, end).component != target ||
                    !endpointAt(connection, 1 - end).present())
                    continue;
                auto& layout = project.presentation.connections[connection.id];
                (end == 0 ? layout.referenceB : layout.referenceA) = position;
                (end == 0 ? layout.referenceA : layout.referenceB).reset();
                return OperationResult{};
            }
        }

        const auto direction = port->second.direction;
        if (direction == PortDirection::Output) {
            for (const auto& [otherId, other] : project.schematic.nets()) {
                if (otherId != railId && std::ranges::any_of(other.connections, [&](const auto& connection) {
                        return connection.endpointA == target || connection.endpointB == target;
                    }))
                    return OperationResult{false, {error("rail.reference.occupied", "Cette sortie alimente déjà un autre rail", target.value())}};
            }
        }
        BoundaryEndpoint producer;
        BoundaryEndpoint internalSink;
        for (const auto& connection : rail.connections) {
            for (int end = 0; end < 2; ++end) {
                const auto endpoint = endpointAt(connection, end);
                const auto side = endpointSide(project, rail, endpoint, {}, {});
                if (side && side->direction == PortDirection::Output)
                    producer = endpoint;
            }
        }
        if (rail.scope) {
            for (const auto& published : project.blocks.at(*rail.scope).ports) {
                if (published.internalRail != railId)
                    continue;
                if (published.direction == PortDirection::Input)
                    producer = BoundaryEndpoint{{}, published.id};
                else
                    internalSink = BoundaryEndpoint{{}, published.id};
            }
        }

        const auto anchor = direction == PortDirection::Input ? producer : internalSink;
        if (!anchor.present() || (direction == PortDirection::Output && producer.present()))
            return OperationResult{false, {error("rail.reference.direction", "Aucune extrémité compatible sur ce rail", railId.value())}};

        Connection connection{newId<ConnectionTag>(), std::nullopt, target};
        setEndpoint(connection, 0, anchor);
        const auto result = project.schematic.addConnection(railId, connection);
        if (result.accepted)
            project.presentation.connections[connection.id].referenceA = position;
        return result;
    });
}

OperationResult ProjectService::setRailReferencePosition(const ConnectionId& id, int endpoint,
                                                        std::optional<Point> position) {
    return mutate([&](Project& project) {
        auto layout = project.presentation.connections.find(id);
        if (layout != project.presentation.connections.end() && (endpoint == 0 || endpoint == 1)) {
            auto& reference = endpoint == 0 ? layout->second.referenceA : layout->second.referenceB;
            if (reference) {
                reference = position;
                return OperationResult{};
            }
        }
        return OperationResult{false, {error("rail.reference.missing", "Renvoi absent", id.value())}};
    });
}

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
        const auto scope=componentScope(project,startPort->second.owner);
        std::optional<PortId> other;
        if(target){
            auto found=project.schematic.ports().find(*target);
            if(found==project.schematic.ports().end())return OperationResult{false,{error("port.missing","Port cible absent",target->value())}};
            if(found->second.direction==startPort->second.direction)return OperationResult{false,{error("connection.direction","La connexion doit relier une entrée et une sortie",target->value())}};
            if(componentScope(project,found->second.owner)!=scope)return OperationResult{false,{error("connection.scope","Les deux ports n’appartiennent pas au même schéma",target->value())}};
            other=*target;
        }
        NetId railId;
        const auto output=startPort->second.direction==PortDirection::Output?std::optional<PortId>{start}:other;
        if(output)for(const auto&[id,rail]:project.schematic.nets())if(rail.scope==scope)for(const auto& c:rail.connections)if(c.endpointA==output||c.endpointB==output)railId=id;
        if(railId.empty()){auto rail=makeNet("");rail.scope=scope;railId=rail.id;auto r=project.schematic.addNet(rail);if(!r.accepted)return r;}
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
        const auto oldScope=project.schematic.nets().at(oldRail).scope;
        auto accepted = target;
        if (accepted && !project.schematic.ports().contains(*accepted)) return OperationResult{false,{error("port.missing","Port cible absent",accepted->value())}};
        if(accepted&&componentScope(project,project.schematic.ports().at(*accepted).owner)!=oldScope)return OperationResult{false,{error("connection.scope","Le port cible n’appartient pas au schéma de la connexion",accepted->value())}};
        const auto other = endpoint == 0 ? updated.endpointB : updated.endpointA;
        if (accepted && other && project.schematic.ports().at(*accepted).direction == project.schematic.ports().at(*other).direction)return OperationResult{false,{error("connection.direction","La connexion doit relier une entrée et une sortie",accepted->value())}};
        if (endpoint == 0) {updated.endpointA = accepted;updated.blockEndpointA.reset();} else {updated.endpointB = accepted;updated.blockEndpointB.reset();}
        project.schematic.removeConnection(oldRail, connectionId);

        NetId destination;
        std::optional<PortId> output;
        for (const auto candidate : {updated.endpointA, updated.endpointB}) {
            if (candidate && project.schematic.ports().at(*candidate).direction == PortDirection::Output) output = candidate;
        }
        if (output) {
            for (const auto& [id, rail] : project.schematic.nets()) {
                if(rail.scope!=oldScope)continue;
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
                auto rail = makeNet("");rail.scope=project.schematic.nets().at(oldRail).scope;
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
        auto& layout = project.presentation.connections[connectionId];
        auto& dangling = endpoint == 0 ? layout.danglingA : layout.danglingB;
        if (accepted) {
            dangling.reset();
        } else {
            dangling = position;
            layout.referenceA.reset();
            layout.referenceB.reset();
        }
        return OperationResult{};
    });
}

OperationResult ProjectService::deleteConnection(const ConnectionId& connectionId){return mutate([&](Project& project){for(const auto&[id,rail]:project.schematic.nets())if(std::ranges::any_of(rail.connections,[&](const auto& c){return c.id==connectionId;})){auto r=project.schematic.removeConnection(id,connectionId);if(!r.accepted)return r;project.presentation.connections.erase(connectionId);for(auto&[scenarioId,layout]:project.presentation.scenarioCharts){(void)scenarioId;layout.entities.erase({PowerSeriesEntity::Connection,connectionId.value()});}if(project.schematic.nets().at(id).connections.empty() && !isPublishedRail(project, id)){project.schematic.removeNet(id);project.presentation.rails.erase(id);for(auto&[scenarioId,layout]:project.presentation.scenarioCharts){(void)scenarioId;layout.entities.erase({PowerSeriesEntity::Rail,id.value()});}}return OperationResult{};}return OperationResult{false,{error("connection.missing","Connexion absente",connectionId.value())}};});}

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

OperationResult ProjectService::loadModeIntoCurrentState(const ModeId& id) {
    return mutate([&](Project& project) {
        const auto mode = project.modes.find(id);
        if (mode == project.modes.end())
            return OperationResult{false, {error("mode.missing", "Mode absent", id.value())}};
        const auto validation = validateModes(project);
        if (!validation.accepted) return validation;
        for (const auto& [componentId, enabled] : mode->second.states) {
            auto component = project.schematic.components().at(componentId);
            if (component.enabled == enabled) continue;
            component.enabled = enabled;
            const auto result = project.schematic.updateComponent(std::move(component));
            if (!result.accepted) return result;
        }
        return OperationResult{};
    });
}

OperationResult ProjectService::saveCurrentStateIntoMode(const ModeId& id) {
    return mutate([&](Project& project) {
        const auto mode = project.modes.find(id);
        if (mode == project.modes.end())
            return OperationResult{false, {error("mode.missing", "Mode absent", id.value())}};
        for (const auto& [componentId, component] : project.schematic.components())
            mode->second.states.insert_or_assign(componentId, component.enabled);
        return validateModes(project);
    });
}

std::vector<ScenarioId> ProjectService::scenariosUsingMode(const ModeId& id) const {
    std::vector<ScenarioId> references;
    const auto usesMode = [&](const TimelineSegment& segment) { return segment.mode == id; };
    for (const auto& [scenarioId, scenario] : project_.scenarios) {
        const bool uses = std::ranges::any_of(scenario.timeline, [&](const auto& item) {
            if (const auto* segment = std::get_if<TimelineSegment>(&item))
                return usesMode(*segment);
            return std::ranges::any_of(std::get<TimelineRepeatBlock>(item).segments, usesMode);
        });
        if (uses) references.push_back(scenarioId);
    }
    return references;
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
        const auto referencedBy = scenariosUsingMode(id);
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

OperationResult ProjectService::setPowerEntityStyle(const ScenarioId& scenarioId, PowerEntityKey key,
                                                    PowerEntityStyle style) {
    return mutate([&](Project& project) {
        if (!project.scenarios.contains(scenarioId))
            return OperationResult{false, {error("scenario.missing", "Scénario absent", scenarioId.value())}};
        const auto validEntity = [&] {
            const auto& schematic = project.schematic;
            switch (key.entity) {
            case PowerSeriesEntity::System: return key.entityId.empty();
            case PowerSeriesEntity::Source: {
                const auto source = schematic.components().find(ComponentId{key.entityId});
                return source != schematic.components().end() && std::holds_alternative<SourceSpec>(source->second.spec);
            }
            case PowerSeriesEntity::Component: return schematic.components().contains(ComponentId{key.entityId});
            case PowerSeriesEntity::Container: return schematic.containers().contains(ContainerId{key.entityId});
            case PowerSeriesEntity::Block: return project.blocks.contains(BlockId{key.entityId});
            case PowerSeriesEntity::Rail: return schematic.nets().contains(RailId{key.entityId});
            case PowerSeriesEntity::Port: return schematic.ports().contains(PortId{key.entityId});
            case PowerSeriesEntity::BlockPort: return hasBlockPort(project, BlockPortId{key.entityId});
            case PowerSeriesEntity::Connection:
                for (const auto& [id, rail] : schematic.nets())
                    for (const auto& edge : rail.connections)
                        if (edge.id.value() == key.entityId &&
                            (edge.endpointA || edge.blockEndpointA) && (edge.endpointB || edge.blockEndpointB))
                            return true;
                return false;
            }
            return false;
        };
        const auto [red, green, blue] = style.color;
        if (!validEntity() || red < 0 || red > 255 || green < 0 || green > 255 || blue < 0 || blue > 255)
            return OperationResult{false, {error("chart.entity.invalid", "Entité d’analyse invalide", key.entityId)}};
        project.presentation.scenarioCharts[scenarioId].entities[std::move(key)] = style;
        return OperationResult{};
    });
}

OperationResult ProjectService::setPowerMetricVisible(const ScenarioId& scenarioId, PowerSeriesMetric metric,
                                                      bool visible) {
    return mutate([&](Project& project) {
        if (!project.scenarios.contains(scenarioId))
            return OperationResult{false, {error("scenario.missing", "Scénario absent", scenarioId.value())}};
        auto& layout = project.presentation.scenarioCharts[scenarioId];
        switch (metric) {
        case PowerSeriesMetric::Input: layout.showInput = visible; break;
        case PowerSeriesMetric::Output: layout.showOutput = visible; break;
        case PowerSeriesMetric::Loss: layout.showLoss = visible; break;
        case PowerSeriesMetric::Power: layout.showPortPower = visible; break;
        case PowerSeriesMetric::Current: layout.showPortCurrent = visible; break;
        }
        return OperationResult{};
    });
}

OperationResult ProjectService::createProfile(ProfileId id,std::string name){return mutate([id=std::move(id),name=std::move(name)](Project& project){if(id.empty()||project.profiles.contains(id))return OperationResult{false,{error("profile.id","Identifiant de profil invalide",id.value())}};project.profiles.emplace(id,AnalysisProfile{id,std::move(name)});return validateProfiles(project);});}

OperationResult ProjectService::updateProfile(AnalysisProfile profile){return mutate([profile=std::move(profile)](Project& project)mutable{if(!project.profiles.contains(profile.id))return OperationResult{false,{error("profile.missing","Profil absent",profile.id.value())}};project.profiles[profile.id]=std::move(profile);return validateProfiles(project);});}

OperationResult ProjectService::deleteProfile(const ProfileId& id){return mutate([&](Project& project){if(!project.profiles.erase(id))return OperationResult{false,{error("profile.missing","Profil absent",id.value())}};return OperationResult{};});}

OperationResult ProjectService::createSnapshot(SnapshotId id,std::string name,std::string timestamp,std::string comment,std::optional<ProfileId> profile){return mutate([&](Project& project){if(id.empty()||name.empty()||std::ranges::any_of(project.snapshots,[&](const auto& snapshot){return snapshot.id==id;}))return OperationResult{false,{error("snapshot.invalid","Instantané invalide",id.value())}};if(profile&&!project.profiles.contains(*profile))return OperationResult{false,{error("profile.missing","Profil absent",profile->value())}};AnalysisSnapshot snapshot{id,std::move(name),std::move(timestamp),std::move(comment),profile};Calculator calculator;snapshot.nominal=calculator.calculate(project,std::nullopt,profile);for(auto& result:calculator.calculateScenarios(project,profile))snapshot.scenarios.emplace(result.scenario,std::move(result));project.snapshots.push_back(std::move(snapshot));return OperationResult{};});}

OperationResult ProjectService::deleteSnapshot(const SnapshotId& id){return mutate([&](Project& project){const auto count=std::erase_if(project.snapshots,[&](const auto& snapshot){return snapshot.id==id;});return count?OperationResult{}:OperationResult{false,{error("snapshot.missing","Instantané absent",id.value())}};});}

OperationResult ProjectService::createContainer(Container container,std::vector<ContainerId> children,double extraMargin,std::optional<BlockId>owner){return mutate([container=std::move(container),children=std::move(children),extraMargin,owner](Project& project){if(container.components.empty()&&container.blocks.empty()&&children.empty())return OperationResult{false,{error("container.empty","Le conteneur doit avoir au moins un membre",container.id.value())}};if(owner&&!project.blocks.contains(*owner))return OperationResult{false,{error("block.missing","Bloc absent",owner->value())}};for(auto child:children)if(!project.schematic.containers().contains(child)||child==container.id)return OperationResult{false,{error("container.child.missing","Sous-conteneur absent",child.value())}};if(owner)for(const auto&[blockId,block]:project.blocks)if(blockId!=*owner&&std::ranges::any_of(children,[&](ContainerId child){return std::ranges::find(block.containers,child)!=block.containers.end();}))return OperationResult{false,{error("container.block.scope","Un sous-conteneur appartient à un autre bloc",blockId.value())}};auto id=container.id;for(const auto&[otherId,other]:project.schematic.containers()){auto updated=other;std::erase_if(updated.components,[&](auto component){return std::ranges::find(container.components,component)!=container.components.end();});if(updated.components!=other.components){auto result=project.schematic.updateContainer(updated);if(!result.accepted)return result;}}auto result=project.schematic.addContainer(container);if(!result.accepted)return result;for(auto child:children){auto updated=project.schematic.containers().at(child);updated.parent=id;result=project.schematic.updateContainer(std::move(updated));if(!result.accepted)return result;}if(owner){auto&block=project.blocks.at(*owner);for(const auto child:children)std::erase(block.containers,child);const auto grouped=containerMembers(project,id);std::erase_if(block.components,[&](ComponentId component){return grouped.contains(component);});if(std::ranges::find(block.containers,id)==block.containers.end())block.containers.push_back(id);}project.presentation.containers[id]={{},extraMargin};return validateBlocks(project);});}

OperationResult ProjectService::updateContainer(Container container,double extraMargin){return mutate([container=std::move(container),extraMargin](Project& project){auto id=container.id;for(const auto&[otherId,other]:project.schematic.containers())if(otherId!=id){auto updated=other;std::erase_if(updated.components,[&](auto component){return std::ranges::find(container.components,component)!=container.components.end();});if(updated.components!=other.components){auto result=project.schematic.updateContainer(updated);if(!result.accepted)return result;}}auto result=project.schematic.updateContainer(container);if(!result.accepted)return result;project.presentation.containers[id].extraMargin=extraMargin;return validateBlocks(project);});}

OperationResult ProjectService::deleteContainer(const ContainerId& id) {
    return mutate([&](Project& project) -> OperationResult {
        const auto found = project.schematic.containers().find(id);
        if (found == project.schematic.containers().end())
            return {false, {error("container.missing", "Conteneur absent", id.value())}};
        const auto removed = found->second;
        auto result = project.schematic.removeContainer(id);
        if (!result.accepted) return result;

        if (removed.parent) {
            auto parent = project.schematic.containers().at(*removed.parent);
            parent.components.insert(parent.components.end(), removed.components.begin(), removed.components.end());
            for (const auto& block : removed.blocks)
                if (std::ranges::find(parent.blocks, block) == parent.blocks.end())
                    parent.blocks.push_back(block);
            result = project.schematic.updateContainer(std::move(parent));
            if (!result.accepted) return result;
        }
        for (auto& [blockId, block] : project.blocks) {
            if (!std::erase(block.containers, id) || removed.parent) continue;
            for (const auto& component : removed.components)
                if (std::ranges::find(block.components, component) == block.components.end())
                    block.components.push_back(component);
        }
        for (auto& [blockId, block] : project.blocks)
            if (block.board)
                std::erase_if(block.board->associations, [&](const auto& association) {
                    return !targetInBoardBranch(project, blockId, association.target);
                });
        project.presentation.containers.erase(id);
        for (auto& [scenarioId, layout] : project.presentation.scenarioCharts)
            layout.entities.erase({PowerSeriesEntity::Container, id.value()});
        for (auto& [profileId, profile] : project.profiles) profile.containerLossMax.erase(id);
        return validateBlocks(project);
    });
}

OperationResult ProjectService::setContainerEnabled(const ContainerId& id,bool enabled,std::optional<ModeId> modeId){return mutate([&](Project& project){if(!project.schematic.containers().contains(id))return OperationResult{false,{error("container.missing","Conteneur absent",id.value())}};if(modeId&&!project.modes.contains(*modeId))return OperationResult{false,{error("mode.missing","Mode absent",modeId->value())}};const auto members = containerResultMembers(project, id);for(auto componentId:members){if(modeId)project.modes.at(*modeId).states[componentId]=enabled;else{auto component=project.schematic.components().at(componentId);component.enabled=enabled;auto result=project.schematic.updateComponent(std::move(component));if(!result.accepted)return result;}}return modeId?validateModes(project):OperationResult{};});}
OperationResult ProjectService::createBlock(HierarchicalBlock block, std::optional<Point> position) {
    return mutate([block = std::move(block), position](Project& project) {
        const auto id = block.id;
        if (id.empty() || project.blocks.contains(id))
            return OperationResult{false, {error("block.id", "Identifiant de bloc invalide", id.value())}};
        project.blocks.emplace(id, block);
        const auto result = validateBlocks(project);
        if (result.accepted && position)
            project.presentation.blocks[id] = {*position};
        return result;
    });
}
BlockCreationResult ProjectService::createBlockFromSelection(std::string name,std::optional<BlockId>parent,std::vector<ComponentId>components,std::vector<ContainerId>containers,std::vector<BlockId>childBlocks){BlockCreationResult output;const auto blockId=newId<BlockTag>();std::vector<BlockPortId>createdPorts;output.operation=mutate([&](Project&project){
    if(name.empty())return OperationResult{false,{error("block.name","Le nom du bloc est vide")}};if(parent&&!project.blocks.contains(*parent))return OperationResult{false,{error("block.missing","Bloc parent absent",parent->value())}};if(components.empty()&&containers.empty()&&childBlocks.empty())return OperationResult{false,{error("block.selection.empty","Sélection vide")}};
    std::sort(components.begin(),components.end());components.erase(std::unique(components.begin(),components.end()),components.end());std::sort(containers.begin(),containers.end());containers.erase(std::unique(containers.begin(),containers.end()),containers.end());std::sort(childBlocks.begin(),childBlocks.end());childBlocks.erase(std::unique(childBlocks.begin(),childBlocks.end()),childBlocks.end());
    for(const auto id:components)if(!project.schematic.components().contains(id)||componentScope(project,id)!=parent)return OperationResult{false,{error("block.selection.scope","Composant hors du schéma actif",id.value())}};
    for(const auto id:childBlocks)if(!project.blocks.contains(id)||project.blocks.at(id).parent!=parent)return OperationResult{false,{error("block.selection.scope","Bloc enfant hors du schéma actif",id.value())}};

    for(const auto id:containers)if(!project.schematic.containers().contains(id))return OperationResult{false,{error("block.selection.container","Conteneur absent",id.value())}};else if(containerScope(project,id)!=parent)return OperationResult{false,{error("block.selection.scope","Conteneur hors du schéma actif",id.value())}};
    std::set<ContainerId>selectedContainers(containers.begin(),containers.end());std::vector<ContainerId>containerRoots;for(const auto id:containers){auto ancestor=project.schematic.containers().at(id).parent;bool nested=false;while(ancestor){if(selectedContainers.contains(*ancestor)){nested=true;break;}ancestor=project.schematic.containers().at(*ancestor).parent;}if(!nested)containerRoots.push_back(id);}
    for (const auto& root : containerRoots)
        for (const auto& member : containerSubtree(project, root))
            for (const auto& block : project.schematic.containers().at(member).blocks)
                if (std::ranges::find(childBlocks, block) == childBlocks.end())
                    childBlocks.push_back(block);
    std::set<BlockId>insideBlocks;std::function<void(BlockId)>collectBlocks=[&](BlockId id){if(!insideBlocks.insert(id).second)return;for(const auto&[childId,child]:project.blocks)if(child.parent==id)collectBlocks(childId);};for(const auto id:childBlocks)collectBlocks(id);
    std::set<ComponentId>inside(components.begin(),components.end());for(const auto id:containerRoots){auto members=containerMembers(project,id);inside.insert(members.begin(),members.end());}for(const auto id:childBlocks){auto members=blockMembers(project,id);inside.insert(members.begin(),members.end());}
    std::erase_if(components,[&](ComponentId id){for(const auto container:containerRoots)if(containerMembers(project,container).contains(id))return true;for(const auto child:childBlocks)if(blockMembers(project,child).contains(id))return true;return false;});
    for(const auto id:components)for(const auto&[containerId,container]:project.schematic.containers())if(std::ranges::find(container.components,id)!=container.components.end()&&!selectedContainers.contains(containerId)){auto updated=container;std::erase(updated.components,id);auto result=project.schematic.updateContainer(std::move(updated));if(!result.accepted)return result;break;}
    for(const auto id:containerRoots){auto value=project.schematic.containers().at(id);if(value.parent&&!selectedContainers.contains(*value.parent)){value.parent.reset();auto result=project.schematic.updateContainer(std::move(value));if(!result.accepted)return result;}}
    if(parent){auto&owner=project.blocks.at(*parent);for(const auto id:components)std::erase(owner.components,id);for(const auto id:containerRoots)std::erase(owner.containers,id);}
    HierarchicalBlock block{blockId,std::move(name),parent};block.components=components;block.containers=containerRoots;project.blocks.emplace(blockId,std::move(block));for(const auto id:childBlocks)project.blocks.at(id).parent=blockId;
    const auto bounds=memberBounds(project,inside,insideBlocks);project.presentation.blocks[blockId]={{bounds.valid?bounds.left-30.0:0.0,bounds.valid?bounds.top-80.0:0.0}};
    if (const auto result = pruneContainerBlockReferences(project); !result.accepted) return result;
    auto result=partitionBoundary(project,blockId,inside,insideBlocks,&createdPorts);if(!result.accepted)return result;return validateBlocks(project);
});if(output.operation.accepted){output.blockId=blockId;output.createdPorts=std::move(createdPorts);}return output;}
OperationResult ProjectService::updateBlock(HierarchicalBlock block){return mutate([block=std::move(block)](Project&project)mutable{if(!project.blocks.contains(block.id))return OperationResult{false,{error("block.missing","Bloc absent",block.id.value())}};for(auto&port:block.ports){if(!project.schematic.nets().contains(port.internalRail))return OperationResult{false,{error("rail.missing","Rail interne absent",port.internalRail.value())}};auto renamed=project.schematic.renameNet(port.internalRail,port.name);if(!renamed.accepted)return renamed;port.name=project.schematic.nets().at(port.internalRail).name;}project.blocks[block.id]=std::move(block);if(const auto result=pruneContainerBlockReferences(project);!result.accepted)return result;return validateBlocks(project);});}
OperationResult ProjectService::deleteBlock(const BlockId& id, BlockDeletion deletion) {
    return mutate([&](Project& project) -> OperationResult {
        const auto found = project_.blocks.find(id);
        if (found == project_.blocks.end())
            return {false, {error("block.missing", "Bloc absent", id.value())}};
        const auto& removed = found->second;
        const bool deleteContents = deletion == BlockDeletion::DeleteContents;
        std::set<BlockId> blocks{id};
        std::set<ComponentId> components;
        std::set<ContainerId> containers;
        if (deleteContents) {
            for (const auto& [blockId, block] : project_.blocks)
                if (strictBlockDescendant(project_, blockId, id)) blocks.insert(blockId);
            components = blockMembers(project_, id);
        } else {
            for (auto& [blockId, block] : project.blocks)
                if (block.parent == id) block.parent = removed.parent;
            if (removed.parent) {
                auto& parent = project.blocks.at(*removed.parent);
                parent.components.insert(parent.components.end(), removed.components.begin(), removed.components.end());
                parent.containers.insert(parent.containers.end(), removed.containers.begin(), removed.containers.end());
            }
        }

        std::set<BlockPortId> removedPorts;
        std::set<RailId> publishedRails;
        for (const auto& [blockId, block] : project_.blocks) {
            if (!blocks.contains(blockId)) {
                for (const auto& port : block.ports) publishedRails.insert(port.internalRail);
                continue;
            }
            for (const auto& port : block.ports) removedPorts.insert(port.id);
            if (deleteContents)
                for (const auto& container : block.containers)
                    containers.merge(containerSubtree(project_, container));
            project.blocks.erase(blockId);
        }

        for (const auto& component : components) {
            auto result = project.schematic.removeComponent(component);
            if (!result.accepted) return result;
        }
        const auto removeContainer = [&](auto&& recurse, ContainerId container) -> OperationResult {
            for (const auto& [childId, child] : project_.schematic.containers()) {
                if (child.parent != container) continue;
                auto result = recurse(recurse, childId);
                if (!result.accepted) return result;
            }
            return project.schematic.removeContainer(container);
        };
        for (const auto& container : containers) {
            const auto parent = project_.schematic.containers().at(container).parent;
            if (parent && containers.contains(*parent)) continue;
            auto result = removeContainer(removeContainer, container);
            if (!result.accepted) return result;
        }

        if (const auto result = pruneContainerBlockReferences(project); !result.accepted) return result;

        std::set<ConnectionId> remainingConnections;
        for (const auto& [railId, original] : project_.schematic.nets()) {
            const bool inside = original.scope && blocks.contains(*original.scope);
            if (deleteContents && inside) {
                if (project.schematic.nets().contains(railId)) project.schematic.removeNet(railId);
                continue;
            }
            if (!project.schematic.nets().contains(railId)) {
                if (!publishedRails.contains(railId)) continue;
                auto emptyRail = original;
                emptyRail.connections.clear();
                auto result = project.schematic.addNet(std::move(emptyRail));
                if (!result.accepted) return result;
            }
            if (inside) {
                project.schematic.setNetScope(railId, removed.parent);
                if (!original.automaticName) project.schematic.renameNet(railId, original.name);
            }
            const auto edges = project.schematic.nets().at(railId).connections;
            for (const auto& edge : edges) {
                const bool removeA = edge.blockEndpointA && removedPorts.contains(*edge.blockEndpointA);
                const bool removeB = edge.blockEndpointB && removedPorts.contains(*edge.blockEndpointB);
                if (removeA || removeB) {
                    if (deleteContents || ((!endpointAt(edge, 0).present() || removeA) &&
                                           (!endpointAt(edge, 1).present() || removeB))) {
                        project.schematic.removeConnection(railId, edge.id);
                        continue;
                    }
                    const auto detach = [&](int endpoint, const BlockPortId& port) {
                        Point position{};
                        if (inside) {
                            if (const auto layout = project.presentation.blockPorts.find(port);
                                layout != project.presentation.blockPorts.end()) position = layout->second.position;
                        } else if (const auto layout = project.presentation.blocks.find(id);
                                   layout != project.presentation.blocks.end()) {
                            position = layout->second.position;
                        }
                        project.schematic.setConnectionBlockEndpoint(railId, edge.id, endpoint, std::nullopt);
                        auto& layout = project.presentation.connections[edge.id];
                        (endpoint == 0 ? layout.danglingA : layout.danglingB) = position;
                    };
                    if (removeA) detach(0, *edge.blockEndpointA);
                    if (removeB) detach(1, *edge.blockEndpointB);
                }
                remainingConnections.insert(edge.id);
            }
            if (!edges.empty() && project.schematic.nets().at(railId).connections.empty() &&
                !publishedRails.contains(railId)) project.schematic.removeNet(railId);
        }

        const auto prune = [](auto& entries, const auto& removedIds) {
            for (const auto& entry : removedIds) entries.erase(entry);
        };
        prune(project.presentation.components, components);
        prune(project.presentation.containers, containers);
        prune(project.presentation.blocks, blocks);
        prune(project.presentation.blockPorts, removedPorts);
        std::erase_if(project.presentation.rails, [&](const auto& entry) {
            return !project.schematic.nets().contains(entry.first);
        });
        std::erase_if(project.presentation.connections, [&](const auto& entry) {
            return !remainingConnections.contains(entry.first);
        });
        for (auto& [modeId, mode] : project.modes) prune(mode.states, components);
        for (auto& [profileId, profile] : project.profiles) {
            prune(profile.sourceCurrentMax, components);
            prune(profile.sourcePowerMax, components);
            prune(profile.componentLossMax, components);
            prune(profile.containerLossMax, containers);
            prune(profile.blockLossMax, blocks);
        }
        for (auto& [blockId, block] : project.blocks)
            if (block.board)
                std::erase_if(block.board->associations, [&](const auto& association) {
                    return !targetInBoardBranch(project, blockId, association.target);
                });
        for (auto& [scenarioId, layout] : project.presentation.scenarioCharts)
            std::erase_if(layout.entities, [&](const auto& entry) {
                const auto& key = entry.first;
                switch (key.entity) {
                case PowerSeriesEntity::Component:
                case PowerSeriesEntity::Source: return components.contains(ComponentId{key.entityId});
                case PowerSeriesEntity::Container: return containers.contains(ContainerId{key.entityId});
                case PowerSeriesEntity::Block: return blocks.contains(BlockId{key.entityId});
                case PowerSeriesEntity::Rail: return !project.schematic.nets().contains(RailId{key.entityId});
                case PowerSeriesEntity::Connection: return !remainingConnections.contains(ConnectionId{key.entityId});
                case PowerSeriesEntity::Port: return !project.schematic.ports().contains(PortId{key.entityId});
                case PowerSeriesEntity::BlockPort: return removedPorts.contains(BlockPortId{key.entityId});
                case PowerSeriesEntity::System: return false;
                }
                return false;
            });
        project.schematic.normalizeRailNames();
        return validateBlocks(project);
    });
}
OperationResult ProjectService::toggleBlockEnabled(const BlockId& id,std::optional<ModeId> modeId){return mutate([&](Project& project){if(!project.blocks.contains(id))return OperationResult{false,{error("block.missing","Bloc absent",id.value())}};if(modeId&&!project.modes.contains(*modeId))return OperationResult{false,{error("mode.missing","Mode absent",modeId->value())}};const auto members=blockMembers(project,id);bool allOn=!members.empty();for(const auto componentId:members)allOn&=modeId?project.modes.at(*modeId).states.at(componentId):project.schematic.components().at(componentId).enabled;for(const auto componentId:members){if(modeId)project.modes.at(*modeId).states[componentId]=!allOn;else{auto component=project.schematic.components().at(componentId);component.enabled=!allOn;auto result=project.schematic.updateComponent(std::move(component));if(!result.accepted)return result;}}return modeId?validateModes(project):OperationResult{};});}
OperationResult ProjectService::setBlockBoard(const BlockId&id,std::optional<BoardAttachment>board){return mutate([&](Project&project){if(!project.blocks.contains(id))return OperationResult{false,{error("block.missing","Bloc absent",id.value())}};const auto previous=project.blocks.at(id).board;project.blocks.at(id).board=std::move(board);auto result=validateBlocks(project);if(!result.accepted)project.blocks.at(id).board=previous;return result;});}

BoardChangeResult ProjectService::replaceBlockBoard(const BlockId&id,BoardAttachment incoming){BoardChangeResult output;output.operation=mutate([&](Project&project){auto blockIt=project.blocks.find(id);if(blockIt==project.blocks.end())return OperationResult{false,{error("block.missing","Bloc absent",id.value())}};if(blockIt->second.board){const auto previous=*blockIt->second.board;std::map<std::string,const PhysicalComponent*> oldComponents;for(const auto&component:previous.components)oldComponents[normalizedReference(component.reference)]=&component;std::set<std::string>newReferences;for(auto&component:incoming.components){const auto key=normalizedReference(component.reference);newReferences.insert(key);if(const auto old=oldComponents.find(key);old!=oldComponents.end()){component.included=old->second->included;component.category=old->second->category;if(component.side!=old->second->side||component.packageName!=old->second->packageName||component.positionXmm!=old->second->positionXmm||component.positionYmm!=old->second->positionYmm||component.rotationDeg!=old->second->rotationDeg)output.modifiedReferences.push_back(component.reference);}else output.addedReferences.push_back(component.reference);}for(const auto&old:previous.components)if(!newReferences.contains(normalizedReference(old.reference)))output.removedReferences.push_back(old.reference);for(const auto&association:previous.associations){const auto physical=physicalComponent(incoming,association.reference);if(physical&&physical->included&&physical->category==PhysicalComponentCategory::Electrical&&targetInBoardBranch(project,id,association.target))incoming.associations.push_back({association.target,physical->reference});else output.removedAssociations.push_back(mappingLabel(project,association.target,association.reference));}}
        if(blockIt->second.board){const auto& previous=*blockIt->second.board;for(auto& layer:incoming.layers){const auto old=std::ranges::find_if(previous.layers,[&](const auto&candidate){return normalizedReference(candidate.name)==normalizedReference(layer.name)&&candidate.type==layer.type;});if(old!=previous.layers.end())layer.manualOverride=old->manualOverride;}if(std::ranges::any_of(incoming.stackupVariants,[&](const auto&variant){return variant.id==previous.selectedStackupVariant;}))incoming.selectedStackupVariant=previous.selectedStackupVariant;applyEffectiveStackup(incoming);}blockIt->second.board=std::move(incoming);return validateBlocks(project);});return output;}

BoardChangeResult ProjectService::configureBlockBoard(const BlockId&id,const std::vector<BoardComponentConfiguration>&configuration){BoardChangeResult output;output.operation=mutate([&](Project&project){auto blockIt=project.blocks.find(id);if(blockIt==project.blocks.end()||!blockIt->second.board)return OperationResult{false,{error("board.missing","Carte ODB++ absente",id.value())}};auto&board=*blockIt->second.board;for(const auto&value:configuration){auto*component=physicalComponent(board,value.reference);if(!component)return OperationResult{false,{error("board.component.missing","Référence ODB++ absente",value.reference)}};component->included=value.included;component->category=value.category;}for(auto it=board.associations.begin();it!=board.associations.end();){const auto*component=physicalComponent(board,it->reference);if(!component||!component->included||component->category!=PhysicalComponentCategory::Electrical){output.removedAssociations.push_back(mappingLabel(project,it->target,it->reference));it=board.associations.erase(it);}else ++it;}return validateBlocks(project);});return output;}

OperationResult ProjectService::updateBoardStackup(const BlockId&id,std::string variantId,const std::vector<BoardLayerStackupEdit>&edits){return mutate([&](Project&project){auto block=project.blocks.find(id);if(block==project.blocks.end()||!block->second.board)return OperationResult{false,{error("board.missing","Carte ODB++ absente",id.value())}};auto&board=*block->second.board;if(!variantId.empty()&&!std::ranges::any_of(board.stackupVariants,[&](const auto&variant){return variant.id==variantId;}))return OperationResult{false,{error("board.stackup.variant","Variante de stackup absente",variantId)}};board.selectedStackupVariant=std::move(variantId);for(auto&layer:board.layers)layer.manualOverride={};for(const auto&edit:edits){const auto layer=std::ranges::find_if(board.layers,[&](const auto&candidate){return normalizedReference(candidate.name)==normalizedReference(edit.layerName);});if(layer==board.layers.end())return OperationResult{false,{error("board.stackup.layer","Couche de stackup absente",edit.layerName)}};if(edit.thicknessMm&&*edit.thicknessMm<=0)return OperationResult{false,{error("board.stackup.thickness","L'épaisseur doit être strictement positive",edit.layerName)}};layer->manualOverride={edit.material,edit.thicknessMm};}applyEffectiveStackup(board);return validateBlocks(project);});}

BoardAssociationPreview ProjectService::previewBoardAssociation(const BlockId&id,const std::string&reference,const BoardAssociationTarget&target)const{BoardAssociationPreview output;const auto blockIt=project_.blocks.find(id);if(blockIt==project_.blocks.end()||!blockIt->second.board){output.operation={false,{error("board.missing","Carte ODB++ absente",id.value())}};return output;}const auto&board=*blockIt->second.board;const auto*physical=physicalComponent(board,reference);if(!physical||!physical->included||physical->category!=PhysicalComponentCategory::Electrical){output.operation={false,{error("board.component.ineligible","La référence doit être affichée et électrique",reference)}};return output;}if(!targetInBoardBranch(project_,id,target)){output.operation={false,{error("board.mapping.scope","La cible doit être un membre non vide strictement contenu dans la branche de la carte",std::visit([](const auto&value){return value.value();},target))}};return output;}const auto members=associationMembers(project_,target);std::set<std::string>conflicts;for(const auto&association:board.associations){if(association.target==target&&normalizedReference(association.reference)==normalizedReference(reference))continue;const auto existingMembers=associationMembers(project_,association.target);const bool overlap=std::ranges::any_of(members,[&](ComponentId component){return existingMembers.contains(component);});if(normalizedReference(association.reference)==normalizedReference(reference)||association.target==target||overlap)conflicts.insert(mappingLabel(project_,association.target,association.reference));}output.replacedAssociations.assign(conflicts.begin(),conflicts.end());return output;}

BoardChangeResult ProjectService::associateBoardTarget(const BlockId&id,const std::string&reference,const BoardAssociationTarget&target,bool replaceConflicts){BoardChangeResult output;auto preview=previewBoardAssociation(id,reference,target);output.operation=preview.operation;output.replacedAssociations=preview.replacedAssociations;if(!preview.operation.accepted||(!replaceConflicts&&!preview.replacedAssociations.empty())){if(output.operation.accepted)output.operation={false,{error("board.mapping.conflict","Une association existante doit être remplacée",reference)}};return output;}output.operation=mutate([&](Project&project){auto&board=*project.blocks.at(id).board;const auto members=associationMembers(project,target);std::erase_if(board.associations,[&](const auto&association){const auto existing=associationMembers(project,association.target);return normalizedReference(association.reference)==normalizedReference(reference)||association.target==target||std::ranges::any_of(members,[&](ComponentId component){return existing.contains(component);});});board.associations.push_back({target,physicalComponent(board,reference)->reference});return validateBlocks(project);});return output;}

BoardChangeResult ProjectService::dissociateBoardComponent(const BlockId&id,const std::string&reference){BoardChangeResult output;output.operation=mutate([&](Project&project){auto blockIt=project.blocks.find(id);if(blockIt==project.blocks.end()||!blockIt->second.board)return OperationResult{false,{error("board.missing","Carte ODB++ absente",id.value())}};auto&board=*blockIt->second.board;for(auto it=board.associations.begin();it!=board.associations.end();)if(normalizedReference(it->reference)==normalizedReference(reference)){output.removedAssociations.push_back(mappingLabel(project,it->target,it->reference));it=board.associations.erase(it);}else ++it;return validateBlocks(project);});return output;}

bool ProjectService::isBoardAssociationCandidate(const BlockId&id,const BoardAssociationTarget&target)const{return targetInBoardBranch(project_,id,target);}
std::optional<BoardAssociationTargetInfo> ProjectService::describeBoardAssociationTarget(const BoardAssociationTarget&target)const{const auto members=associationMembers(project_,target);if(members.empty())return std::nullopt;return BoardAssociationTargetInfo{targetTypeName(target),targetName(project_,target),targetPath(project_,target)};}
PowerW ProjectService::boardAssociationLoss(const BoardAssociationTarget&target,const AnalysisResult&analysis)const{double loss=0;for(const auto component:associationMembers(project_,target))if(const auto found=analysis.components.find(component);found!=analysis.components.end())loss+=found->second.loss.value;return{loss};}
BoardThermalMap ProjectService::computeBoardThermalMap(const BlockId&id,std::optional<ModeId>mode)const{BoardThermalMap output;const auto block=project_.blocks.find(id);if(block==project_.blocks.end()||!block->second.board){output.operation={false,{error("thermal.board.missing","Carte ODB++ absente",id.value())}};return output;}if(mode&&!project_.modes.contains(*mode)){output.operation={false,{error("thermal.mode.missing","Mode opérationnel absent",mode->value())}};return output;}const auto&board=*block->second.board;output.boardAreaMm2=boardProfileArea(board);if(output.boardAreaMm2<=1.0e-12){output.operation={false,{error("thermal.board.area","Le profil de carte ne possède pas de surface exploitable",id.value())}};return output;}const auto analysis=analyze(mode);output.analysisStatus=analysis.status;output.analysisDiagnostics=analysis.diagnostics;const auto blockResult=analysis.blocks.find(id);if(blockResult==analysis.blocks.end()){output.operation={false,{error("thermal.analysis.unavailable","Le calcul du bloc est indisponible",id.value())}};return output;}output.blockLoss=blockResult->second.loss;for(const auto&association:board.associations){const auto physical=std::ranges::find_if(board.components,[&](const auto&component){return normalizedReference(component.reference)==normalizedReference(association.reference);});if(physical==board.components.end()||!physical->included)continue;double area=0;for(const auto&feature:board.renderFeatures)if(feature.kind==BoardRenderKind::PackageOutline&&normalizedReference(feature.reference)==normalizedReference(physical->reference)&&feature.closed)area+=boardPolygonArea(feature.points);bool fallback=false;if(area<=1.0e-12){fallback=true;const double width=physical->widthMm>0?physical->widthMm:1.6;const double height=physical->heightMm>0?physical->heightMm:1.0;area=width*height;}const auto power=boardAssociationLoss(association.target,analysis);output.associatedLoss.value+=power.value;output.references.push_back({physical->reference,association.target,power,area,area>0?power.value/area:0,fallback});output.maximumDensityWPerMm2=std::max(output.maximumDensityWPerMm2,output.references.back().densityWPerMm2);}const double rawResidual=output.blockLoss.value-output.associatedLoss.value;if(rawResidual<-1.0e-9)output.operation.diagnostics.push_back({"thermal.power.excess",Severity::Warning,"La dissipation associée dépasse les pertes du bloc ; le résiduel est borné à zéro",id.value()});output.residualLoss.value=std::max(0.0,rawResidual);output.residualDensityWPerMm2=output.residualLoss.value/output.boardAreaMm2;output.maximumDensityWPerMm2=std::max(output.maximumDensityWPerMm2,output.residualDensityWPerMm2);return output;}

BlockPromotionResult ProjectService::promoteContainerToBlock(const ContainerId& containerId,
                                                             std::optional<BlockId> requestedParent) {
    BlockPromotionResult output;
    const auto blockId = newId<BlockTag>();
    std::vector<BlockPortId> createdPorts;
    output.operation = mutate([&](Project& project) {
        const auto found = project.schematic.containers().find(containerId);
        if (found == project.schematic.containers().end())
            return OperationResult{false, {error("container.missing", "Conteneur absent", containerId.value())}};
        if (requestedParent && !project.blocks.contains(*requestedParent))
            return OperationResult{false, {error("block.missing", "Bloc parent absent", requestedParent->value())}};

        const auto source = found->second;
        const auto subtree = containerSubtree(project, containerId);
        const auto inside = containerResultMembers(project, containerId);
        std::set<BlockId> groupedBlocks;
        std::set<BlockId> insideBlocks;
        for (const auto& member : subtree)
            for (const auto& block : project.schematic.containers().at(member).blocks)
                groupedBlocks.insert(block);
        for (const auto& [id, block] : project.blocks)
            if (std::ranges::any_of(groupedBlocks, [&](const auto& root) {
                    return id == root || strictBlockDescendant(project, id, root);
                }))
                insideBlocks.insert(id);
        std::optional<BlockId> owner;
        for (const auto& [candidateId, block] : project.blocks)
            if (std::ranges::any_of(block.containers, [&](ContainerId id) { return subtree.contains(id); })) {
                owner = candidateId;
                break;
            }
        const auto parentBlock = owner ? owner : requestedParent;

        HierarchicalBlock block{blockId, source.name, parentBlock};
        block.components = source.components;
        for (const auto& [childId, child] : project.schematic.containers())
            if (child.parent == containerId) block.containers.push_back(childId);

        const auto directMembers = containerMembers(project, containerId);
        for (auto& [otherId, other] : project.blocks) {
            (void)otherId;
            std::erase_if(other.components, [&](ComponentId id) { return directMembers.contains(id); });
            std::erase_if(other.containers, [&](ContainerId id) { return subtree.contains(id); });
        }
        std::vector<Container> children;
        for (const auto& [childId, child] : project.schematic.containers())
            if (child.parent == containerId) { auto updated = child; updated.parent.reset(); children.push_back(std::move(updated)); }
        for (auto& child : children) {
            auto result = project.schematic.updateContainer(std::move(child));
            if (!result.accepted) return result;
        }
        auto removeResult = project.schematic.removeContainer(containerId);
        if (!removeResult.accepted) return removeResult;

        const auto layout = project.presentation.containers.find(containerId);
        Point promotedPosition = layout == project.presentation.containers.end() ? Point{} : layout->second.position;
        if (promotedPosition.x == 0 && promotedPosition.y == 0 && !inside.empty()) {
            bool initialized = false;
            for (const auto componentId : inside)
                if (const auto componentLayout = project.presentation.components.find(componentId);
                    componentLayout != project.presentation.components.end()) {
                    const auto point = componentLayout->second.position;
                    if (!initialized) { promotedPosition = point; initialized = true; }
                    else { promotedPosition.x = std::min(promotedPosition.x, point.x); promotedPosition.y = std::min(promotedPosition.y, point.y); }
                }
            if (initialized) { promotedPosition.x -= 30; promotedPosition.y -= 80; }
        }
        project.presentation.blocks[blockId] = {promotedPosition};
        project.presentation.containers.erase(containerId);
        for (auto& [profileId, profile] : project.profiles) {
            (void)profileId;
            if (const auto threshold = profile.containerLossMax.find(containerId);
                threshold != profile.containerLossMax.end()) {
                profile.blockLossMax[blockId] = threshold->second;
                profile.containerLossMax.erase(threshold);
            }
        }
        for (auto& [scenarioId, chart] : project.presentation.scenarioCharts) {
            (void)scenarioId;
            const PowerEntityKey oldKey{PowerSeriesEntity::Container, containerId.value()};
            if (const auto style = chart.entities.find(oldKey); style != chart.entities.end()) {
                chart.entities[{PowerSeriesEntity::Block, blockId.value()}] = style->second;
                chart.entities.erase(style);
            }
        }
        project.blocks.emplace(blockId, std::move(block));
        for (const auto& child : groupedBlocks)
            project.blocks.at(child).parent = blockId;
        if (const auto result = pruneContainerBlockReferences(project); !result.accepted) return result;
        for(auto&[ownerId,ownerBlock]:project.blocks){(void)ownerId;if(!ownerBlock.board)continue;for(auto&association:ownerBlock.board->associations)if(const auto*target=std::get_if<ContainerId>(&association.target);target&&*target==containerId)association.target=blockId;}
        auto partition=partitionBoundary(project,blockId,inside,insideBlocks,&createdPorts);if(!partition.accepted)return partition;return validateBlocks(project);
    });
    if (output.operation.accepted) {
        output.blockId = blockId;
        output.createdPorts = std::move(createdPorts);
    }
    return output;
}

OperationResult ProjectService::addBlockPort(const BlockId& blockId, const RailId& railId,
                                             PortDirection direction, std::string name) {
    return mutate([&](Project& project) {
        if (!project.blocks.contains(blockId)) return OperationResult{false, {error("block.missing", "Bloc absent", blockId.value())}};
        if (!project.schematic.nets().contains(railId)) return OperationResult{false, {error("rail.missing", "Rail absent", railId.value())}};
        auto& block = project.blocks.at(blockId);
        if (std::ranges::any_of(block.ports, [&](const auto& port) { return port.internalRail == railId; }))
            return OperationResult{false, {error("block.port.duplicate", "Ce rail possède déjà un port", railId.value())}};
        if (name.empty()) name = project.schematic.nets().at(railId).name;
        name=uniquePortName(block,std::move(name));auto renameResult=project.schematic.renameNet(railId,name);if(!renameResult.accepted)return renameResult;name=project.schematic.nets().at(railId).name;
        const auto portId=newId<BlockPortTag>();block.ports.push_back({portId, std::move(name), direction, railId});
        auto scopeResult=project.schematic.setNetScope(railId,blockId);if(!scopeResult.accepted)return scopeResult;
        bool attached = false;
        const auto connections = project.schematic.nets().at(railId).connections;
        for (const auto& connection : connections) {
            for (int endpoint : {0, 1}) {
                if (endpointAt(connection, endpoint).present()) continue;
                auto result = project.schematic.setConnectionBlockEndpoint(railId, connection.id, endpoint, portId);
                if (!result.accepted) return result;
                auto& layout = project.presentation.connections[connection.id];
                auto& position = endpoint == 0 ? layout.danglingA : layout.danglingB;
                if (position)
                    project.presentation.blockPorts.try_emplace(portId, BlockPortLayout{*position});
                position.reset();
                attached = true;
            }
        }
        if(!attached&&direction==PortDirection::Output){std::optional<PortId>producer;for(const auto&connection:project.schematic.nets().at(railId).connections)for(auto endpoint:{connection.endpointA,connection.endpointB})if(endpoint&&project.schematic.ports().at(*endpoint).direction==PortDirection::Output)producer=endpoint;if(!producer)return OperationResult{false,{error("block.port.source.missing","Aucun producteur interne sur ce rail",railId.value())}};Connection branch{newId<ConnectionTag>()};branch.endpointA=producer;branch.blockEndpointB=portId;auto r=project.schematic.addConnection(railId,branch);if(!r.accepted)return r;}
        return validateBlocks(project);
    });
}

OperationResult ProjectService::setBlockPortNoConnect(const BlockId& blockId, const BlockPortId& portId,
                                                     bool internal, bool marked) {
    return mutate([&](Project& project) {
        const auto block = project.blocks.find(blockId);
        if (block != project.blocks.end()) {
            auto port = std::ranges::find(block->second.ports, portId, &BlockPort::id);
            if (port != block->second.ports.end()) {
                (internal ? port->internalNc : port->externalNc) = marked;
                return OperationResult{};
            }
        }
        return OperationResult{false, {error("block.port.missing", "Port de bloc absent", portId.value())}};
    });
}

OperationResult ProjectService::updateBlockPort(const BlockId& blockId, BlockPort port) {
    return mutate([&](Project& project) {
        if (!project.blocks.contains(blockId)) return OperationResult{false, {error("block.missing", "Bloc absent", blockId.value())}};
        auto& ports = project.blocks.at(blockId).ports;
        const auto found = std::ranges::find_if(ports, [&](const auto& value) { return value.id == port.id; });
        if (found == ports.end()) return OperationResult{false, {error("block.port.missing", "Port de bloc absent", port.id.value())}};
        if (!project.schematic.nets().contains(port.internalRail)) return OperationResult{false, {error("rail.missing", "Rail interne absent", port.internalRail.value())}};
        auto renameResult=project.schematic.renameNet(port.internalRail,port.name);if(!renameResult.accepted)return renameResult;port.name=project.schematic.nets().at(port.internalRail).name;
        *found = std::move(port);
        return validateBlocks(project);
    });
}

OperationResult ProjectService::deleteBlockPort(const BlockId& blockId, const BlockPortId& portId) {
    return mutate([&](Project& project) {
        if (!project.blocks.contains(blockId)) return OperationResult{false, {error("block.missing", "Bloc absent", blockId.value())}};
        auto& ports = project.blocks.at(blockId).ports;
        const auto previous = ports.size();
        std::erase_if(ports, [&](const auto& port) { return port.id == portId; });
        if (ports.size() == previous) return OperationResult{false, {error("block.port.missing", "Port de bloc absent", portId.value())}};
        for(const auto&[railId,rail]:project.schematic.nets())for(const auto&connection:rail.connections){if(connection.blockEndpointA==portId){auto r=project.schematic.setConnectionBlockEndpoint(railId,connection.id,0,std::nullopt);if(!r.accepted)return r;}if(connection.blockEndpointB==portId){auto r=project.schematic.setConnectionBlockEndpoint(railId,connection.id,1,std::nullopt);if(!r.accepted)return r;}}
        project.presentation.blockPorts.erase(portId);
        for (auto& [scenario, chart] : project.presentation.scenarioCharts)
            chart.entities.erase({PowerSeriesEntity::BlockPort, portId.value()});
        return OperationResult{};
    });
}

OperationResult ProjectService::synchronizeBlockPorts(const BlockId& blockId, bool removeUnused) {
    return mutate([&](Project& project) {
        if (!project.blocks.contains(blockId)) return OperationResult{false, {error("block.missing", "Bloc absent", blockId.value())}};
        auto& block = project.blocks.at(blockId);
        std::map<RailId, PortDirection> boundary;
        auto result = boundaryDirections(project, blockMembers(project, blockId), &boundary);
        if (!result.accepted) return result;
        for(const auto&[railId,rail]:project.schematic.nets())if(rail.scope==blockId){auto existing=std::ranges::find_if(block.ports,[&](const auto&p){return p.internalRail==railId;});if(existing!=block.ports.end()){boundary[railId]=existing->direction;continue;}bool producer=false,consumer=false;for(const auto&connection:rail.connections)for(auto endpoint:{connection.endpointA,connection.endpointB})if(endpoint){const auto direction=project.schematic.ports().at(*endpoint).direction;producer|=direction==PortDirection::Output;consumer|=direction==PortDirection::Input;}if(producer!=consumer||consumer)boundary[railId]=producer?PortDirection::Output:PortDirection::Input;}
        if (removeUnused) {
            for (const auto& port : block.ports) {
                if (boundary.contains(port.internalRail)) continue;
                project.presentation.blockPorts.erase(port.id);
                for (auto& [scenario, chart] : project.presentation.scenarioCharts)
                    chart.entities.erase({PowerSeriesEntity::BlockPort, port.id.value()});
            }
            std::erase_if(block.ports, [&](const auto& port) { return !boundary.contains(port.internalRail); });
        }
        for (auto& port : block.ports)
            if (const auto direction = boundary.find(port.internalRail); direction != boundary.end()) {
                port.direction = direction->second;
                auto renamed=project.schematic.renameNet(port.internalRail,port.name);if(!renamed.accepted)return renamed;port.name=project.schematic.nets().at(port.internalRail).name;
            }
        for (const auto& [railId, direction] : boundary)
            if (std::ranges::none_of(block.ports, [&](const auto& port) { return port.internalRail == railId; })) {
                const auto& rail = project.schematic.nets().at(railId);auto portName=uniquePortName(block,rail.name);auto renamed=project.schematic.renameNet(railId,portName);if(!renamed.accepted)return renamed;portName=project.schematic.nets().at(railId).name;
                const auto portId=newId<BlockPortTag>();block.ports.push_back({portId, std::move(portName), direction, railId});project.schematic.setNetScope(railId,blockId);const auto connections=project.schematic.nets().at(railId).connections;for(const auto&connection:connections){if(!connection.endpointA&&!connection.blockEndpointA){project.schematic.setConnectionBlockEndpoint(railId,connection.id,0,portId);project.presentation.connections[connection.id].danglingA.reset();}if(!connection.endpointB&&!connection.blockEndpointB){project.schematic.setConnectionBlockEndpoint(railId,connection.id,1,portId);project.presentation.connections[connection.id].danglingB.reset();}}
            }
        return validateBlocks(project);
    });
}

OperationResult ProjectService::setBlockPortPosition(const BlockId& blockId, const BlockPortId& portId, Point position) {
    return mutate([&](Project& project) {
        if (!project.blocks.contains(blockId) || std::ranges::none_of(project.blocks.at(blockId).ports, [&](const auto& port){ return port.id == portId; }))
            return OperationResult{false, {error("block.port.missing", "Port de bloc absent", portId.value())}};
        project.presentation.blockPorts[portId] = {position};
        return OperationResult{};
    });
}

OperationResult ProjectService::connectToBlockPort(const BlockId& blockId,
                                                   const BlockPortId& blockPortId,
                                                   const PortId& externalPort) {
    return mutate([&](Project& project) {
        if (!project.blocks.contains(blockId) || !project.schematic.ports().contains(externalPort))
            return OperationResult{false, {error("block.port.connection.invalid", "Port ou bloc absent")}};
        const auto& block = project.blocks.at(blockId);
        const auto published = std::ranges::find_if(block.ports, [&](const auto& port) { return port.id == blockPortId; });
        if (published == block.ports.end()) return OperationResult{false, {error("block.port.missing", "Port de bloc absent", blockPortId.value())}};
        const auto& external = project.schematic.ports().at(externalPort);
        const auto required = published->direction == PortDirection::Input ? PortDirection::Output : PortDirection::Input;
        if (external.direction != required)
            return OperationResult{false, {error("block.port.direction", "Direction de connexion incompatible", externalPort.value())}};
        const auto parentScope=block.parent;
        RailId parentRail;bool existingParentRail=false;
        for(const auto&[railId,rail]:project.schematic.nets())if(rail.scope==parentScope)for(const auto&connection:rail.connections)if(connection.endpointA==externalPort||connection.endpointB==externalPort)parentRail=railId;
        existingParentRail=!parentRail.empty();
        if(parentRail.empty()){auto rail=makeNet("");rail.scope=parentScope;parentRail=rail.id;auto result=project.schematic.addNet(rail);if(!result.accepted)return result;}
        for(const auto&connection:project.schematic.nets().at(parentRail).connections)if(connection.blockEndpointA==blockPortId||connection.blockEndpointB==blockPortId)return OperationResult{false,{error("block.port.connected","Ce port est déjà raccordé au niveau parent",blockPortId.value())}};
        if(existingParentRail&&published->direction==PortDirection::Output){const auto connections=project.schematic.nets().at(parentRail).connections;for(const auto&connection:connections){if(connection.endpointA==externalPort&&!connection.endpointB&&!connection.blockEndpointB)return project.schematic.setConnectionBlockEndpoint(parentRail,connection.id,1,blockPortId);if(connection.endpointB==externalPort&&!connection.endpointA&&!connection.blockEndpointA)return project.schematic.setConnectionBlockEndpoint(parentRail,connection.id,0,blockPortId);}}
        Connection connection{newId<ConnectionTag>()};connection.endpointA=externalPort;connection.blockEndpointB=blockPortId;
        return project.schematic.addConnection(parentRail,std::move(connection));
    });
}

OperationResult ProjectService::connectInternalBlockPort(const BlockId&blockId,const BlockPortId&blockPortId,const PortId&internalPort){return mutate([&](Project&project){
    if(!project.blocks.contains(blockId)||!project.schematic.ports().contains(internalPort))return OperationResult{false,{error("block.port.connection.invalid","Port ou bloc absent")}};
    const auto&block=project.blocks.at(blockId);const auto published=std::ranges::find_if(block.ports,[&](const auto&port){return port.id==blockPortId;});
    if(published==block.ports.end())return OperationResult{false,{error("block.port.missing","Port de bloc absent",blockPortId.value())}};
    const auto&componentPort=project.schematic.ports().at(internalPort);
    if(componentPort.direction!=published->direction)return OperationResult{false,{error("block.port.direction","Direction incompatible avec la face interne",internalPort.value())}};
    const auto&rail=project.schematic.nets().at(published->internalRail);
    if(rail.scope!=blockId)return OperationResult{false,{error("block.port.scope","Le rail local n’appartient pas au bloc",published->internalRail.value())}};
    for(const auto&connection:rail.connections){const bool hasPort=connection.blockEndpointA==blockPortId||connection.blockEndpointB==blockPortId;const bool hasComponent=connection.endpointA==internalPort||connection.endpointB==internalPort;if(hasPort&&hasComponent)return OperationResult{false,{error("block.port.connected","Signal déjà raccordé au port interne",blockPortId.value())}};}
    Connection connection{newId<ConnectionTag>()};connection.endpointA=internalPort;connection.blockEndpointB=blockPortId;return project.schematic.addConnection(published->internalRail,std::move(connection));
});}

OperationResult ProjectService::connectBlockPortToRail(const BlockId&blockId,const BlockPortId&portId,const RailId&railId){return mutate([&](Project&project){if(!project.blocks.contains(blockId)||!project.schematic.nets().contains(railId))return OperationResult{false,{error("block.port.connection.invalid","Port, bloc ou rail absent")}};const auto&block=project.blocks.at(blockId);if(project.schematic.nets().at(railId).scope!=block.parent)return OperationResult{false,{error("block.port.scope","Le rail n’appartient pas au schéma parent",railId.value())}};const auto port=std::ranges::find_if(block.ports,[&](const auto&p){return p.id==portId;});if(port==block.ports.end())return OperationResult{false,{error("block.port.missing","Port de bloc absent",portId.value())}};for(const auto&connection:project.schematic.nets().at(railId).connections)if(connection.blockEndpointA==portId||connection.blockEndpointB==portId)return OperationResult{false,{error("block.port.connected","Port déjà raccordé",portId.value())}};if(port->direction==PortDirection::Input){std::optional<PortId>producer;for(const auto&connection:project.schematic.nets().at(railId).connections)for(auto endpoint:{connection.endpointA,connection.endpointB})if(endpoint&&project.schematic.ports().at(*endpoint).direction==PortDirection::Output)producer=endpoint;if(!producer)return OperationResult{false,{error("block.port.source.missing","Le rail parent ne possède pas de producteur",railId.value())}};Connection branch{newId<ConnectionTag>()};branch.endpointA=producer;branch.blockEndpointB=portId;return project.schematic.addConnection(railId,branch);}bool attached=false;const auto connections=project.schematic.nets().at(railId).connections;for(const auto&connection:connections){if(!connection.endpointA&&!connection.blockEndpointA){auto r=project.schematic.setConnectionBlockEndpoint(railId,connection.id,0,portId);if(!r.accepted)return r;attached=true;}if(!connection.endpointB&&!connection.blockEndpointB){auto r=project.schematic.setConnectionBlockEndpoint(railId,connection.id,1,portId);if(!r.accepted)return r;attached=true;}}if(!attached)return OperationResult{false,{error("block.port.load.missing","Le rail parent ne possède aucune branche libre",railId.value())}};return OperationResult{};});}

OperationResult ProjectService::connectConnectionEndpointToBlockPort(const ConnectionId&connectionId,int endpoint,const BlockId&blockId,const BlockPortId&portId){return mutate([&](Project&project){if(!project.blocks.contains(blockId)||endpoint<0||endpoint>1)return OperationResult{false,{error("block.port.connection.invalid","Connexion ou bloc invalide")}};const auto&block=project.blocks.at(blockId);const auto published=std::ranges::find_if(block.ports,[&](const auto&p){return p.id==portId;});if(published==block.ports.end())return OperationResult{false,{error("block.port.missing","Port absent",portId.value())}};for(const auto&[railId,rail]:project.schematic.nets())for(const auto&connection:rail.connections)if(connection.id==connectionId){const bool internalFace=railId==published->internalRail&&rail.scope==blockId;const bool parentFace=rail.scope==block.parent;if(!internalFace&&!parentFace)return OperationResult{false,{error("block.port.scope","Connexion hors des faces du port",connectionId.value())}};const auto other=endpoint==0?connection.endpointB:connection.endpointA;if(other){const auto direction=project.schematic.ports().at(*other).direction;const bool compatible=internalFace?direction==published->direction:direction!=published->direction;if(!compatible)return OperationResult{false,{error("block.port.direction","Direction incompatible avec la face du port",other->value())}};}if(parentFace)for(const auto&candidate:rail.connections)if(candidate.id!=connectionId&&(candidate.blockEndpointA==portId||candidate.blockEndpointB==portId))return OperationResult{false,{error("block.port.connected","Port déjà raccordé au niveau parent",portId.value())}};return project.schematic.setConnectionBlockEndpoint(railId,connectionId,endpoint,portId);}return OperationResult{false,{error("connection.missing","Connexion absente",connectionId.value())}};});}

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
