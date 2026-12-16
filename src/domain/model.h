// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once
#include <compare>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <variant>
#include <vector>
namespace pbt::domain {
template<class Tag> class Id { std::string value_; public: Id()=default; explicit Id(std::string v):value_(std::move(v)){} const std::string& value()const{return value_;} bool empty()const{return value_.empty();} auto operator<=>(const Id&)const=default; };
struct ComponentTag;struct PortTag;struct NetTag;struct ConnectionTag;struct ContainerTag;struct BlockTag;struct BlockPortTag;struct ModeTag;struct ScenarioTag;struct ProfileTag;struct SnapshotTag;
using ComponentId=Id<ComponentTag>;using PortId=Id<PortTag>;using NetId=Id<NetTag>;using RailId=NetId;using ConnectionId=Id<ConnectionTag>;using ContainerId=Id<ContainerTag>;using BlockId=Id<BlockTag>;using BlockPortId=Id<BlockPortTag>;using ModeId=Id<ModeTag>;using ScenarioId=Id<ScenarioTag>;using ProfileId=Id<ProfileTag>;using SnapshotId=Id<SnapshotTag>;
std::string makeUuid(); template<class T> Id<T> newId(){return Id<T>{makeUuid()};}
struct PowerW{double value{};};struct VoltageV{double value{};};struct CurrentA{double value{};};struct DurationS{double value{};};struct Efficiency{double value{1};};
enum class Severity{Info,Warning,Error};struct Diagnostic{std::string code;Severity severity;std::string message;std::string entityId;};struct OperationResult{bool accepted{true};std::vector<Diagnostic> diagnostics;};
enum class PortDirection{Input,Output};struct Port{PortId id;ComponentId owner;PortDirection direction;std::string name;};
struct SourceSpec{VoltageV outputVoltage;};struct ConstantPowerLoadSpec{PowerW requestedPower;};struct LinearConverterSpec{VoltageV outputVoltage;};struct EfficiencyPoint{PowerW outputPower;Efficiency efficiency;};struct DcDcConverterSpec{VoltageV outputVoltage;std::vector<EfficiencyPoint> curve;};struct CustomLawComponentSpec{VoltageV outputVoltage;std::string expression;};using ComponentSpec=std::variant<SourceSpec,ConstantPowerLoadSpec,LinearConverterSpec,DcDcConverterSpec,CustomLawComponentSpec>;
struct Component{ComponentId id;std::string name;bool enabled{true};ComponentSpec spec;std::optional<PortId> input,output;};
struct Connection{ConnectionId id;std::optional<PortId> endpointA,endpointB;std::optional<BlockPortId> blockEndpointA,blockEndpointB;};struct Net{RailId id;std::string name;std::vector<Connection> connections;bool automaticName{false};std::optional<BlockId> scope;};
struct Container{ContainerId id;std::string name;std::optional<ContainerId> parent;std::vector<ComponentId> components;std::vector<BlockId> blocks;};
struct BlockPort{BlockPortId id;std::string name;PortDirection direction{PortDirection::Input};RailId internalRail;bool internalNc{};bool externalNc{};};
enum class PhysicalComponentCategory{Electrical,Mechanical,Fiducial,Marking,Drawing,Other};
struct BoardPoint{double xMm{},yMm{};};
enum class BoardRenderKind{PackageOutline};
struct BoardRenderFeature{BoardRenderKind kind{BoardRenderKind::PackageOutline};std::string reference,side;std::vector<BoardPoint> points;bool closed{true};};
struct PhysicalComponent{std::string reference,packageName,side;double positionXmm{},positionYmm{},rotationDeg{},widthMm{},heightMm{};PhysicalComponentCategory suggestedCategory{PhysicalComponentCategory::Electrical},category{PhysicalComponentCategory::Electrical};bool included{true};std::vector<std::string> warnings;};
enum class BoardLayerType{Signal,PowerGround,Mixed,Dielectric,Other};
enum class BoardLayerPosition{Top,Internal,Bottom,NotApplicable};
enum class BoardStackupOrigin{Missing,EdaData,SupplierData,Manual};
struct BoardStackupLayerValue{std::string layerName,material,originalUnit;std::optional<double> thicknessMm,copperWeightOzFt2;};
struct BoardStackupVariant{std::string id,name;bool edaData{};std::vector<BoardStackupLayerValue> layers;};
struct BoardLayerOverride{std::optional<std::string> material;std::optional<double> thicknessMm;};
struct BoardLayer {
    std::string name;
    int order{};
    BoardLayerType type{BoardLayerType::Other};
    std::optional<double> thicknessMm;
    std::string material;
    int copperIndex{};
    BoardLayerPosition position{BoardLayerPosition::NotApplicable};
    std::optional<double> copperWeightOzFt2;
    BoardStackupOrigin stackupOrigin{BoardStackupOrigin::Missing};
    BoardLayerOverride manualOverride;
};
using BoardAssociationTarget=std::variant<ComponentId,ContainerId,BlockId>;
struct BoardDissipationAssociation{BoardAssociationTarget target;std::string reference;};
struct BoardAttachment{std::string sourceFileName,sourceSha256,odbVersion,sourceCad,stepName;std::vector<BoardPoint> profile;std::vector<std::vector<BoardPoint>> profileContours;std::vector<PhysicalComponent> components;std::vector<BoardRenderFeature> renderFeatures;std::vector<BoardLayer> layers;std::vector<BoardStackupVariant> stackupVariants;std::string selectedStackupVariant;std::vector<BoardDissipationAssociation> associations;};
struct HierarchicalBlock{BlockId id;std::string name;std::optional<BlockId> parent;std::vector<ComponentId> components;std::vector<ContainerId> containers;std::vector<BlockPort> ports;std::optional<BoardAttachment> board;};
class Schematic{std::map<ComponentId,Component> components_;std::map<PortId,Port> ports_;std::map<NetId,Net> nets_;std::map<ContainerId,Container> containers_;OperationResult refreshAutomaticRailNames();public:const auto& components()const{return components_;}const auto& ports()const{return ports_;}const auto& nets()const{return nets_;}const auto& containers()const{return containers_;}OperationResult addComponent(Component);OperationResult updateComponent(Component);OperationResult removeComponent(const ComponentId&);OperationResult addNet(Net);OperationResult renameNet(const NetId&,std::string);OperationResult setNetScope(const NetId&,std::optional<BlockId>);OperationResult normalizeRailNames();OperationResult removeNet(const NetId&);OperationResult addContainer(Container);OperationResult updateContainer(Container);OperationResult removeContainer(const ContainerId&);OperationResult addConnection(const NetId&,Connection);OperationResult setConnectionEndpoint(const NetId&,const ConnectionId&,int,std::optional<PortId>);OperationResult setConnectionBlockEndpoint(const NetId&,const ConnectionId&,int,std::optional<BlockPortId>);OperationResult removeConnection(const NetId&,const ConnectionId&);};
Component makeSource(std::string,VoltageV);Component makeLoad(std::string,PowerW);Component makeLinearConverter(std::string,VoltageV);Component makeDcDcConverter(std::string,VoltageV,std::vector<EfficiencyPoint>);Component makeCustomLawComponent(std::string,VoltageV,std::string);Net makeNet(std::string);
struct OperatingMode{ModeId id;std::string name;std::map<ComponentId,bool> states;};
struct TimelineSegment{ModeId mode;DurationS duration;};
struct TimelineRepeatBlock{std::vector<TimelineSegment> segments;std::size_t repetitions{1};};
using TimelineItem=std::variant<TimelineSegment,TimelineRepeatBlock>;
inline constexpr std::size_t maxTimelineOccurrences=1000000;
struct OperationalScenario{
  ScenarioId id;std::string name;double marginFactor{1};std::vector<TimelineItem> timeline;
  OperationalScenario()=default;
  OperationalScenario(ScenarioId valueId,std::string valueName,double margin=1):id(std::move(valueId)),name(std::move(valueName)),marginFactor(margin){}
  OperationalScenario(ScenarioId valueId,std::string valueName,double margin,std::initializer_list<TimelineSegment> segments):OperationalScenario(std::move(valueId),std::move(valueName),margin){for(const auto& segment:segments)timeline.emplace_back(segment);}
};
std::vector<TimelineSegment> expandedTimeline(const OperationalScenario&);
struct AnalysisProfile{ProfileId id;std::string name;std::map<ComponentId,CurrentA> sourceCurrentMax;std::map<ComponentId,PowerW> sourcePowerMax;std::map<ComponentId,PowerW> componentLossMax;std::map<ContainerId,PowerW> containerLossMax;std::map<BlockId,PowerW> blockLossMax;std::optional<PowerW> globalLossMax;};
enum class EntityState{Powered,Off,Unpowered,Error};enum class AnalysisStatus{Valid,Warning,Incomplete};enum class LimitMetric{SystemPower,SourcePower,SourceCurrent,ComponentLoss,ContainerLoss,BlockLoss};enum class LimitEntity{System,Component,Container,Block};
struct LimitViolation{LimitEntity entity{LimitEntity::System};LimitMetric metric;std::string entityId;double actual{},limit{};};
struct ComponentResult{EntityState state{EntityState::Unpowered};PowerW input{},output{},loss{};CurrentA current{};std::optional<VoltageV> inputVoltage,outputVoltage;bool unpoweredByNoConnect{};};
struct ContainerResult{PowerW input{},output{},loss{};};
struct BlockResult{PowerW input{},output{},loss{};EntityState state{EntityState::Unpowered};std::size_t poweredComponents{},totalComponents{},noConnectComponents{};};
struct ConnectionResult{EntityState state{EntityState::Unpowered};PowerW power{};CurrentA current{};std::optional<VoltageV> voltage;RailId rail;};
struct RailResult{EntityState state{EntityState::Unpowered};PowerW power{};CurrentA current{};std::optional<VoltageV> voltage;};
struct PortFlow{PowerW power{};CurrentA current{};};
struct AnalysisResult{AnalysisStatus status{AnalysisStatus::Valid};PowerW totalSourcePower{},globalLoss{};std::map<ComponentId,ComponentResult> components;std::map<ContainerId,ContainerResult> containers;std::map<BlockId,BlockResult> blocks;std::map<ConnectionId,ConnectionResult> connections;std::map<RailId,RailResult> rails;std::vector<Diagnostic> diagnostics;std::vector<LimitViolation> limitViolations;std::map<PortId,PortFlow> ports;std::map<BlockPortId,PortFlow> blockPorts;};
struct ScenarioSegmentResult{ModeId mode;DurationS duration;AnalysisResult analysis;double energyJ{};};
struct ScenarioResult{ScenarioId scenario;double nominalEnergyJ{},marginEnergyJ{};AnalysisStatus status{AnalysisStatus::Valid};std::vector<ScenarioSegmentResult> segments;};
struct AnalysisSnapshot{SnapshotId id;std::string name,timestamp,comment;std::optional<ProfileId> profile;AnalysisResult nominal;std::map<ScenarioId,ScenarioResult> scenarios;};
struct Point{double x{},y{};};struct ComponentLayout{Point position;};struct BlockLayout{Point position;};struct BlockPortLayout{Point position;};struct ContainerLayout{Point position;double extraMargin{};};struct ConnectionLayout{std::vector<Point> waypoints;std::optional<Point> danglingA,danglingB,referenceA,referenceB;};struct RailLayout{std::optional<Point> labelPosition; bool labelVisible{true};};
enum class PowerSeriesEntity{System,Source,Component,Container,Block,Rail,Connection,Port,BlockPort};enum class PowerSeriesMetric{Power,Input,Output,Loss,Current};
struct PowerSeriesKey{PowerSeriesEntity entity{PowerSeriesEntity::System};std::string entityId;PowerSeriesMetric metric{PowerSeriesMetric::Power};auto operator<=>(const PowerSeriesKey&)const=default;};
struct PowerEntityKey{PowerSeriesEntity entity{PowerSeriesEntity::System};std::string entityId;auto operator<=>(const PowerEntityKey&)const=default;};
struct RgbColor{int red{},green{},blue{};};struct PowerEntityStyle{bool visible{};RgbColor color;};struct ScenarioChartLayout{std::map<PowerEntityKey,PowerEntityStyle> entities;bool showInput{},showOutput{},showLoss{true},showPortPower{true},showPortCurrent{};};
struct PresentationData{std::map<ComponentId,ComponentLayout> components;std::map<BlockId,BlockLayout> blocks;std::map<BlockPortId,BlockPortLayout> blockPorts;std::map<ContainerId,ContainerLayout> containers;std::map<ConnectionId,ConnectionLayout> connections;std::map<RailId,RailLayout> rails;std::map<ScenarioId,ScenarioChartLayout> scenarioCharts;};
struct Project{std::string name;Schematic schematic;std::map<BlockId,HierarchicalBlock> blocks;std::map<ModeId,OperatingMode> modes;std::map<ScenarioId,OperationalScenario> scenarios;std::map<ProfileId,AnalysisProfile> profiles;std::vector<AnalysisSnapshot> snapshots;PresentationData presentation;};
std::size_t removeOrphanConnections(Project&);
OperationResult validateModes(const Project&);
OperationResult validateScenarios(const Project&);
OperationResult validateProfiles(const Project&);
bool hasBlockPort(const Project&, BlockPortId);
bool blockPortFaceConnected(const Project&, const HierarchicalBlock&, const BlockPort&, bool internal);
OperationResult validateBlockPortNoConnect(const Project&);
std::set<ComponentId> containerResultMembers(const Project&, ContainerId);
OperationResult validateBlocks(const Project&);
}
