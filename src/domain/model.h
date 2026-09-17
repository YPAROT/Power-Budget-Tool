#pragma once
#include <compare>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>
namespace pbt::domain {
template<class Tag> class Id { std::string value_; public: Id()=default; explicit Id(std::string v):value_(std::move(v)){} const std::string& value()const{return value_;} bool empty()const{return value_.empty();} auto operator<=>(const Id&)const=default; };
struct ComponentTag;struct PortTag;struct NetTag;struct BranchTag;struct ContainerTag;struct ModeTag;struct ScenarioTag;struct ProfileTag;struct SnapshotTag;
using ComponentId=Id<ComponentTag>;using PortId=Id<PortTag>;using NetId=Id<NetTag>;using BranchId=Id<BranchTag>;using ContainerId=Id<ContainerTag>;using ModeId=Id<ModeTag>;using ScenarioId=Id<ScenarioTag>;using ProfileId=Id<ProfileTag>;using SnapshotId=Id<SnapshotTag>;
std::string makeUuid(); template<class T> Id<T> newId(){return Id<T>{makeUuid()};}
struct PowerW{double value{};};struct VoltageV{double value{};};struct CurrentA{double value{};};struct DurationS{double value{};};struct Efficiency{double value{1};};
enum class Severity{Info,Warning,Error};struct Diagnostic{std::string code;Severity severity;std::string message;std::string entityId;};struct OperationResult{bool accepted{true};std::vector<Diagnostic> diagnostics;};
enum class PortDirection{Input,Output};struct Port{PortId id;ComponentId owner;PortDirection direction;std::string name;};
struct SourceSpec{VoltageV outputVoltage;};struct ConstantPowerLoadSpec{PowerW requestedPower;};struct LinearConverterSpec{VoltageV outputVoltage;};struct FixedEfficiencyConverterSpec{VoltageV outputVoltage;Efficiency efficiency;};struct EfficiencyPoint{PowerW outputPower;Efficiency efficiency;};struct EfficiencyCurveConverterSpec{VoltageV outputVoltage;std::vector<EfficiencyPoint> curve;};using ComponentSpec=std::variant<SourceSpec,ConstantPowerLoadSpec,LinearConverterSpec,FixedEfficiencyConverterSpec,EfficiencyCurveConverterSpec>;
struct Component{ComponentId id;std::string name;bool enabled{true};ComponentSpec spec;std::optional<PortId> input,output;};
struct NetBranch{BranchId id;std::optional<PortId> consumer;};struct Net{NetId id;std::string name;std::optional<PortId> producer;std::vector<NetBranch> branches;};
struct Container{ContainerId id;std::string name;std::optional<ContainerId> parent;std::vector<ComponentId> components;};
class Schematic{std::map<ComponentId,Component> components_;std::map<PortId,Port> ports_;std::map<NetId,Net> nets_;std::map<ContainerId,Container> containers_;public:const auto& components()const{return components_;}const auto& ports()const{return ports_;}const auto& nets()const{return nets_;}const auto& containers()const{return containers_;}OperationResult addComponent(Component);OperationResult updateComponent(Component);OperationResult addNet(Net);OperationResult removeNet(const NetId&);OperationResult addContainer(Container);OperationResult connectProducer(const NetId&,const PortId&);OperationResult connectConsumer(const NetId&,const PortId&);OperationResult addBranch(const NetId&,BranchId,std::optional<PortId>);OperationResult setProducer(const NetId&,std::optional<PortId>);OperationResult setConsumer(const NetId&,const BranchId&,std::optional<PortId>);};
Component makeSource(std::string,VoltageV);Component makeLoad(std::string,PowerW);Component makeLinearConverter(std::string,VoltageV);Component makeFixedEfficiencyConverter(std::string,VoltageV,Efficiency);Component makeEfficiencyCurveConverter(std::string,VoltageV,std::vector<EfficiencyPoint>);Net makeNet(std::string);
struct OperatingMode{ModeId id;std::string name;std::map<ComponentId,bool> states;};struct TimelineSegment{ModeId mode;DurationS duration;};struct OperationalScenario{ScenarioId id;std::string name;double marginFactor{1};std::vector<TimelineSegment> timeline;};
struct AnalysisProfile{ProfileId id;std::string name;std::map<ComponentId,CurrentA> sourceCurrentMax;std::map<ComponentId,PowerW> sourcePowerMax;std::map<ComponentId,PowerW> componentLossMax;std::map<ContainerId,PowerW> containerLossMax;std::optional<PowerW> globalLossMax;};
struct AnalysisSnapshot{SnapshotId id;std::string name,timestamp,comment;ProfileId profile;};
struct Point{double x{},y{};};struct ComponentLayout{Point position;};struct ContainerLayout{Point position;double extraMargin{};};struct BranchLayout{std::vector<Point> waypoints;std::optional<Point> danglingConsumer;};struct NetLayout{std::optional<Point> danglingProducer;std::map<BranchId,BranchLayout> branches;};struct PresentationData{std::map<ComponentId,ComponentLayout> components;std::map<ContainerId,ContainerLayout> containers;std::map<NetId,NetLayout> nets;};
struct Project{std::string name;Schematic schematic;std::map<ModeId,OperatingMode> modes;std::map<ScenarioId,OperationalScenario> scenarios;std::map<ProfileId,AnalysisProfile> profiles;std::vector<AnalysisSnapshot> snapshots;PresentationData presentation;};
OperationResult validateModes(const Project&);
}
