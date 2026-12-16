// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "domain/model.h"
#include "domain/custom_law.h"
#include <algorithm>
#include <charconv>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <random>
#include <set>
#include <functional>
#include <sstream>
namespace pbt::domain {
std::string makeUuid(){static thread_local std::mt19937_64 g{std::random_device{}()};std::uniform_int_distribution<unsigned>d(0,255);unsigned char b[16];for(auto&x:b)x=static_cast<unsigned char>(d(g));b[6]=(b[6]&15)|64;b[8]=(b[8]&63)|128;std::ostringstream s;for(int i=0;i<16;++i){if(i==4||i==6||i==8||i==10)s<<'-';s<<std::hex<<std::setw(2)<<std::setfill('0')<<int(b[i]);}return s.str();}
static Diagnostic err(std::string c,std::string m,std::string id={}){return{std::move(c),Severity::Error,std::move(m),std::move(id)};}static bool fin(double v){return std::isfinite(v);}
static OperationResult validateComponent(const Component&c){OperationResult r;auto bad=[&](std::string m){r.accepted=false;r.diagnostics.push_back(err("component.parameter",m,c.id.value()));};std::visit([&](const auto&x){using T=std::decay_t<decltype(x)>;if constexpr(std::is_same_v<T,SourceSpec>||std::is_same_v<T,LinearConverterSpec>){if(!fin(x.outputVoltage.value)||x.outputVoltage.value==0)bad("Tension invalide");}else if constexpr(std::is_same_v<T,ConstantPowerLoadSpec>){if(!fin(x.requestedPower.value)||x.requestedPower.value<0)bad("Puissance invalide");}else if constexpr(std::is_same_v<T,DcDcConverterSpec>){if(!fin(x.outputVoltage.value)||x.outputVoltage.value==0||x.curve.empty())bad("Courbe invalide");double last=-1;for(auto p:x.curve){if(!fin(p.outputPower.value)||p.outputPower.value<0||p.outputPower.value<=last||!fin(p.efficiency.value)||p.efficiency.value<=0||p.efficiency.value>1)bad("Point de courbe invalide");last=p.outputPower.value;}}else{if(!fin(x.outputVoltage.value)||x.outputVoltage.value==0||!validateCustomLawExpression(x.expression))bad("Loi personnalisée invalide");}},c.spec);return r;}
OperationResult Schematic::addComponent(Component c){if(c.id.empty()||components_.contains(c.id))return{false,{err("component.id","Identifiant invalide")}};auto r=validateComponent(c);if(!r.accepted)return r;if(c.input)ports_.emplace(*c.input,Port{*c.input,c.id,PortDirection::Input,"input"});if(c.output)ports_.emplace(*c.output,Port{*c.output,c.id,PortDirection::Output,"output"});components_.emplace(c.id,std::move(c));return r;}
OperationResult Schematic::updateComponent(Component c){auto current=components_.find(c.id);if(current==components_.end())return{false,{err("component.missing","Composant absent",c.id.value())}};if(c.input!=current->second.input||c.output!=current->second.output||c.spec.index()!=current->second.spec.index())return{false,{err("component.structure","La modification ne peut pas changer le type ou les ports",c.id.value())}};auto r=validateComponent(c);if(r.accepted){current->second=std::move(c);refreshAutomaticRailNames();}return r;}
OperationResult Schematic::removeComponent(const ComponentId&id){auto component=components_.find(id);if(component==components_.end())return{false,{err("component.missing","Composant absent",id.value())}};std::set<PortId> removedPorts;if(component->second.input)removedPorts.insert(*component->second.input);if(component->second.output)removedPorts.insert(*component->second.output);for(auto&[railId,rail]:nets_){(void)railId;std::erase_if(rail.connections,[&](const auto& connection){return(connection.endpointA&&removedPorts.contains(*connection.endpointA))||(connection.endpointB&&removedPorts.contains(*connection.endpointB));});}std::erase_if(nets_,[](const auto& entry){return entry.second.connections.empty();});for(auto&[containerId,container]:containers_){(void)containerId;std::erase(container.components,id);}for(auto port:removedPorts)ports_.erase(port);components_.erase(component);return{};}
namespace {
std::string uniqueRailName(const std::map<NetId,Net>& rails,const NetId& excluded,const std::string& base,const std::optional<BlockId>&scope){auto available=[&](const std::string& candidate){return std::ranges::none_of(rails,[&](const auto& entry){return entry.first!=excluded&&entry.second.scope==scope&&entry.second.name==candidate;});};if(available(base))return base;for(int suffix=1;;++suffix){auto candidate=base+"-"+std::to_string(suffix);if(available(candidate))return candidate;}}
std::string voltageLabel(double value){char buffer[64];const auto result=std::to_chars(buffer,buffer+sizeof(buffer),value,std::chars_format::general,12);return std::string(buffer,result.ptr)+"V";}
std::optional<double> railVoltage(const Net& rail,const std::map<PortId,Port>& ports,const std::map<ComponentId,Component>& components){for(const auto& connection:rail.connections)for(const auto endpoint:{connection.endpointA,connection.endpointB})if(endpoint){const auto port=ports.find(*endpoint);if(port!=ports.end()&&port->second.direction==PortDirection::Output){const auto& component=components.at(port->second.owner);return std::visit([](const auto& spec)->std::optional<double>{using T=std::decay_t<decltype(spec)>;if constexpr(std::is_same_v<T,ConstantPowerLoadSpec>)return{};else return spec.outputVoltage.value;},component.spec);}}return{};}
std::string automaticRailBase(const Net& rail,const std::map<PortId,Port>& ports,const std::map<ComponentId,Component>& components){const auto voltage=railVoltage(rail,ports,components);return voltage?voltageLabel(*voltage):"Rail";}
}
OperationResult Schematic::refreshAutomaticRailNames(){for(auto&[id,rail]:nets_)if(rail.automaticName){const auto base=automaticRailBase(rail,ports_,components_);if(rail.name!=base&&!rail.name.starts_with(base+"-"))rail.name.clear();}for(auto&[id,rail]:nets_)if(rail.automaticName&&rail.name.empty())rail.name=uniqueRailName(nets_,id,automaticRailBase(rail,ports_,components_),rail.scope);return{};}
OperationResult Schematic::normalizeRailNames(){for(auto&[id,rail]:nets_)if(rail.name.empty())rail.automaticName=true;return refreshAutomaticRailNames();}
OperationResult Schematic::addNet(Net n){if(n.id.empty()||nets_.contains(n.id))return{false,{err("rail.id","Rail invalide")}};if(n.name.empty())n.automaticName=true;const auto id=n.id;if(n.automaticName&&std::ranges::any_of(nets_,[&](const auto& entry){return entry.second.scope==n.scope&&entry.second.name==n.name;}))n.name.clear();else if(!n.automaticName)n.name=uniqueRailName(nets_,id,n.name,n.scope);nets_.emplace(id,std::move(n));return refreshAutomaticRailNames();}
OperationResult Schematic::renameNet(const NetId&id,std::string name){auto rail=nets_.find(id);if(rail==nets_.end())return{false,{err("rail.missing","Rail absent",id.value())}};if(name.empty()){rail->second.automaticName=true;rail->second.name.clear();return refreshAutomaticRailNames();}rail->second.automaticName=false;rail->second.name=uniqueRailName(nets_,id,name,rail->second.scope);return{};}
OperationResult Schematic::setNetScope(const NetId&id,std::optional<BlockId>scope){auto rail=nets_.find(id);if(rail==nets_.end())return{false,{err("rail.missing","Rail absent",id.value())}};rail->second.scope=std::move(scope);return{};}
OperationResult Schematic::removeNet(const NetId&id){if(!nets_.erase(id))return{false,{err("rail.missing","Rail absent",id.value())}};return{};}
static OperationResult validateContainer(const Container& c,const std::map<ContainerId,Container>& containers,const std::map<ComponentId,Component>& components){if(c.id.empty()||(c.parent&&(!containers.contains(*c.parent)||*c.parent==c.id)))return{false,{err("container.invalid","Conteneur invalide",c.id.value())}};for(auto id:c.components)if(!components.contains(id))return{false,{err("container.component.missing","Composant absent",id.value())}};if(std::set<ComponentId>(c.components.begin(),c.components.end()).size()!=c.components.size())return{false,{err("container.component.duplicate","Composant dupliqué",c.id.value())}};for(const auto&[id,other]:containers)if(id!=c.id)for(auto component:c.components)if(std::ranges::find(other.components,component)!=other.components.end())return{false,{err("container.component.owned","Composant déjà affecté",component.value())}};auto parent=c.parent;while(parent){if(*parent==c.id)return{false,{err("container.cycle","Cycle de conteneurs",c.id.value())}};auto found=containers.find(*parent);if(found==containers.end())break;parent=found->second.parent;}return{};}
OperationResult Schematic::addContainer(Container c){if(containers_.contains(c.id))return{false,{err("container.invalid","Conteneur invalide",c.id.value())}};auto result=validateContainer(c,containers_,components_);if(result.accepted)containers_.emplace(c.id,std::move(c));return result;}
OperationResult Schematic::updateContainer(Container c){if(!containers_.contains(c.id))return{false,{err("container.missing","Conteneur absent",c.id.value())}};auto result=validateContainer(c,containers_,components_);if(result.accepted)containers_[c.id]=std::move(c);return result;}
OperationResult Schematic::removeContainer(const ContainerId&id){if(!containers_.contains(id))return{false,{err("container.missing","Conteneur absent",id.value())}};for(const auto&[otherId,container]:containers_)if(otherId!=id&&container.parent==id)return{false,{err("container.not_empty","Le conteneur possède un sous-conteneur",id.value())}};containers_.erase(id);return{};}
OperationResult Schematic::addConnection(const NetId&railId,Connection connection){auto rail=nets_.find(railId);if(rail==nets_.end()||connection.id.empty())return{false,{err("connection.invalid","Connexion invalide")}};for(const auto&[_,r]:nets_)for(const auto&c:r.connections)if(c.id==connection.id)return{false,{err("connection.duplicate","Connexion dupliquée")}};auto validPort=[&](const std::optional<PortId>&p){return!p||ports_.contains(*p);};if(!validPort(connection.endpointA)||!validPort(connection.endpointB))return{false,{err("connection.port","Port absent")}};if(connection.endpointA&&connection.endpointB&&ports_.at(*connection.endpointA).direction==ports_.at(*connection.endpointB).direction)return{false,{err("connection.direction","La connexion doit relier une entrée et une sortie")}};for(const auto*endpoint:{&connection.endpointA,&connection.endpointB})if(*endpoint&&ports_.at(**endpoint).direction==PortDirection::Input)for(const auto&[_,r]:nets_)for(const auto&c:r.connections)if(c.endpointA==**endpoint||c.endpointB==**endpoint)return{false,{err("connection.input.occupied","Entrée déjà raccordée")}};std::optional<PortId> output;for(const auto endpoint:{connection.endpointA,connection.endpointB})if(endpoint&&ports_.at(*endpoint).direction==PortDirection::Output)output=endpoint;if(output)for(const auto&c:rail->second.connections)for(const auto endpoint:{c.endpointA,c.endpointB})if(endpoint&&ports_.at(*endpoint).direction==PortDirection::Output&&endpoint!=output)return{false,{err("rail.multiple_outputs","Un rail ne peut avoir qu'une sortie productrice",railId.value())}};rail->second.connections.push_back(std::move(connection));return refreshAutomaticRailNames();}
OperationResult Schematic::setConnectionEndpoint(const NetId&railId,const ConnectionId&id,int index,std::optional<PortId>port){auto rail=nets_.find(railId);if(rail==nets_.end()||index<0||index>1)return{false,{err("connection.missing","Connexion absente")}};auto it=std::find_if(rail->second.connections.begin(),rail->second.connections.end(),[&](const auto&c){return c.id==id;});if(it==rail->second.connections.end())return{false,{err("connection.missing","Connexion absente")}};auto original=*it;auto updated=original;if(index==0){updated.endpointA=port;if(port)updated.blockEndpointA.reset();}else{updated.endpointB=port;if(port)updated.blockEndpointB.reset();}rail->second.connections.erase(it);auto r=addConnection(railId,updated);if(!r.accepted)rail->second.connections.push_back(std::move(original));return r;}
OperationResult Schematic::setConnectionBlockEndpoint(const NetId&railId,const ConnectionId&id,int index,std::optional<BlockPortId>port){auto rail=nets_.find(railId);if(rail==nets_.end()||index<0||index>1)return{false,{err("connection.missing","Connexion absente")}};auto it=std::find_if(rail->second.connections.begin(),rail->second.connections.end(),[&](const auto&c){return c.id==id;});if(it==rail->second.connections.end())return{false,{err("connection.missing","Connexion absente")}};if(index==0){it->blockEndpointA=port;if(port)it->endpointA.reset();}else{it->blockEndpointB=port;if(port)it->endpointB.reset();}return{};}
OperationResult Schematic::removeConnection(const NetId&railId,const ConnectionId&id){auto rail=nets_.find(railId);if(rail==nets_.end())return{false,{err("rail.missing","Rail absent")}};auto n=std::erase_if(rail->second.connections,[&](const auto&c){return c.id==id;});return n?OperationResult{}:OperationResult{false,{err("connection.missing","Connexion absente")}};}
static Component base(std::string n,ComponentSpec s,bool in,bool out){Component c{newId<ComponentTag>(),std::move(n),true,std::move(s)};if(in)c.input=newId<PortTag>();if(out)c.output=newId<PortTag>();return c;}Component makeSource(std::string n,VoltageV v){return base(std::move(n),SourceSpec{v},false,true);}Component makeLoad(std::string n,PowerW p){return base(std::move(n),ConstantPowerLoadSpec{p},true,false);}Component makeLinearConverter(std::string n,VoltageV v){return base(std::move(n),LinearConverterSpec{v},true,true);}Component makeDcDcConverter(std::string n,VoltageV v,std::vector<EfficiencyPoint>c){return base(std::move(n),DcDcConverterSpec{v,std::move(c)},true,true);}Component makeCustomLawComponent(std::string n,VoltageV v,std::string expression){return base(std::move(n),CustomLawComponentSpec{v,std::move(expression)},true,true);}Net makeNet(std::string n){return{newId<NetTag>(),std::move(n),{}};}
OperationResult validateModes(const Project&p){OperationResult r;for(const auto&[modeId,mode]:p.modes){for(const auto&[componentId,c]:p.schematic.components()){(void)c;if(!mode.states.contains(componentId)){r.accepted=false;r.diagnostics.push_back(err("mode.incomplete","État absent",modeId.value()));}}for(const auto&[componentId,state]:mode.states){(void)state;if(!p.schematic.components().contains(componentId)){r.accepted=false;r.diagnostics.push_back(err("mode.component.missing","Composant absent",componentId.value()));}}}return r;}
std::vector<TimelineSegment> expandedTimeline(const OperationalScenario& scenario){std::vector<TimelineSegment> result;for(const auto& item:scenario.timeline)std::visit([&](const auto& value){using T=std::decay_t<decltype(value)>;if constexpr(std::is_same_v<T,TimelineSegment>)result.push_back(value);else for(std::size_t repetition=0;repetition<value.repetitions;++repetition)result.insert(result.end(),value.segments.begin(),value.segments.end());},item);return result;}
OperationResult validateScenarios(const Project&p){OperationResult r;for(const auto&[scenarioId,scenario]:p.scenarios){if(scenario.id.empty()||!fin(scenario.marginFactor)||scenario.marginFactor<1){r.accepted=false;r.diagnostics.push_back(err("scenario.margin","Facteur de marge invalide",scenarioId.value()));}std::size_t occurrences=0;auto validateSegment=[&](const TimelineSegment& segment){if(!p.modes.contains(segment.mode)){r.accepted=false;r.diagnostics.push_back(err("scenario.mode.missing","Mode référencé absent",scenarioId.value()));}if(!fin(segment.duration.value)||segment.duration.value<=0){r.accepted=false;r.diagnostics.push_back(err("scenario.duration","Durée de segment invalide",scenarioId.value()));}};for(const auto&item:scenario.timeline)std::visit([&](const auto& value){using T=std::decay_t<decltype(value)>;if constexpr(std::is_same_v<T,TimelineSegment>){++occurrences;validateSegment(value);}else{if(value.segments.empty()||value.repetitions==0||value.repetitions>maxTimelineOccurrences||value.segments.size()>maxTimelineOccurrences/value.repetitions){r.accepted=false;r.diagnostics.push_back(err("scenario.repeat.invalid","Bloc répété invalide",scenarioId.value()));}else occurrences+=value.segments.size()*value.repetitions;for(const auto& segment:value.segments)validateSegment(segment);}},item);if(occurrences>maxTimelineOccurrences){r.accepted=false;r.diagnostics.push_back(err("scenario.timeline.too_large","Chronologie développée trop grande",scenarioId.value()));}}return r;}
OperationResult validateProfiles(const Project&p){OperationResult r;auto invalid=[&](double value){return!fin(value)||value<0;};for(const auto&[profileId,profile]:p.profiles){if(profile.id.empty()){r.accepted=false;r.diagnostics.push_back(err("profile.id","Identifiant de profil invalide",profileId.value()));}for(const auto&[id,value]:profile.sourceCurrentMax)if(!p.schematic.components().contains(id)||invalid(value.value)){r.accepted=false;r.diagnostics.push_back(err("profile.source.current","Seuil de courant source invalide",id.value()));}for(const auto&[id,value]:profile.sourcePowerMax)if(!p.schematic.components().contains(id)||invalid(value.value)){r.accepted=false;r.diagnostics.push_back(err("profile.source.power","Seuil de puissance source invalide",id.value()));}for(const auto&[id,value]:profile.componentLossMax)if(!p.schematic.components().contains(id)||invalid(value.value)){r.accepted=false;r.diagnostics.push_back(err("profile.component.loss","Seuil de dissipation composant invalide",id.value()));}for(const auto&[id,value]:profile.containerLossMax)if(!p.schematic.containers().contains(id)||invalid(value.value)){r.accepted=false;r.diagnostics.push_back(err("profile.container.loss","Seuil de dissipation conteneur invalide",id.value()));}for(const auto&[id,value]:profile.blockLossMax)if(!p.blocks.contains(id)||invalid(value.value)){r.accepted=false;r.diagnostics.push_back(err("profile.block.loss","Seuil de dissipation bloc invalide",id.value()));}if(profile.globalLossMax&&invalid(profile.globalLossMax->value)){r.accepted=false;r.diagnostics.push_back(err("profile.global.loss","Seuil de dissipation globale invalide",profileId.value()));}}return r;}
std::size_t removeOrphanConnections(Project& project) {
    std::vector<std::pair<RailId, ConnectionId>> orphaned;
    for (const auto& [railId, rail] : project.schematic.nets())
        for (const auto& edge : rail.connections)
            if (!edge.endpointA && !edge.blockEndpointA && !edge.endpointB && !edge.blockEndpointB)
                orphaned.emplace_back(railId, edge.id);
    if (orphaned.empty()) return 0;

    std::set<RailId> published;
    for (const auto& [id, block] : project.blocks)
        for (const auto& port : block.ports)
            published.insert(port.internalRail);

    for (const auto& [railId, connectionId] : orphaned) {
        project.schematic.removeConnection(railId, connectionId);
        project.presentation.connections.erase(connectionId);
        const bool removeRail = project.schematic.nets().at(railId).connections.empty() &&
                                !published.contains(railId);
        if (removeRail) {
            project.schematic.removeNet(railId);
            project.presentation.rails.erase(railId);
        }
        for (auto& [scenario, chart] : project.presentation.scenarioCharts) {
            chart.entities.erase({PowerSeriesEntity::Connection, connectionId.value()});
            if (removeRail)
                chart.entities.erase({PowerSeriesEntity::Rail, railId.value()});
        }
    }
    return orphaned.size();
}

bool hasBlockPort(const Project& project, BlockPortId id) {
    return std::ranges::any_of(project.blocks, [&](const auto& entry) {
        return std::ranges::any_of(entry.second.ports, [&](const auto& port) { return port.id == id; });
    });
}

bool blockPortFaceConnected(const Project& project, const HierarchicalBlock& block,
                            const BlockPort& port, bool internal) {
    const auto scope = internal ? std::optional<BlockId>{block.id} : block.parent;
    return std::ranges::any_of(project.schematic.nets(), [&](const auto& entry) {
        const auto& rail = entry.second;
        return rail.scope == scope && std::ranges::any_of(rail.connections, [&](const auto& connection) {
            return connection.blockEndpointA == port.id || connection.blockEndpointB == port.id;
        });
    });
}

OperationResult validateBlockPortNoConnect(const Project& project) {
    for (const auto& [id, block] : project.blocks)
        for (const auto& port : block.ports)
            if ((port.internalNc && blockPortFaceConnected(project, block, port, true)) ||
                (port.externalNc && blockPortFaceConnected(project, block, port, false)))
                return {false, {err("block.port.nc.connected", "Retirez le marquage NC avant de raccorder cette face", port.id.value())}};
    return {};
}

std::set<ComponentId> containerResultMembers(const Project& project, ContainerId root) {
    std::set<ComponentId> members;
    std::set<ContainerId> visitedContainers;
    std::set<BlockId> visitedBlocks;
    std::function<void(BlockId)> collectBlock;
    const auto collectContainer = [&](auto&& recurse, ContainerId id, bool includeBlocks) -> void {
        const auto found = project.schematic.containers().find(id);
        if (found == project.schematic.containers().end() || !visitedContainers.insert(id).second)
            return;
        const auto& container = found->second;
        members.insert(container.components.begin(), container.components.end());
        if (includeBlocks)
            for (const auto& block : container.blocks)
                collectBlock(block);
        for (const auto& [childId, child] : project.schematic.containers())
            if (child.parent == id)
                recurse(recurse, childId, includeBlocks);
    };
    collectBlock = [&](BlockId id) {
        const auto found = project.blocks.find(id);
        if (found == project.blocks.end() || !visitedBlocks.insert(id).second)
            return;
        const auto& block = found->second;
        members.insert(block.components.begin(), block.components.end());
        for (const auto& container : block.containers)
            collectContainer(collectContainer, container, false);
        for (const auto& [childId, child] : project.blocks)
            if (child.parent == id)
                collectBlock(childId);
    };
    collectContainer(collectContainer, root, true);
    return members;
}

OperationResult validateBlocks(const Project&p){
  OperationResult r = validateBlockPortNoConnect(p);std::map<ComponentId,BlockId>ownedComponents;std::set<ContainerId>ownedContainers;std::map<ContainerId,BlockId> containerScopes;
  auto claimComponent=[&](ComponentId component,const BlockId&blockId){if(!p.schematic.components().contains(component)||(ownedComponents.contains(component)&&ownedComponents.at(component)!=blockId)){r.accepted=false;r.diagnostics.push_back(err("block.component.invalid","Composant de bloc invalide ou déjà affecté",component.value()));}else ownedComponents[component]=blockId;};
  std::function<void(ContainerId,const BlockId&)>claimContainer=[&](ContainerId container,const BlockId&blockId){if(!p.schematic.containers().contains(container)||!ownedContainers.insert(container).second){r.accepted=false;r.diagnostics.push_back(err("block.container.invalid","Conteneur invalide ou présent dans plusieurs blocs",container.value()));return;}containerScopes.emplace(container, blockId);const auto&value=p.schematic.containers().at(container);for(auto component:value.components)claimComponent(component,blockId);for(const auto&[childId,child]:p.schematic.containers())if(child.parent==container)claimContainer(childId,blockId);};
  auto containerMembers=[&](ContainerId root){std::set<ComponentId>members;std::function<void(ContainerId)>collect=[&](ContainerId current){if(!p.schematic.containers().contains(current))return;const auto&container=p.schematic.containers().at(current);members.insert(container.components.begin(),container.components.end());for(const auto&[childId,child]:p.schematic.containers())if(child.parent==current)collect(childId);};collect(root);return members;};
  auto effectiveMembers=[&](BlockId root){std::set<ComponentId>members;std::function<void(BlockId)>collect=[&](BlockId current){if(!p.blocks.contains(current))return;const auto&value=p.blocks.at(current);members.insert(value.components.begin(),value.components.end());for(const auto container:value.containers){const auto values=containerMembers(container);members.insert(values.begin(),values.end());}for(const auto&[childId,child]:p.blocks)if(child.parent==current)collect(childId);};collect(root);return members;};
  auto strictDescendant=[&](BlockId candidate,BlockId root){if(candidate==root||!p.blocks.contains(candidate))return false;auto parent=p.blocks.at(candidate).parent;while(parent){if(*parent==root)return true;if(!p.blocks.contains(*parent))return false;parent=p.blocks.at(*parent).parent;}return false;};
  for(const auto&[id,block]:p.blocks){
    if(id.empty()||block.id!=id||block.name.empty()||(block.parent&&(!p.blocks.contains(*block.parent)||*block.parent==id))){r.accepted=false;r.diagnostics.push_back(err("block.invalid","Bloc hiérarchique invalide",id.value()));continue;}
    auto parent=block.parent;while(parent){if(*parent==id){r.accepted=false;r.diagnostics.push_back(err("block.cycle","Cycle de blocs",id.value()));break;}parent=p.blocks.at(*parent).parent;}
    for(auto component:block.components)claimComponent(component,id);for(auto container:block.containers)claimContainer(container,id);
    std::set<BlockPortId>portIds;std::set<RailId>portRails;std::set<std::string>portNames;for(const auto&port:block.ports)if(port.id.empty()||port.name.empty()||!portIds.insert(port.id).second||!portRails.insert(port.internalRail).second||!portNames.insert(port.name).second||!p.schematic.nets().contains(port.internalRail)){r.accepted=false;r.diagnostics.push_back(err("block.port.invalid","Port de bloc invalide",port.id.value()));}
    if(!block.board)continue;
    auto ancestor=block.parent;while(ancestor){if(p.blocks.at(*ancestor).board){r.accepted=false;r.diagnostics.push_back(err("block.board.nested","Une carte existe déjà sur cette branche",id.value()));break;}ancestor=p.blocks.at(*ancestor).parent;}
    std::map<std::string,const PhysicalComponent*>refs;for(const auto&physical:block.board->components){std::string key=physical.reference;std::ranges::transform(key,key.begin(),[](unsigned char c){return char(std::toupper(c));});if(physical.reference.empty()||refs.contains(key)){r.accepted=false;r.diagnostics.push_back(err("board.component.invalid","Référence physique invalide ou dupliquée",physical.reference));}else refs[key]=&physical;}
    const auto branchMembers=effectiveMembers(id);std::set<std::string>mappedPhysical;std::set<BoardAssociationTarget>mappedTargets;std::set<ComponentId>claimedMembers;
    for(const auto&association:block.board->associations){
      std::string key=association.reference;std::ranges::transform(key,key.begin(),[](unsigned char c){return char(std::toupper(c));});const auto physical=refs.find(key);
      auto members=std::visit([&](const auto&target)->std::set<ComponentId>{using T=std::decay_t<decltype(target)>;if constexpr(std::is_same_v<T,ComponentId>)return p.schematic.components().contains(target)?std::set<ComponentId>{target}:std::set<ComponentId>{};else if constexpr(std::is_same_v<T,ContainerId>)return containerResultMembers(p,target);else return effectiveMembers(target);},association.target);
      bool scopeValid=!members.empty()&&std::ranges::all_of(members,[&](ComponentId component){return branchMembers.contains(component);});
      if(const auto*targetBlock=std::get_if<BlockId>(&association.target))scopeValid=strictDescendant(*targetBlock,id)&&!p.blocks.at(*targetBlock).board.has_value()&&!members.empty();
      const bool overlap=std::ranges::any_of(members,[&](ComponentId component){return claimedMembers.contains(component);});
      if(!scopeValid||physical==refs.end()||!physical->second->included||physical->second->category!=PhysicalComponentCategory::Electrical||!mappedPhysical.insert(key).second||!mappedTargets.insert(association.target).second||overlap){r.accepted=false;r.diagnostics.push_back(err("board.mapping.invalid","Association ODB++ invalide ou chevauchante",association.reference));continue;}
      claimedMembers.insert(members.begin(),members.end());
    }
  }
  for (const auto& [id, container] : p.schematic.containers()) {
    const auto owner = containerScopes.find(id);
    const auto scope = owner == containerScopes.end() ? std::nullopt : std::optional<BlockId>{owner->second};
    std::set<BlockId> unique;
    for (const auto& member : container.blocks) {
      const auto block = p.blocks.find(member);
      if (block == p.blocks.end() || block->second.parent != scope || !unique.insert(member).second) {
        r.accepted = false;
        r.diagnostics.push_back(err("container.block.scope", "Le bloc doit être un membre unique du même schéma", member.value()));
      }
    }
  }
  return r;
}
}
