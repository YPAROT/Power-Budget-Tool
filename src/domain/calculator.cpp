// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "domain/calculator.h"
#include "domain/custom_law.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <set>
namespace pbt::domain {
Project makeCalculationSnapshot(const Project& source)
{
    Project snapshot;
    snapshot.schematic = source.schematic;
    snapshot.modes = source.modes;
    snapshot.scenarios = source.scenarios;
    snapshot.profiles = source.profiles;
    for (const auto& [id, block] : source.blocks) {
        HierarchicalBlock electricalBlock{id, block.name, block.parent,
                                         block.components, block.containers, block.ports, std::nullopt};
        snapshot.blocks.emplace(id, std::move(electricalBlock));
    }
    return snapshot;
}

AnalysisResult Calculator::calculate(const Project&p,std::optional<ModeId>mid,std::optional<ProfileId>pid)const{AnalysisResult o;auto&s=p.schematic;std::map<ComponentId,bool>on;for(auto&[id,c]:s.components())on[id]=c.enabled;if(mid){auto m=p.modes.find(*mid);if(m==p.modes.end()){o.status=AnalysisStatus::Incomplete;o.diagnostics.push_back({"mode.missing",Severity::Error,"Mode absent",mid->value()});return o;}auto validation=validateModes(p);if(!validation.accepted){o.status=AnalysisStatus::Incomplete;o.diagnostics=std::move(validation.diagnostics);return o;}on=m->second.states;}std::map<PortId,NetId>pn;for(auto&[nid,n]:s.nets())for(auto&connection:n.connections){for(auto endpoint:{connection.endpointA,connection.endpointB})if(endpoint)pn[*endpoint]=nid;const bool hasA=connection.endpointA||connection.blockEndpointA,hasB=connection.endpointB||connection.blockEndpointB;if(!hasA||!hasB){o.status=AnalysisStatus::Incomplete;o.diagnostics.push_back({"connection.dangling",Severity::Error,"Terminaison pendante",connection.id.value()});}}std::set<ComponentId>vis,done;std::function<std::optional<double>(ComponentId,double)>comp;std::function<std::pair<double,bool>(NetId,double)>net;
 net=[&](NetId id,double v){double sum=0;bool ok=true;std::set<NetId>visited;std::function<void(NetId)>walk=[&](NetId current){if(!visited.insert(current).second)return;auto n=s.nets().find(current);if(n==s.nets().end()){ok=false;return;}for(const auto&connection:n->second.connections){for(auto endpoint:{connection.endpointA,connection.endpointB})if(endpoint&&s.ports().at(*endpoint).direction==PortDirection::Input){auto x=comp(s.ports().at(*endpoint).owner,v);if(x)sum+=*x;else ok=false;}for(auto blockEndpoint:{connection.blockEndpointA,connection.blockEndpointB})if(blockEndpoint){for(const auto&[blockId,block]:p.blocks){(void)blockId;auto port=std::ranges::find_if(block.ports,[&](const auto&candidate){return candidate.id==*blockEndpoint;});if(port==block.ports.end())continue;if(port->internalRail!=current)walk(port->internalRail);else for(const auto&[otherId,other]:s.nets())if(otherId!=current)for(const auto&otherConnection:other.connections)if(otherConnection.blockEndpointA==*blockEndpoint||otherConnection.blockEndpointB==*blockEndpoint)walk(otherId);}}}};walk(id);return std::pair{sum,ok};};
 comp=[&](ComponentId id,double vin)->std::optional<double>{auto it=s.components().find(id);if(it==s.components().end())return{};auto&c=it->second;if(done.contains(id))return o.components[id].input.value;if(vis.contains(id)){o.status=AnalysisStatus::Incomplete;o.components[id].state=EntityState::Error;o.diagnostics.push_back({"graph.cycle",Severity::Error,"Cycle détecté",id.value()});return{};}if(!on[id]){o.components[id].state=EntityState::Off;done.insert(id);return 0;}vis.insert(id);ComponentResult r;r.state=EntityState::Powered;r.inputVoltage=VoltageV{vin};double pout=0;bool ok=true;double vout=0;if(c.output){std::visit([&](auto&x){if constexpr(!std::is_same_v<std::decay_t<decltype(x)>,ConstantPowerLoadSpec>)vout=x.outputVoltage.value;},c.spec);if(pn.contains(*c.output)){auto d=net(pn[*c.output],vout);pout=d.first;ok=d.second;}}std::optional<double>pin;std::visit([&](auto&x){using T=std::decay_t<decltype(x)>;if constexpr(std::is_same_v<T,ConstantPowerLoadSpec>)pin=x.requestedPower.value;else if constexpr(std::is_same_v<T,LinearConverterSpec>){r.outputVoltage=x.outputVoltage;if(vin==0||std::signbit(vin)!=std::signbit(x.outputVoltage.value)||std::abs(vin)<std::abs(x.outputVoltage.value))pin={};else{r.current.value=pout/std::abs(x.outputVoltage.value);pin=std::abs(vin)*r.current.value;}}else if constexpr(std::is_same_v<T,DcDcConverterSpec>){r.outputVoltage=x.outputVoltage;double e=x.curve.back().efficiency.value;if(pout<=x.curve.front().outputPower.value)e=x.curve.front().efficiency.value;else for(size_t i=1;i<x.curve.size();++i)if(pout<=x.curve[i].outputPower.value){auto a=x.curve[i-1],b=x.curve[i];double t=(pout-a.outputPower.value)/(b.outputPower.value-a.outputPower.value);e=a.efficiency.value+t*(b.efficiency.value-a.efficiency.value);break;}pin=pout/e;}else if constexpr(std::is_same_v<T,CustomLawComponentSpec>){r.outputVoltage=x.outputVoltage;pin=evaluateCustomLaw(x.expression,pout);if(pin&&(*pin<0||*pin<pout))pin={};}else pin=pout;},c.spec);vis.erase(id);done.insert(id);if(!pin||!ok){r.state=EntityState::Error;o.status=AnalysisStatus::Incomplete;o.diagnostics.push_back({"component.calculation",Severity::Error,"Branche non calculable",id.value()});o.components[id]=r;return{};}r.input={*pin};r.output={pout};r.loss={std::max(0.0,*pin-pout)};o.globalLoss.value+=r.loss.value;o.components[id]=r;return*pin;};
 for(auto&[id,c]:s.components())if(std::holds_alternative<SourceSpec>(c.spec)&&on[id]){double v=std::get<SourceSpec>(c.spec).outputVoltage.value;vis.insert(id);double po=0;bool ok=true;if(c.output&&pn.contains(*c.output)){auto d=net(pn[*c.output],v);po=d.first;ok=d.second;}vis.erase(id);o.components[id]={ok?EntityState::Powered:EntityState::Error,{po},{po},{0},{po/std::abs(v)},{},VoltageV{v}};done.insert(id);o.totalSourcePower.value+=po;if(!ok)o.status=AnalysisStatus::Incomplete;}for(auto&[id,c]:s.components())if(!done.contains(id))o.components[id].state=on[id]?EntityState::Unpowered:EntityState::Off;
 for(const auto&[railId,rail]:s.nets()){(void)rail;std::set<RailId>group;std::function<void(RailId)>collect=[&](RailId current){if(!group.insert(current).second)return;const auto&value=s.nets().at(current);for(const auto&connection:value.connections)for(auto blockEndpoint:{connection.blockEndpointA,connection.blockEndpointB})if(blockEndpoint)for(const auto&[blockId,block]:p.blocks){(void)blockId;auto port=std::ranges::find_if(block.ports,[&](const auto&candidate){return candidate.id==*blockEndpoint;});if(port==block.ports.end())continue;if(port->internalRail!=current)collect(port->internalRail);else for(const auto&[otherId,other]:s.nets())if(otherId!=current)for(const auto&otherConnection:other.connections)if(otherConnection.blockEndpointA==*blockEndpoint||otherConnection.blockEndpointB==*blockEndpoint)collect(otherId);}};collect(railId);RailResult rr;std::optional<PortId>output;for(const auto member:group)for(const auto&connection:s.nets().at(member).connections)for(auto endpoint:{connection.endpointA,connection.endpointB})if(endpoint&&s.ports().at(*endpoint).direction==PortDirection::Output)output=endpoint;if(output){const auto&producer=o.components.at(s.ports().at(*output).owner);rr.state=producer.state;rr.voltage=producer.outputVoltage;}for(const auto member:group)for(const auto&connection:s.nets().at(member).connections){ConnectionResult cr;cr.rail=member;cr.voltage=rr.voltage;const bool hasA=connection.endpointA||connection.blockEndpointA,hasB=connection.endpointB||connection.blockEndpointB;if(!hasA||!hasB){cr.state=EntityState::Error;o.connections[connection.id]=cr;continue;}std::optional<PortId>input;for(auto endpoint:{connection.endpointA,connection.endpointB})if(endpoint&&s.ports().at(*endpoint).direction==PortDirection::Input)input=endpoint;if(input){const auto&consumer=o.components.at(s.ports().at(*input).owner);cr.state=consumer.state;cr.power=consumer.input;if(cr.voltage&&std::abs(cr.voltage->value)>0)cr.current.value=cr.power.value/std::abs(cr.voltage->value);rr.power.value+=cr.power.value;}else cr.state=rr.state;o.connections[connection.id]=cr;}if(rr.voltage&&std::abs(rr.voltage->value)>0)rr.current.value=rr.power.value/std::abs(rr.voltage->value);o.rails[railId]=rr;}
 auto blockPortOwner=[&](BlockPortId id)->std::pair<const HierarchicalBlock*,const BlockPort*>{for(const auto&[blockId,block]:p.blocks){(void)blockId;const auto found=std::ranges::find_if(block.ports,[&](const auto&port){return port.id==id;});if(found!=block.ports.end())return{&block,&*found};}return{nullptr,nullptr};};
 auto railForExternalFace=[&](const HierarchicalBlock&block,const BlockPort&port)->std::optional<RailId>{for(const auto&[railId,rail]:s.nets())if(rail.scope==block.parent&&std::ranges::any_of(rail.connections,[&](const auto&connection){return connection.blockEndpointA==port.id||connection.blockEndpointB==port.id;}))return railId;return{};};
 auto demandBeyondPort=[&](RailId start,BlockPortId boundary){double demand=0;std::set<RailId>visited;std::function<void(RailId)>walk=[&](RailId railId){if(!visited.insert(railId).second||!s.nets().contains(railId))return;const auto&rail=s.nets().at(railId);for(const auto&connection:rail.connections){for(auto endpoint:{connection.endpointA,connection.endpointB})if(endpoint){const auto&componentPort=s.ports().at(*endpoint);if(componentPort.direction==PortDirection::Input)demand+=o.components.at(componentPort.owner).input.value;}for(auto endpoint:{connection.blockEndpointA,connection.blockEndpointB})if(endpoint&&*endpoint!=boundary){const auto[block,port]=blockPortOwner(*endpoint);if(!block||!port)continue;if(port->internalRail!=railId)walk(port->internalRail);else if(const auto external=railForExternalFace(*block,*port))walk(*external);}}};walk(start);return demand;};
 for(const auto&[railId,rail]:s.nets())for(const auto&connection:rail.connections){auto result=o.connections.find(connection.id);if(result==o.connections.end())continue;bool hasComponentConsumer=false;for(auto endpoint:{connection.endpointA,connection.endpointB})if(endpoint&&s.ports().at(*endpoint).direction==PortDirection::Input)hasComponentConsumer=true;if(hasComponentConsumer)continue;for(auto endpoint:{connection.blockEndpointA,connection.blockEndpointB})if(endpoint){const auto[block,port]=blockPortOwner(*endpoint);if(!block||!port)continue;const bool externalFace=rail.scope==block->parent;const bool internalFace=rail.scope==std::optional<BlockId>{block->id};const bool consumes=externalFace?port->direction==PortDirection::Input:internalFace&&port->direction==PortDirection::Output;if(!consumes)continue;const auto downstream=externalFace?std::optional<RailId>{port->internalRail}:railForExternalFace(*block,*port);if(!downstream||!o.rails.contains(*downstream))continue;auto&value=result->second;value.power.value=demandBeyondPort(*downstream,port->id);value.state=o.rails.at(*downstream).state;if(!value.voltage)value.voltage=o.rails.at(*downstream).voltage;if(value.voltage&&std::abs(value.voltage->value)>0)value.current.value=value.power.value/std::abs(value.voltage->value);break;}}
 const auto portFlow = [](PowerW power, std::optional<VoltageV> voltage) {
   const double magnitude = voltage ? std::abs(voltage->value) : 0.0;
   return PortFlow{power, {magnitude > 0.0 ? power.value / magnitude : 0.0}};
 };
 for (const auto& [id, port] : s.ports()) {
   const auto& component = o.components.at(port.owner);
   o.ports[id] = port.direction == PortDirection::Input
       ? portFlow(component.input, component.inputVoltage)
       : portFlow(component.output, component.outputVoltage);
 }

 // Follow the receiving side of each published port, counting each input once.
 std::map<RailId, std::vector<RailId>> downstream;
 std::map<BlockPortId, RailId> receivingRail;
 const auto hasCompleteFace = [&](RailId id, BlockPortId port) {
   const auto found = s.nets().find(id);
   return found != s.nets().end() && std::ranges::any_of(found->second.connections, [&](const auto& edge) {
     return (edge.blockEndpointA == port && (edge.endpointB || edge.blockEndpointB)) ||
            (edge.blockEndpointB == port && (edge.endpointA || edge.blockEndpointA));
   });
 };
 for (const auto& [id, block] : p.blocks) {
   for (const auto& port : block.ports) {
     o.blockPorts.try_emplace(port.id);
     const auto external = railForExternalFace(block, port);
     if (port.internalNc || port.externalNc || !external ||
         !hasCompleteFace(*external, port.id) || !hasCompleteFace(port.internalRail, port.id))
       continue;
     const bool input = port.direction == PortDirection::Input;
     const auto from = input ? *external : port.internalRail;
     const auto to = input ? port.internalRail : *external;
     if (from != to) {
       downstream[from].push_back(to);
       receivingRail.emplace(port.id, to);
     }
   }
 }
 for (const auto& [id, start] : receivingRail) {
   std::set<RailId> visited;
   std::set<PortId> inputs;
   const auto walk = [&](auto&& recurse, RailId rail) -> void {
     if (!visited.insert(rail).second) return;
     for (const auto& edge : s.nets().at(rail).connections) {
       if ((!edge.endpointA && !edge.blockEndpointA) || (!edge.endpointB && !edge.blockEndpointB))
         continue;
       for (const auto& endpoint : {edge.endpointA, edge.endpointB})
         if (endpoint && s.ports().at(*endpoint).direction == PortDirection::Input)
           inputs.insert(*endpoint);
     }
     if (const auto next = downstream.find(rail); next != downstream.end())
       for (const auto target : next->second) recurse(recurse, target);
   };
   walk(walk, start);
   PowerW power;
   for (const auto input : inputs) power.value += o.ports.at(input).power.value;
   o.blockPorts.at(id) = portFlow(power, o.rails.at(start).voltage);
 }
 std::function<std::set<ComponentId>(ContainerId)> members=[&](ContainerId cid){std::set<ComponentId> all;auto it=s.containers().find(cid);if(it==s.containers().end())return all;all.insert(it->second.components.begin(),it->second.components.end());for(auto&[childId,child]:s.containers())if(child.parent==cid){auto nested=members(childId);all.insert(nested.begin(),nested.end());}return all;};
 auto connectedRails=[&](RailId start){std::set<RailId>group;std::function<void(RailId)>collect=[&](RailId current){if(!group.insert(current).second||!s.nets().contains(current))return;for(const auto&connection:s.nets().at(current).connections)for(auto endpoint:{connection.blockEndpointA,connection.blockEndpointB})if(endpoint)for(const auto&[otherId,other]:s.nets())if(otherId!=current&&std::ranges::any_of(other.connections,[&](const auto&candidate){return candidate.blockEndpointA==*endpoint||candidate.blockEndpointB==*endpoint;}))collect(otherId);};collect(start);return group;};
 struct RailConsumers {
   std::set<ComponentId> producers;
   std::set<ComponentId> consumers;
   bool hasNoConnectInput{};
   bool hasUnexplainedOpenEnd{};
 };
 std::vector<RailConsumers> networks;
 std::map<RailId, std::size_t> networkByRail;
 for (const auto& [railId, rail] : s.nets()) {
   if (networkByRail.contains(railId)) continue;
   const auto group = connectedRails(railId);
   const auto index = networks.size();
   auto& network = networks.emplace_back();
   for (const auto member : group) {
     networkByRail.emplace(member, index);
     const auto& local = s.nets().at(member);
     for (const auto& connection : local.connections) {
       if ((!connection.endpointA && !connection.blockEndpointA) ||
           (!connection.endpointB && !connection.blockEndpointB))
         network.hasUnexplainedOpenEnd = true;
       for (const auto& endpoint : {connection.endpointA, connection.endpointB}) {
         if (!endpoint) continue;
         const auto& port = s.ports().at(*endpoint);
         auto& owners = port.direction == PortDirection::Output ? network.producers : network.consumers;
         owners.insert(port.owner);
       }
       for (const auto& endpoint : {connection.blockEndpointA, connection.blockEndpointB}) {
         if (!endpoint) continue;
         const auto [block, port] = blockPortOwner(*endpoint);
         if (!port || port->direction != PortDirection::Input || port->internalRail != member ||
             local.scope != block->id || railForExternalFace(*block, *port))
           continue;
         if (port->externalNc)
           network.hasNoConnectInput = true;
         else
           network.hasUnexplainedOpenEnd = true;
       }
     }
   }
 }

 // Hierarchical ports are transparent inside a network. Across a converter,
 // follow its input only if it is active and unpowered. An independent
 // producer, a loose end or a cycle prevents attribution to NC.
 enum class NcDependency { Unknown, Visiting, Other, NoConnect };
 std::vector<NcDependency> dependencies(networks.size(), NcDependency::Unknown);
 const auto inputNetwork = [&](const Component& component) -> std::optional<std::size_t> {
   if (!component.input) return std::nullopt;
   const auto rail = pn.find(*component.input);
   return rail == pn.end() ? std::nullopt : std::optional{networkByRail.at(rail->second)};
 };
 const auto dependsOnNc = [&](auto&& recurse, std::size_t index) -> bool {
   auto& dependency = dependencies[index];
   if (dependency != NcDependency::Unknown)
     return dependency == NcDependency::NoConnect;
   dependency = NcDependency::Visiting;
   const auto& network = networks[index];
   const bool hasSupplyPath = network.hasNoConnectInput || !network.producers.empty();
   const bool onlyNc = hasSupplyPath && !network.hasUnexplainedOpenEnd &&
       std::ranges::all_of(network.producers, [&](const auto& producer) {
         if (o.components.at(producer).state != EntityState::Unpowered)
           return false;
         const auto upstream = inputNetwork(s.components().at(producer));
         return upstream && recurse(recurse, *upstream);
       });
   dependency = onlyNc ? NcDependency::NoConnect : NcDependency::Other;
   return onlyNc;
 };
 for (const auto& [id, component] : s.components()) {
   auto& result = o.components.at(id);
   if (result.state != EntityState::Unpowered) continue;
   const auto upstream = inputNetwork(component);
   result.unpoweredByNoConnect = upstream && dependsOnNc(dependsOnNc, *upstream);
 }
 const auto boundaryFlows = [&](const std::set<ComponentId>& inside, auto& result) {
   for (const auto& network : networks) {
     const bool producerInside = std::ranges::any_of(network.producers,
         [&](const ComponentId& producer) { return inside.contains(producer); });
     for (const auto& consumer : network.consumers) {
       const bool consumerInside = inside.contains(consumer);
       if (producerInside == consumerInside) continue;
       auto& power = producerInside ? result.output : result.input;
       power.value += o.components.at(consumer).input.value;
     }
   }
 };
 for (const auto& [id, container] : s.containers()) {
   const auto inside = containerResultMembers(p, id);
   auto& result = o.containers[id];
   for (const auto& component : inside) result.loss.value += o.components.at(component).loss.value;
   boundaryFlows(inside, result);
 }
 std::function<std::set<ComponentId>(BlockId)>blockMembers=[&](BlockId id){std::set<ComponentId>all;const auto found=p.blocks.find(id);if(found==p.blocks.end())return all;all.insert(found->second.components.begin(),found->second.components.end());for(const auto container:found->second.containers){auto nested=members(container);all.insert(nested.begin(),nested.end());}for(const auto&[childId,child]:p.blocks)if(child.parent==id){auto nested=blockMembers(childId);all.insert(nested.begin(),nested.end());}return all;};
 for (const auto& [id, block] : p.blocks) {
   const auto inside = blockMembers(id);
   auto& result = o.blocks[id];
   result.totalComponents = inside.size();
   bool hasError = false, hasOff = false;
   for (const auto& componentId : inside) {
     const auto& component = o.components.at(componentId);
     result.loss.value += component.loss.value;
     result.poweredComponents += component.state == EntityState::Powered;
     result.noConnectComponents += component.unpoweredByNoConnect;
     hasError |= component.state == EntityState::Error;
     hasOff |= component.state == EntityState::Off;
   }
   if (hasError) result.state = EntityState::Error;
   else if (result.poweredComponents == 0) result.state = hasOff ? EntityState::Off : EntityState::Unpowered;
   else if (result.poweredComponents == result.totalComponents - result.noConnectComponents) result.state = EntityState::Powered;
   boundaryFlows(inside, result);
   for (const auto& port : block.ports) {
     if (port.externalNc || railForExternalFace(block, port)) continue;
     if (port.direction == PortDirection::Input) {
       result.state = EntityState::Error;
       o.status = AnalysisStatus::Incomplete;
       o.diagnostics.push_back({"block.port.input.unconnected", Severity::Error,
                                "Port d’entrée non connecté", port.id.value()});
     } else {
       o.diagnostics.push_back({"block.port.output.unused", Severity::Warning,
                                "Sortie de bloc non utilisée", port.id.value()});
       if (o.status == AnalysisStatus::Valid) o.status = AnalysisStatus::Warning;
     }
   }
 }
 for(const auto&[railId,rail]:s.nets())if(rail.scope){const auto block=p.blocks.find(*rail.scope);if(block==p.blocks.end())continue;const bool published=std::ranges::any_of(block->second.ports,[&](const auto&port){return port.internalRail==railId;});if(published)continue;const bool reachesBoundary=std::ranges::any_of(rail.connections,[](const auto&connection){return(!connection.endpointA&&!connection.blockEndpointA)||(!connection.endpointB&&!connection.blockEndpointB);});if(reachesBoundary){o.diagnostics.push_back({"block.port.missing",Severity::Warning,"Rail traversant sans port publié",railId.value()});if(o.status==AnalysisStatus::Valid)o.status=AnalysisStatus::Warning;}}
 if(pid){auto pfi=p.profiles.find(*pid);if(pfi==p.profiles.end()){o.status=AnalysisStatus::Incomplete;o.diagnostics.push_back({"profile.missing",Severity::Error,"Profil absent",pid->value()});}else if(!validateProfiles(p).accepted){o.status=AnalysisStatus::Incomplete;o.diagnostics.push_back({"profile.invalid",Severity::Error,"Profil invalide",pid->value()});}else{auto warn=[&](std::string c,LimitEntity entity,std::string id,LimitMetric metric,double actual,double limit){o.diagnostics.push_back({std::move(c),Severity::Warning,"Seuil dépassé",id});o.limitViolations.push_back({entity,metric,std::move(id),actual,limit});if(o.status==AnalysisStatus::Valid)o.status=AnalysisStatus::Warning;};for(auto&[id,m]:pfi->second.sourcePowerMax)if(o.components[id].output.value>m.value)warn("source.power",LimitEntity::Component,id.value(),LimitMetric::SourcePower,o.components[id].output.value,m.value);for(auto&[id,m]:pfi->second.sourceCurrentMax)if(o.components[id].current.value>m.value)warn("source.current",LimitEntity::Component,id.value(),LimitMetric::SourceCurrent,o.components[id].current.value,m.value);for(auto&[id,m]:pfi->second.componentLossMax)if(o.components[id].loss.value>m.value)warn("component.loss",LimitEntity::Component,id.value(),LimitMetric::ComponentLoss,o.components[id].loss.value,m.value);for(auto&[id,m]:pfi->second.containerLossMax)if(o.containers[id].loss.value>m.value)warn("container.loss",LimitEntity::Container,id.value(),LimitMetric::ContainerLoss,o.containers[id].loss.value,m.value);for(auto&[id,m]:pfi->second.blockLossMax)if(o.blocks[id].loss.value>m.value)warn("block.loss",LimitEntity::Block,id.value(),LimitMetric::BlockLoss,o.blocks[id].loss.value,m.value);if(pfi->second.globalLossMax&&o.totalSourcePower.value>pfi->second.globalLossMax->value)warn("global.loss",LimitEntity::System,"",LimitMetric::SystemPower,o.totalSourcePower.value,pfi->second.globalLossMax->value);}}
 return o;}
std::vector<ScenarioResult> Calculator::calculateScenarios(const Project&p,std::optional<ProfileId>pr)const{std::vector<ScenarioResult>v;auto validation=validateScenarios(p);for(auto&[id,s]:p.scenarios){ScenarioResult x{id};bool locallyValid=true;for(const auto& diagnostic:validation.diagnostics)if(diagnostic.entityId==id.value())locallyValid=false;if(!locallyValid){x.status=AnalysisStatus::Incomplete;v.push_back(x);continue;}for(auto q:expandedTimeline(s)){auto r=calculate(p,q.mode,pr);const auto status=r.status;const double energy=r.totalSourcePower.value*q.duration.value;x.segments.push_back({q.mode,q.duration,std::move(r),energy});x.nominalEnergyJ+=energy;if(status==AnalysisStatus::Incomplete)x.status=AnalysisStatus::Incomplete;else if(status==AnalysisStatus::Warning&&x.status==AnalysisStatus::Valid)x.status=AnalysisStatus::Warning;}x.marginEnergyJ=x.nominalEnergyJ*s.marginFactor;v.push_back(std::move(x));}return v;}
}
