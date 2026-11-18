// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "persistence/json_project_store.h"
#include "persistence/copper_geometry_codec.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>
#include <functional>
#include <set>
#include <type_traits>

namespace pbt::persistence {
namespace {

using namespace domain;

constexpr int formatMajor = 4;
constexpr int formatMinor = 15;

QString toQString(const std::string& value) { return QString::fromStdString(value); }
std::string toString(const QJsonValue& value) { return value.toString().toStdString(); }

void completeDielectricStackup(BoardAttachment& board) {
    if (board.layers.size() < 2) return;
    const auto selected = std::ranges::find_if(
        board.stackupVariants,
        [&](const auto& variant) { return variant.id == board.selectedStackupVariant; });
    const auto conductive = [](const BoardLayer& layer) {
        return layer.type != BoardLayerType::Dielectric;
    };
    std::vector<BoardLayer> completed;
    completed.reserve(board.layers.size() * 2);
    int generated = 0;
    for (std::size_t index = 0; index < board.layers.size(); ++index) {
        completed.push_back(std::move(board.layers[index]));
        if (index + 1 >= board.layers.size() || !conductive(completed.back()) ||
            !conductive(board.layers[index + 1]))
            continue;
        bool inserted = false;
        if (selected != board.stackupVariants.end()) {
            const auto current = std::ranges::find_if(selected->layers, [&](const auto& value) {
                return QString::fromStdString(value.layerName).compare(
                           QString::fromStdString(completed.back().name), Qt::CaseInsensitive) == 0;
            });
            const auto next = std::ranges::find_if(selected->layers, [&](const auto& value) {
                return QString::fromStdString(value.layerName).compare(
                           QString::fromStdString(board.layers[index + 1].name), Qt::CaseInsensitive) == 0;
            });
            if (current != selected->layers.end() && next != selected->layers.end() && current < next) {
                for (auto value = std::next(current); value < next; ++value) {
                    BoardLayer dielectric;
                    dielectric.name = value->layerName;
                    dielectric.order = completed.back().order;
                    dielectric.type = BoardLayerType::Dielectric;
                    dielectric.material = value->material;
                    dielectric.thicknessMm = value->thicknessMm;
                    dielectric.stackupOrigin = selected->edaData ? BoardStackupOrigin::EdaData
                                                                 : BoardStackupOrigin::SupplierData;
                    completed.push_back(std::move(dielectric));
                    inserted = true;
                }
            }
        }
        if (!inserted) {
            BoardLayer dielectric;
            dielectric.name = QString("DIELECTRIC_%1").arg(++generated).toStdString();
            dielectric.order = completed.back().order;
            dielectric.type = BoardLayerType::Dielectric;
            completed.push_back(std::move(dielectric));
        }
    }
    board.layers = std::move(completed);
}

QJsonObject pointToJson(const Point& point) {
    return {{"x", point.x}, {"y", point.y}};
}

Point pointFromJson(const QJsonValue& value) {
    const auto object = value.toObject();
    return {object["x"].toDouble(), object["y"].toDouble()};
}

QString seriesEntityToJson(PowerSeriesEntity value){switch(value){case PowerSeriesEntity::System:return"system";case PowerSeriesEntity::Source:return"source";case PowerSeriesEntity::Component:return"component";case PowerSeriesEntity::Container:return"container";case PowerSeriesEntity::Block:return"block";case PowerSeriesEntity::Rail:return"rail";case PowerSeriesEntity::Connection:return"connection";}return"system";}
QString seriesMetricToJson(PowerSeriesMetric value){switch(value){case PowerSeriesMetric::Power:return"power";case PowerSeriesMetric::Input:return"input";case PowerSeriesMetric::Output:return"output";case PowerSeriesMetric::Loss:return"loss";}return"power";}
std::optional<PowerSeriesEntity> seriesEntityFromJson(const QString& value){if(value=="system")return PowerSeriesEntity::System;if(value=="source")return PowerSeriesEntity::Source;if(value=="component")return PowerSeriesEntity::Component;if(value=="container")return PowerSeriesEntity::Container;if(value=="block")return PowerSeriesEntity::Block;if(value=="rail")return PowerSeriesEntity::Rail;if(value=="connection")return PowerSeriesEntity::Connection;return{};}
std::optional<PowerSeriesMetric> seriesMetricFromJson(const QString& value){if(value=="power")return PowerSeriesMetric::Power;if(value=="input")return PowerSeriesMetric::Input;if(value=="output")return PowerSeriesMetric::Output;if(value=="loss")return PowerSeriesMetric::Loss;return{};}

QJsonObject componentSpecToJson(const ComponentSpec& spec) {
    QJsonObject object;
    std::visit(
        [&](const auto& value) {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, SourceSpec>) {
                object = {{"type", "source"}, {"vout", value.outputVoltage.value}};
            } else if constexpr (std::is_same_v<T, ConstantPowerLoadSpec>) {
                object = {{"type", "load"}, {"power", value.requestedPower.value}};
            } else if constexpr (std::is_same_v<T, LinearConverterSpec>) {
                object = {{"type", "linear"}, {"vout", value.outputVoltage.value}};
            } else if constexpr (std::is_same_v<T, DcDcConverterSpec>) {
                object = {{"type", "dcdc"}, {"vout", value.outputVoltage.value}};
                QJsonArray curve;
                for (const auto& point : value.curve) {
                    curve.append(QJsonObject{{"power", point.outputPower.value},
                                             {"efficiency", point.efficiency.value}});
                }
                object["curve"] = curve;
            } else {
                object = {{"type", "customLaw"},
                          {"vout", value.outputVoltage.value},
                          {"expression", toQString(value.expression)}};
            }
        },
        spec);
    return object;
}

std::optional<ComponentSpec> componentSpecFromJson(const QJsonObject& object) {
    const auto type = object["type"].toString();
    if (type == "source") {
        return SourceSpec{{object["vout"].toDouble()}};
    }
    if (type == "load") {
        return ConstantPowerLoadSpec{{object["power"].toDouble()}};
    }
    if (type == "linear") {
        return LinearConverterSpec{{object["vout"].toDouble()}};
    }
    if (type == "dcdc") {
        std::vector<EfficiencyPoint> curve;
        for (const auto& value : object["curve"].toArray()) {
            const auto point = value.toObject();
            curve.push_back({{point["power"].toDouble()}, {point["efficiency"].toDouble()}});
        }
        return DcDcConverterSpec{{object["vout"].toDouble()}, std::move(curve)};
    }
    if (type == "customLaw") {
        return CustomLawComponentSpec{{object["vout"].toDouble()},
                                      toString(object["expression"])};
    }
    return std::nullopt;
}

template<class Values>
QJsonArray idsToJson(const Values& values) {
    QJsonArray result;
    for (const auto& value : values) {
        result.append(toQString(value.value()));
    }
    return result;
}

template<class Id, class Value>
QJsonObject valueMapToJson(const std::map<Id, Value>& values) {
    QJsonObject result;
    for (const auto& [id, value] : values) {
        result[toQString(id.value())] = value.value;
    }
    return result;
}

QJsonObject boardToJson(const BoardAttachment&board){
  QJsonArray profile;for(const auto&p:board.profile)profile.append(QJsonObject{{"x",p.xMm},{"y",p.yMm}});
  QJsonArray profileContours;for(const auto&contour:board.profileContours){QJsonArray points;for(const auto&p:contour)points.append(QJsonObject{{"x",p.xMm},{"y",p.yMm}});profileContours.append(points);}
  QJsonArray components;for(const auto&c:board.components){QJsonArray warnings;for(const auto&w:c.warnings)warnings.append(toQString(w));components.append(QJsonObject{{"reference",toQString(c.reference)},{"package",toQString(c.packageName)},{"side",toQString(c.side)},{"x",c.positionXmm},{"y",c.positionYmm},{"rotation",c.rotationDeg},{"width",c.widthMm},{"height",c.heightMm},{"componentHeight",c.componentHeightMm},{"suggestedCategory",int(c.suggestedCategory)},{"category",int(c.category)},{"included",c.included},{"warnings",warnings}});}
  QJsonArray features;for(const auto&f:board.renderFeatures){if(f.kind==BoardRenderKind::Pad)continue;QJsonArray points;for(const auto&p:f.points)points.append(QJsonObject{{"x",p.xMm},{"y",p.yMm}});features.append(QJsonObject{{"kind",int(f.kind)},{"reference",toQString(f.reference)},{"side",toQString(f.side)},{"layer",toQString(f.layer)},{"closed",f.closed},{"points",points}});}
  QJsonArray layers;for(const auto&l:board.layers){auto blob=l.copperGeometryBlob;auto pointCount=l.copperPointCount;auto contourCount=l.copperContourCount;if(blob.empty()&&!l.copperContours.empty()){auto encoded=encodeCopperGeometry(l.copperContours);blob=std::move(encoded.blob);pointCount=encoded.pointCount;contourCount=encoded.contourCount;}const QByteArray bytes(reinterpret_cast<const char*>(blob.data()),qsizetype(blob.size()));QJsonObject layer{{"name",toQString(l.name)},{"order",l.order},{"type",int(l.type)},{"material",toQString(l.material)},{"copperIndex",l.copperIndex},{"position",int(l.position)},{"boardArea",l.boardAreaMm2},{"copperArea",l.copperAreaMm2},{"globalCopperFill",l.globalCopperFill},{"copperGeometry",QString::fromLatin1(bytes.toBase64())},{"copperPointCount",qint64(pointCount)},{"copperContourCount",int(contourCount)},{"copperAreaComplete",l.copperAreaComplete},{"legacyCopperEstimate",l.legacyCopperEstimate},{"stackupOrigin",int(l.stackupOrigin)},{"negativePolarity",l.negativePolarity}};if(l.thicknessMm)layer["thickness"]=*l.thicknessMm;if(l.copperWeightOzFt2)layer["copperWeightOzFt2"]=*l.copperWeightOzFt2;if(l.manualOverride.material)layer["manualMaterial"]=toQString(*l.manualOverride.material);if(l.manualOverride.thicknessMm)layer["manualThickness"]=*l.manualOverride.thicknessMm;layers.append(layer);}
  QJsonArray variants;for(const auto&variant:board.stackupVariants){QJsonArray values;for(const auto&value:variant.layers){QJsonObject entry{{"layerName",toQString(value.layerName)},{"material",toQString(value.material)},{"originalUnit",toQString(value.originalUnit)}};if(value.thicknessMm)entry["thickness"]=*value.thicknessMm;if(value.copperWeightOzFt2)entry["copperWeightOzFt2"]=*value.copperWeightOzFt2;values.append(entry);}variants.append(QJsonObject{{"id",toQString(variant.id)},{"name",toQString(variant.name)},{"edaData",variant.edaData},{"layers",values}});}
  QJsonArray associations;for(const auto&association:board.associations){QString type,id;std::visit([&](const auto&target){using T=std::decay_t<decltype(target)>;if constexpr(std::is_same_v<T,ComponentId>)type="component";else if constexpr(std::is_same_v<T,ContainerId>)type="container";else type="block";id=toQString(target.value());},association.target);associations.append(QJsonObject{{"targetType",type},{"targetId",id},{"reference",toQString(association.reference)}});}
  return{{"sourceFileName",toQString(board.sourceFileName)},{"sourceSha256",toQString(board.sourceSha256)},{"odbVersion",toQString(board.odbVersion)},{"sourceCad",toQString(board.sourceCad)},{"stepName",toQString(board.stepName)},{"profile",profile},{"profileContours",profileContours},{"components",components},{"renderFeatures",features},{"layers",layers},{"stackupVariants",variants},{"selectedStackupVariant",toQString(board.selectedStackupVariant)},{"associations",associations}};
}
BoardAttachment boardFromJson(const QJsonObject&o){
  BoardAttachment board;board.sourceFileName=toString(o["sourceFileName"]);board.sourceSha256=toString(o["sourceSha256"]);board.odbVersion=toString(o["odbVersion"]);board.sourceCad=toString(o["sourceCad"]);board.stepName=toString(o["stepName"]);
  for(const auto&v:o["profile"].toArray()){const auto p=v.toObject();board.profile.push_back({p["x"].toDouble(),p["y"].toDouble()});}
  for(const auto&contourValue:o["profileContours"].toArray()){std::vector<BoardPoint> contour;for(const auto&pointValue:contourValue.toArray()){const auto p=pointValue.toObject();contour.push_back({p["x"].toDouble(),p["y"].toDouble()});}if(!contour.empty())board.profileContours.push_back(std::move(contour));}if(board.profileContours.empty()&&!board.profile.empty())board.profileContours.push_back(board.profile);
  for(const auto&v:o["components"].toArray()){const auto c=v.toObject();PhysicalComponent component;component.reference=toString(c["reference"]);component.packageName=toString(c["package"]);component.side=toString(c["side"]);component.positionXmm=c["x"].toDouble();component.positionYmm=c["y"].toDouble();component.rotationDeg=c["rotation"].toDouble();component.widthMm=c["width"].toDouble();component.heightMm=c["height"].toDouble();component.componentHeightMm=c["componentHeight"].toDouble();component.suggestedCategory=PhysicalComponentCategory(c["suggestedCategory"].toInt());component.category=PhysicalComponentCategory(c["category"].toInt());component.included=c["included"].toBool(true);for(const auto&w:c["warnings"].toArray())component.warnings.push_back(toString(w));board.components.push_back(std::move(component));}
  for(const auto&v:o["renderFeatures"].toArray()){const auto f=v.toObject();BoardRenderFeature feature;feature.kind=BoardRenderKind(f["kind"].toInt());if(feature.kind==BoardRenderKind::Pad)continue;feature.reference=toString(f["reference"]);feature.side=toString(f["side"]);feature.layer=toString(f["layer"]);feature.closed=f["closed"].toBool(true);for(const auto&pv:f["points"].toArray()){const auto p=pv.toObject();feature.points.push_back({p["x"].toDouble(),p["y"].toDouble()});}board.renderFeatures.push_back(std::move(feature));}
  for(const auto&v:o["layers"].toArray()){const auto l=v.toObject();BoardLayer layer;layer.name=toString(l["name"]);layer.order=l["order"].toInt();layer.type=BoardLayerType(l["type"].toInt());if(l.contains("thickness"))layer.thicknessMm=l["thickness"].toDouble();layer.material=toString(l["material"]);layer.copperIndex=l["copperIndex"].toInt();layer.position=BoardLayerPosition(l["position"].toInt(int(BoardLayerPosition::NotApplicable)));layer.boardAreaMm2=l["boardArea"].toDouble();layer.copperAreaMm2=l["copperArea"].toDouble();layer.globalCopperFill=l["globalCopperFill"].toDouble();layer.copperAreaComplete=l["copperAreaComplete"].toBool(true);layer.legacyCopperEstimate=l.contains("cells")||l["legacyCopperEstimate"].toBool();layer.stackupOrigin=BoardStackupOrigin(l["stackupOrigin"].toInt(int(layer.legacyCopperEstimate?BoardStackupOrigin::LegacyEstimate:BoardStackupOrigin::Missing)));layer.negativePolarity=l["negativePolarity"].toBool();if(l.contains("copperWeightOzFt2"))layer.copperWeightOzFt2=l["copperWeightOzFt2"].toDouble();if(l.contains("manualMaterial")&&!l["manualMaterial"].toString().trimmed().isEmpty())layer.manualOverride.material=toString(l["manualMaterial"]);if(l.contains("manualThickness"))layer.manualOverride.thicknessMm=l["manualThickness"].toDouble();if(l.contains("copperGeometry")){const auto bytes=QByteArray::fromBase64(l["copperGeometry"].toString().toLatin1());layer.copperGeometryBlob.assign(reinterpret_cast<const std::uint8_t*>(bytes.constData()),reinterpret_cast<const std::uint8_t*>(bytes.constData()+bytes.size()));layer.copperPointCount=std::uint64_t(l["copperPointCount"].toInteger());layer.copperContourCount=std::uint32_t(l["copperContourCount"].toInt());}else{for(const auto&cv:l["copperContours"].toArray()){std::vector<BoardPoint> contour;for(const auto&pv:cv.toArray()){const auto p=pv.toObject();contour.push_back({p["x"].toDouble(),p["y"].toDouble()});}if(!contour.empty())layer.copperContours.push_back(std::move(contour));}const auto encoded=encodeCopperGeometry(layer.copperContours);layer.copperGeometryBlob=encoded.blob;layer.copperPointCount=encoded.pointCount;layer.copperContourCount=encoded.contourCount;layer.copperContours.clear();}board.layers.push_back(std::move(layer));}
  for(const auto&vv:o["stackupVariants"].toArray()){const auto value=vv.toObject();BoardStackupVariant variant;variant.id=toString(value["id"]);variant.name=toString(value["name"]);variant.edaData=value["edaData"].toBool();for(const auto&lv:value["layers"].toArray()){const auto entry=lv.toObject();BoardStackupLayerValue layer;layer.layerName=toString(entry["layerName"]);layer.material=toString(entry["material"]);layer.originalUnit=toString(entry["originalUnit"]);if(entry.contains("thickness"))layer.thicknessMm=entry["thickness"].toDouble();if(entry.contains("copperWeightOzFt2"))layer.copperWeightOzFt2=entry["copperWeightOzFt2"].toDouble();variant.layers.push_back(std::move(layer));}board.stackupVariants.push_back(std::move(variant));}board.selectedStackupVariant=toString(o["selectedStackupVariant"]);completeDielectricStackup(board);
  for(const auto&v:o["associations"].toArray()){const auto a=v.toObject();const auto type=a["targetType"].toString();const auto id=toString(a["targetId"]);BoardAssociationTarget target;if(type=="container")target=ContainerId{id};else if(type=="block")target=BlockId{id};else target=ComponentId{id};board.associations.push_back({std::move(target),toString(a["reference"])});}
  const auto mappings=o["mappings"].toObject();for(auto it=mappings.begin();it!=mappings.end();++it)board.associations.push_back({ComponentId{it.key().toStdString()},toString(it.value())});
  return board;
}

QJsonObject analysisToJson(const AnalysisResult& result){
    QJsonObject components;for(const auto&[id,value]:result.components){QJsonObject o{{"state",int(value.state)},{"input",value.input.value},{"output",value.output.value},{"loss",value.loss.value},{"current",value.current.value}};if(value.inputVoltage)o["inputVoltage"]=value.inputVoltage->value;if(value.outputVoltage)o["outputVoltage"]=value.outputVoltage->value;components[toQString(id.value())]=o;}
    QJsonObject containers;for(const auto&[id,value]:result.containers)containers[toQString(id.value())]=QJsonObject{{"input",value.input.value},{"output",value.output.value},{"loss",value.loss.value}};
    QJsonObject blocks;for(const auto&[id,value]:result.blocks)blocks[toQString(id.value())]=QJsonObject{{"input",value.input.value},{"output",value.output.value},{"loss",value.loss.value},{"state",int(value.state)},{"poweredComponents",qint64(value.poweredComponents)},{"totalComponents",qint64(value.totalComponents)}};
    QJsonObject connections;for(const auto&[id,value]:result.connections){QJsonObject o{{"state",int(value.state)},{"power",value.power.value},{"current",value.current.value},{"rail",toQString(value.rail.value())}};if(value.voltage)o["voltage"]=value.voltage->value;connections[toQString(id.value())]=o;}
    QJsonObject rails;for(const auto&[id,value]:result.rails){QJsonObject o{{"state",int(value.state)},{"power",value.power.value},{"current",value.current.value}};if(value.voltage)o["voltage"]=value.voltage->value;rails[toQString(id.value())]=o;}
    QJsonArray diagnostics;for(const auto& value:result.diagnostics)diagnostics.append(QJsonObject{{"code",toQString(value.code)},{"severity",int(value.severity)},{"message",toQString(value.message)},{"entityId",toQString(value.entityId)}});
    QJsonArray violations;for(const auto& value:result.limitViolations)violations.append(QJsonObject{{"entity",int(value.entity)},{"metric",int(value.metric)},{"entityId",toQString(value.entityId)},{"actual",value.actual},{"limit",value.limit}});
    return{{"status",int(result.status)},{"totalSourcePower",result.totalSourcePower.value},{"globalLoss",result.globalLoss.value},{"components",components},{"containers",containers},{"blocks",blocks},{"connections",connections},{"rails",rails},{"diagnostics",diagnostics},{"violations",violations}};
}

AnalysisResult analysisFromJson(const QJsonObject& object){
    AnalysisResult result;result.status=AnalysisStatus(object["status"].toInt());result.totalSourcePower={object["totalSourcePower"].toDouble()};result.globalLoss={object["globalLoss"].toDouble()};
    const auto components=object["components"].toObject();for(auto it=components.begin();it!=components.end();++it){const auto o=it.value().toObject();ComponentResult value;value.state=EntityState(o["state"].toInt());value.input={o["input"].toDouble()};value.output={o["output"].toDouble()};value.loss={o["loss"].toDouble()};value.current={o["current"].toDouble()};if(o.contains("inputVoltage"))value.inputVoltage=VoltageV{o["inputVoltage"].toDouble()};if(o.contains("outputVoltage"))value.outputVoltage=VoltageV{o["outputVoltage"].toDouble()};result.components[ComponentId{it.key().toStdString()}]=value;}
    const auto containers=object["containers"].toObject();for(auto it=containers.begin();it!=containers.end();++it){const auto o=it.value().toObject();result.containers[ContainerId{it.key().toStdString()}]={{o["input"].toDouble()},{o["output"].toDouble()},{o["loss"].toDouble()}};}
    const auto blocks=object["blocks"].toObject();for(auto it=blocks.begin();it!=blocks.end();++it){const auto o=it.value().toObject();BlockResult value;value.input={o["input"].toDouble()};value.output={o["output"].toDouble()};value.loss={o["loss"].toDouble()};value.state=EntityState(o["state"].toInt(int(EntityState::Unpowered)));value.poweredComponents=std::size_t(o["poweredComponents"].toInteger());value.totalComponents=std::size_t(o["totalComponents"].toInteger());result.blocks[BlockId{it.key().toStdString()}]=value;}
    const auto connections=object["connections"].toObject();for(auto it=connections.begin();it!=connections.end();++it){const auto o=it.value().toObject();ConnectionResult value;value.state=EntityState(o["state"].toInt());value.power={o["power"].toDouble()};value.current={o["current"].toDouble()};value.rail=RailId{toString(o["rail"])};if(o.contains("voltage"))value.voltage=VoltageV{o["voltage"].toDouble()};result.connections[ConnectionId{it.key().toStdString()}]=value;}
    const auto rails=object["rails"].toObject();for(auto it=rails.begin();it!=rails.end();++it){const auto o=it.value().toObject();RailResult value;value.state=EntityState(o["state"].toInt());value.power={o["power"].toDouble()};value.current={o["current"].toDouble()};if(o.contains("voltage"))value.voltage=VoltageV{o["voltage"].toDouble()};result.rails[RailId{it.key().toStdString()}]=value;}
    for(const auto& item:object["diagnostics"].toArray()){const auto o=item.toObject();result.diagnostics.push_back({toString(o["code"]),Severity(o["severity"].toInt()),toString(o["message"]),toString(o["entityId"])});}
    for(const auto& item:object["violations"].toArray()){const auto o=item.toObject();result.limitViolations.push_back({LimitEntity(o["entity"].toInt()),LimitMetric(o["metric"].toInt()),toString(o["entityId"]),o["actual"].toDouble(),o["limit"].toDouble()});}
    return result;
}

QJsonObject scenarioResultToJson(const ScenarioResult& result){QJsonArray segments;for(const auto& segment:result.segments)segments.append(QJsonObject{{"mode",toQString(segment.mode.value())},{"duration",segment.duration.value},{"energy",segment.energyJ},{"analysis",analysisToJson(segment.analysis)}});return{{"scenario",toQString(result.scenario.value())},{"nominalEnergy",result.nominalEnergyJ},{"marginEnergy",result.marginEnergyJ},{"status",int(result.status)},{"segments",segments}};}
ScenarioResult scenarioResultFromJson(const QJsonObject& object){ScenarioResult result;result.scenario=ScenarioId{toString(object["scenario"])};result.nominalEnergyJ=object["nominalEnergy"].toDouble();result.marginEnergyJ=object["marginEnergy"].toDouble();result.status=AnalysisStatus(object["status"].toInt());for(const auto& item:object["segments"].toArray()){const auto o=item.toObject();result.segments.push_back({ModeId{toString(o["mode"])},{o["duration"].toDouble()},analysisFromJson(o["analysis"].toObject()),o["energy"].toDouble()});}return result;}

QJsonObject timelineSegmentToJson(const TimelineSegment& segment){return{{"mode",toQString(segment.mode.value())},{"duration",segment.duration.value}};}
TimelineSegment timelineSegmentFromJson(const QJsonObject& object){return{ModeId{toString(object["mode"])},{object["duration"].toDouble()}};}
QJsonObject timelineItemToJson(const TimelineItem& item){return std::visit([](const auto& value){using T=std::decay_t<decltype(value)>;if constexpr(std::is_same_v<T,TimelineSegment>){auto object=timelineSegmentToJson(value);object["type"]="segment";return object;}else{QJsonArray segments;for(const auto& segment:value.segments)segments.append(timelineSegmentToJson(segment));return QJsonObject{{"type","repeat"},{"repetitions",qint64(value.repetitions)},{"segments",segments}};}},item);}

QJsonObject projectToJson(const Project& project) {
    QJsonObject root{{"formatVersion", QJsonObject{{"major", formatMajor}, {"minor", formatMinor}}},
                     {"name", toQString(project.name)}};

    QJsonArray components;
    for (const auto& [id, component] : project.schematic.components()) {
        QJsonObject object{{"id", toQString(id.value())},
                           {"name", toQString(component.name)},
                           {"enabled", component.enabled},
                           {"spec", componentSpecToJson(component.spec)}};
        if (component.input) {
            object["input"] = toQString(component.input->value());
        }
        if (component.output) {
            object["output"] = toQString(component.output->value());
        }
        components.append(object);
    }

    QJsonArray nets;
    QJsonArray connections;
    for (const auto& [id, net] : project.schematic.nets()) {
        QJsonObject netObject{{"id", toQString(id.value())},{"name", toQString(net.name)},{"automaticName",net.automaticName}};if(net.scope)netObject["scope"]=toQString(net.scope->value());nets.append(netObject);
        for(const auto& connection:net.connections){QJsonObject object{{"id",toQString(connection.id.value())},{"rail",toQString(id.value())}};if(connection.endpointA)object["endpointA"]=toQString(connection.endpointA->value());if(connection.endpointB)object["endpointB"]=toQString(connection.endpointB->value());if(connection.blockEndpointA)object["blockEndpointA"]=toQString(connection.blockEndpointA->value());if(connection.blockEndpointB)object["blockEndpointB"]=toQString(connection.blockEndpointB->value());connections.append(object);}
    }

    QJsonArray containers;
    for (const auto& [id, container] : project.schematic.containers()) {
        QJsonObject object{{"id", toQString(id.value())},
                           {"name", toQString(container.name)},
                           {"components", idsToJson(container.components)}};
        if (container.parent) {
            object["parent"] = toQString(container.parent->value());
        }
        containers.append(object);
    }
    root["schematic"] = QJsonObject{{"components", components},
                                     {"rails", nets},
                                     {"connections", connections},
                                     {"containers", containers}};

    QJsonArray blocks;
    for (const auto &[id, block] : project.blocks) {
        QJsonObject object{{"id",toQString(id.value())},{"name",toQString(block.name)},
                           {"components",idsToJson(block.components)},{"containers",idsToJson(block.containers)}};
        if(block.parent)object["parent"]=toQString(block.parent->value());
        QJsonArray ports;for(const auto&port:block.ports)ports.append(QJsonObject{{"id",toQString(port.id.value())},{"name",toQString(port.name)},{"direction",int(port.direction)},{"internalRail",toQString(port.internalRail.value())}});object["ports"]=ports;
        if(block.board)object["board"]=boardToJson(*block.board);
        blocks.append(object);
    }
    root["blocks"] = blocks;

    QJsonArray modes;
    for (const auto& [id, mode] : project.modes) {
        QJsonObject states;
        for (const auto& [componentId, enabled] : mode.states) {
            states[toQString(componentId.value())] = enabled;
        }
        modes.append(QJsonObject{{"id", toQString(id.value())},
                                 {"name", toQString(mode.name)},
                                 {"states", states}});
    }
    root["modes"] = modes;

    QJsonArray scenarios;
    for (const auto& [id, scenario] : project.scenarios) {
        QJsonArray timeline;
        for (const auto& item : scenario.timeline) timeline.append(timelineItemToJson(item));
        scenarios.append(QJsonObject{{"id", toQString(id.value())},
                                     {"name", toQString(scenario.name)},
                                     {"margin", scenario.marginFactor},
                                     {"timeline", timeline}});
    }
    root["scenarios"] = scenarios;

    QJsonArray profiles;
    for (const auto& [id, profile] : project.profiles) {
        QJsonObject object{{"id", toQString(id.value())},
                           {"name", toQString(profile.name)},
                           {"sourceCurrentMax", valueMapToJson(profile.sourceCurrentMax)},
                           {"sourcePowerMax", valueMapToJson(profile.sourcePowerMax)},
                           {"componentLossMax", valueMapToJson(profile.componentLossMax)},
                           {"containerLossMax", valueMapToJson(profile.containerLossMax)},
                           {"blockLossMax", valueMapToJson(profile.blockLossMax)}};
        if (profile.globalLossMax) {
            object["globalLossMax"] = profile.globalLossMax->value;
        }
        profiles.append(object);
    }
    root["profiles"] = profiles;

    QJsonArray snapshots;
    for (const auto& snapshot : project.snapshots) {
        QJsonArray scenarioResults;for(const auto&[scenarioId,result]:snapshot.scenarios){(void)scenarioId;scenarioResults.append(scenarioResultToJson(result));}
        QJsonObject object{{"id", toQString(snapshot.id.value())},{"name", toQString(snapshot.name)},{"timestamp", toQString(snapshot.timestamp)},{"comment", toQString(snapshot.comment)},{"nominal",analysisToJson(snapshot.nominal)},{"scenarios",scenarioResults}};if(snapshot.profile)object["profile"]=toQString(snapshot.profile->value());snapshots.append(object);
    }
    root["snapshots"] = snapshots;

    QJsonObject componentLayouts;
    for (const auto& [id, layout] : project.presentation.components) {
        componentLayouts[toQString(id.value())] = QJsonObject{{"position", pointToJson(layout.position)}};
    }
    QJsonObject blockLayouts;
    for (const auto& [id, layout] : project.presentation.blocks) {
        blockLayouts[toQString(id.value())] = QJsonObject{{"position", pointToJson(layout.position)}};
    }
    QJsonObject blockPortLayouts;
    for (const auto& [id, layout] : project.presentation.blockPorts)
        blockPortLayouts[toQString(id.value())] = QJsonObject{{"position", pointToJson(layout.position)}};
    QJsonObject containerLayouts;
    for (const auto& [id, layout] : project.presentation.containers) {
        containerLayouts[toQString(id.value())] = QJsonObject{{"position", pointToJson(layout.position)},
                                                               {"extraMargin", layout.extraMargin}};
    }
    QJsonObject connectionLayouts;
    for (const auto& [id, layout] : project.presentation.connections) {
        QJsonArray waypoints;for(const auto& waypoint:layout.waypoints)waypoints.append(pointToJson(waypoint));QJsonObject object{{"waypoints",waypoints}};if(layout.danglingA)object["danglingA"]=pointToJson(*layout.danglingA);if(layout.danglingB)object["danglingB"]=pointToJson(*layout.danglingB);connectionLayouts[toQString(id.value())]=object;
    }
    QJsonObject railLayouts;
    for(const auto&[id,layout]:project.presentation.rails){QJsonObject object;if(layout.labelPosition)object["labelPosition"]=pointToJson(*layout.labelPosition);railLayouts[toQString(id.value())]=object;}
    QJsonObject scenarioCharts;for(const auto&[scenarioId,layout]:project.presentation.scenarioCharts){QJsonArray entities;for(const auto&[key,style]:layout.entities)entities.append(QJsonObject{{"entity",seriesEntityToJson(key.entity)},{"entityId",toQString(key.entityId)},{"visible",style.visible},{"color",QJsonObject{{"r",style.color.red},{"g",style.color.green},{"b",style.color.blue}}}});scenarioCharts[toQString(scenarioId.value())]=QJsonObject{{"entities",entities},{"measures",QJsonObject{{"input",layout.showInput},{"output",layout.showOutput},{"loss",layout.showLoss}}}};}
    root["presentation"] = QJsonObject{{"components", componentLayouts},
                                        {"blocks", blockLayouts},
                                        {"blockPorts", blockPortLayouts},
                                        {"containers", containerLayouts},
                                        {"connections", connectionLayouts},
                                        {"rails", railLayouts},
                                        {"scenarioCharts",scenarioCharts}};
    return root;
}

template<class Id, class Value>
void readValueMap(const QJsonValue& value, std::map<Id, Value>& destination) {
    const auto object = value.toObject();
    for (auto it = object.begin(); it != object.end(); ++it) {
        destination[Id{it.key().toStdString()}] = Value{it.value().toDouble()};
    }
}

LoadResult loadProject(const QJsonObject& root) {
    const auto version = root["formatVersion"].toObject();
    const int loadedMinor=version["minor"].toInt(0);
    if (version["major"].toInt(-1) != formatMajor) {
        return {{}, "Version majeure non prise en charge"};
    }

    Project project;
    project.name = toString(root["name"]);
    const auto schematic = root["schematic"].toObject();

    for (const auto& value : schematic["components"].toArray()) {
        const auto object = value.toObject();
        const auto spec = componentSpecFromJson(object["spec"].toObject());
        if (!spec) {
            return {{}, "Type de composant inconnu"};
        }
        Component component{ComponentId{toString(object["id"])},
                            toString(object["name"]),
                            object["enabled"].toBool(true),
                            *spec};
        if (object.contains("input")) {
            component.input = PortId{toString(object["input"])};
        }
        if (object.contains("output")) {
            component.output = PortId{toString(object["output"])};
        }
        if (!project.schematic.addComponent(component).accepted) {
            return {{}, "Composant invalide"};
        }
    }

    for (const auto& value : schematic["rails"].toArray()) {
        const auto object = value.toObject();
        Net net{NetId{toString(object["id"])}, toString(object["name"])};net.automaticName=object.contains("automaticName")?object["automaticName"].toBool():net.name.empty();if(object.contains("scope"))net.scope=BlockId{toString(object["scope"])};
        const auto netId = net.id;
        if (!project.schematic.addNet(net).accepted) {
            return {{}, "Rail invalide"};
        }
    }
    for(const auto& value:schematic["connections"].toArray()){auto object=value.toObject();Connection connection{ConnectionId{toString(object["id"])}};if(object.contains("endpointA"))connection.endpointA=PortId{toString(object["endpointA"])};if(object.contains("endpointB"))connection.endpointB=PortId{toString(object["endpointB"])};if(object.contains("blockEndpointA"))connection.blockEndpointA=BlockPortId{toString(object["blockEndpointA"])};if(object.contains("blockEndpointB"))connection.blockEndpointB=BlockPortId{toString(object["blockEndpointB"])};if(!project.schematic.addConnection(RailId{toString(object["rail"])},connection).accepted)return{{},"Connexion invalide"};}project.schematic.normalizeRailNames();

    std::vector<Container> pendingContainers;
    for (const auto& value : schematic["containers"].toArray()) {
        const auto object = value.toObject();
        Container container{ContainerId{toString(object["id"])}, toString(object["name"])};
        if (object.contains("parent")) {
            container.parent = ContainerId{toString(object["parent"])};
        }
        for (const auto& component : object["components"].toArray()) {
            container.components.emplace_back(toString(component));
        }
        pendingContainers.push_back(std::move(container));
    }
    while (!pendingContainers.empty()) {
        const auto previousSize = pendingContainers.size();
        std::erase_if(pendingContainers, [&](const auto& container) {
            return project.schematic.addContainer(container).accepted;
        });
        if (previousSize == pendingContainers.size()) {
            return {{}, "Hiérarchie de conteneurs invalide"};
        }
    }

    for(const auto& value:root["blocks"].toArray()){
        const auto object=value.toObject();HierarchicalBlock block{BlockId{toString(object["id"])},toString(object["name"])};
        if(object.contains("parent"))block.parent=BlockId{toString(object["parent"])};
        for(const auto&component:object["components"].toArray())block.components.emplace_back(toString(component));
        for(const auto&container:object["containers"].toArray())block.containers.emplace_back(toString(container));
        for(const auto&entry:object["ports"].toArray()){const auto port=entry.toObject();block.ports.push_back({BlockPortId{toString(port["id"])},toString(port["name"]),PortDirection(port["direction"].toInt()),RailId{toString(port["internalRail"])}});}
        if(object.contains("board"))block.board=boardFromJson(object["board"].toObject());project.blocks[block.id]=std::move(block);
    }
    if(loadedMinor<10){
        std::function<void(ContainerId,std::set<ComponentId>&)>collectContainer=[&](ContainerId id,std::set<ComponentId>&out){const auto&c=project.schematic.containers().at(id);out.insert(c.components.begin(),c.components.end());for(const auto&[childId,child]:project.schematic.containers())if(child.parent==id)collectContainer(childId,out);};
        std::function<void(BlockId,std::set<ComponentId>&)>collectBlock=[&](BlockId id,std::set<ComponentId>&out){const auto&b=project.blocks.at(id);out.insert(b.components.begin(),b.components.end());for(const auto container:b.containers)collectContainer(container,out);for(const auto&[childId,child]:project.blocks)if(child.parent==id)collectBlock(childId,out);};
        for(const auto&[blockId,block]:project.blocks){std::set<ComponentId>inside;collectBlock(blockId,inside);for(const auto&port:block.ports){project.schematic.setNetScope(port.internalRail,blockId);const auto original=project.schematic.nets().at(port.internalRail).connections;RailId parentRail;auto ensureParent=[&](){if(!parentRail.empty())return;auto rail=makeNet(project.schematic.nets().at(port.internalRail).name);rail.scope=block.parent;parentRail=rail.id;project.schematic.addNet(rail);};for(const auto&connection:original){auto owner=[&](const std::optional<PortId>&endpoint)->std::optional<ComponentId>{return endpoint?std::optional<ComponentId>{project.schematic.ports().at(*endpoint).owner}:std::nullopt;};const auto a=owner(connection.endpointA),b=owner(connection.endpointB);const bool ai=a&&inside.contains(*a),bi=b&&inside.contains(*b);if(ai!=bi){ensureParent();const int internalSide=ai?0:1,externalSide=ai?1:0;const auto external=externalSide==0?connection.endpointA:connection.endpointB;project.schematic.setConnectionBlockEndpoint(port.internalRail,connection.id,externalSide,port.id);Connection parentConnection{newId<ConnectionTag>()};if(internalSide==0){parentConnection.endpointB=external;parentConnection.blockEndpointA=port.id;}else{parentConnection.endpointA=external;parentConnection.blockEndpointB=port.id;}project.schematic.addConnection(parentRail,parentConnection);}else if(!a||!b){const int missing=!a?0:1;project.schematic.setConnectionBlockEndpoint(port.internalRail,connection.id,missing,port.id);}}}}
    }
    if(const auto validation=validateBlocks(project);!validation.accepted)return{{},QString::fromStdString(validation.diagnostics.front().message)};

    for (const auto& value : root["modes"].toArray()) {
        const auto object = value.toObject();
        OperatingMode mode{ModeId{toString(object["id"])}, toString(object["name"])};
        const auto states = object["states"].toObject();
        for (auto it = states.begin(); it != states.end(); ++it) {
            mode.states[ComponentId{it.key().toStdString()}] = it.value().toBool();
        }
        project.modes[mode.id] = std::move(mode);
    }

    for (const auto& value : root["scenarios"].toArray()) {
        const auto object = value.toObject();
        OperationalScenario scenario{ScenarioId{toString(object["id"])},
                                     toString(object["name"]),
                                     object["margin"].toDouble(1.0)};
        for (const auto& item : object["timeline"].toArray()) {
            const auto entry=item.toObject();
            if(entry["type"].toString()=="repeat"){
                TimelineRepeatBlock block;block.repetitions=static_cast<std::size_t>(entry["repetitions"].toInteger());
                for(const auto& segment:entry["segments"].toArray())block.segments.push_back(timelineSegmentFromJson(segment.toObject()));
                scenario.timeline.push_back(std::move(block));
            }else scenario.timeline.push_back(timelineSegmentFromJson(entry));
        }
        project.scenarios[scenario.id] = std::move(scenario);
    }

    for (const auto& value : root["profiles"].toArray()) {
        const auto object = value.toObject();
        AnalysisProfile profile{ProfileId{toString(object["id"])}, toString(object["name"])};
        readValueMap(object["sourceCurrentMax"], profile.sourceCurrentMax);
        readValueMap(object["sourcePowerMax"], profile.sourcePowerMax);
        readValueMap(object["componentLossMax"], profile.componentLossMax);
        readValueMap(object["containerLossMax"], profile.containerLossMax);
        readValueMap(object["blockLossMax"], profile.blockLossMax);
        if (object.contains("globalLossMax")) {
            profile.globalLossMax = PowerW{object["globalLossMax"].toDouble()};
        }
        project.profiles[profile.id] = std::move(profile);
    }

    for (const auto& value : root["snapshots"].toArray()) {
        const auto object = value.toObject();
        AnalysisSnapshot snapshot{SnapshotId{toString(object["id"])},toString(object["name"]),toString(object["timestamp"]),toString(object["comment"])};if(object.contains("profile"))snapshot.profile=ProfileId{toString(object["profile"])};snapshot.nominal=analysisFromJson(object["nominal"].toObject());for(const auto& item:object["scenarios"].toArray()){auto result=scenarioResultFromJson(item.toObject());snapshot.scenarios[result.scenario]=std::move(result);}project.snapshots.push_back(std::move(snapshot));
    }

    const auto presentation = root["presentation"].toObject();
    const auto componentLayouts = presentation["components"].toObject();
    for (auto it = componentLayouts.begin(); it != componentLayouts.end(); ++it) {
        project.presentation.components[ComponentId{it.key().toStdString()}] =
            {pointFromJson(it.value().toObject()["position"])};
    }
    const auto blockLayouts = presentation["blocks"].toObject();
    for (auto it = blockLayouts.begin(); it != blockLayouts.end(); ++it) {
        const BlockId id{it.key().toStdString()};
        if (project.blocks.contains(id))
            project.presentation.blocks[id] = {pointFromJson(it.value().toObject()["position"])};
    }
    const auto blockPortLayouts = presentation["blockPorts"].toObject();
    for (auto it = blockPortLayouts.begin(); it != blockPortLayouts.end(); ++it)
        project.presentation.blockPorts[BlockPortId{it.key().toStdString()}] = {pointFromJson(it.value().toObject()["position"])};
    const auto containerLayouts = presentation["containers"].toObject();
    for (auto it = containerLayouts.begin(); it != containerLayouts.end(); ++it) {
        const auto object = it.value().toObject();
        project.presentation.containers[ContainerId{it.key().toStdString()}] =
            {pointFromJson(object["position"]), object["extraMargin"].toDouble()};
    }
    const auto connectionLayouts = presentation["connections"].toObject();
    for (auto it = connectionLayouts.begin(); it != connectionLayouts.end(); ++it) {
        ConnectionLayout layout;auto object=it.value().toObject();for(const auto& waypoint:object["waypoints"].toArray())layout.waypoints.push_back(pointFromJson(waypoint));if(object.contains("danglingA"))layout.danglingA=pointFromJson(object["danglingA"]);if(object.contains("danglingB"))layout.danglingB=pointFromJson(object["danglingB"]);project.presentation.connections[ConnectionId{it.key().toStdString()}]=std::move(layout);
    }
    const auto railLayouts=presentation["rails"].toObject();
    for(auto it=railLayouts.begin();it!=railLayouts.end();++it){RailLayout layout;auto object=it.value().toObject();if(object.contains("labelPosition"))layout.labelPosition=pointFromJson(object["labelPosition"]);project.presentation.rails[RailId{it.key().toStdString()}]=layout;}
    const auto scenarioCharts=presentation["scenarioCharts"].toObject();for(auto it=scenarioCharts.begin();it!=scenarioCharts.end();++it){ScenarioChartLayout layout;const auto chart=it.value().toObject();const auto measures=chart["measures"].toObject();layout.showInput=measures["input"].toBool(false);layout.showOutput=measures["output"].toBool(false);layout.showLoss=measures.contains("loss")?measures["loss"].toBool():true;for(const auto& value:chart["entities"].toArray()){const auto object=value.toObject();const auto entity=seriesEntityFromJson(object["entity"].toString());if(!entity)continue;const auto color=object["color"].toObject();PowerEntityKey key{*entity,object["entityId"].toString().toStdString()};layout.entities[key]={object["visible"].toBool(),{color["r"].toInt(),color["g"].toInt(),color["b"].toInt()}};}project.presentation.scenarioCharts[ScenarioId{it.key().toStdString()}]=std::move(layout);}
    std::erase_if(project.presentation.scenarioCharts,[&](const auto& entry){return!project.scenarios.contains(entry.first);});
    for(auto&[scenarioId,layout]:project.presentation.scenarioCharts){(void)scenarioId;std::erase_if(layout.entities,[&](const auto& entry){const auto& key=entry.first;const auto& color=entry.second.color;if(color.red<0||color.red>255||color.green<0||color.green>255||color.blue<0||color.blue>255)return true;switch(key.entity){case PowerSeriesEntity::System:return!key.entityId.empty();case PowerSeriesEntity::Source:{const auto id=ComponentId{key.entityId};return!project.schematic.components().contains(id)||!std::holds_alternative<SourceSpec>(project.schematic.components().at(id).spec);}case PowerSeriesEntity::Component:return!project.schematic.components().contains(ComponentId{key.entityId});case PowerSeriesEntity::Container:return!project.schematic.containers().contains(ContainerId{key.entityId});case PowerSeriesEntity::Block:return!project.blocks.contains(BlockId{key.entityId});case PowerSeriesEntity::Rail:return!project.schematic.nets().contains(RailId{key.entityId});case PowerSeriesEntity::Connection:for(const auto&[railId,rail]:project.schematic.nets()){(void)railId;for(const auto& connection:rail.connections)if(connection.id.value()==key.entityId&&connection.endpointA&&connection.endpointB)return false;}return true;}return true;});}

    const auto modeValidation = validateModes(project);
    if (!modeValidation.accepted) {
        return {{}, QString::fromStdString(modeValidation.diagnostics.front().message)};
    }
    const auto scenarioValidation = validateScenarios(project);
    if (!scenarioValidation.accepted) {
        return {{}, QString::fromStdString(scenarioValidation.diagnostics.front().message)};
    }
    const auto profileValidation = validateProfiles(project);
    if (!profileValidation.accepted) {
        return {{}, QString::fromStdString(profileValidation.diagnostics.front().message)};
    }

    return {std::move(project), {}};
}

} // namespace

bool JsonProjectStore::save(const Project& project, const QString& path, QString* error) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    if (file.write(QJsonDocument(projectToJson(project)).toJson()) < 0 || !file.commit()) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    return true;
}

LoadResult JsonProjectStore::load(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {{}, file.errorString()};
    }
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        return {{}, error.errorString()};
    }
    return loadProject(document.object());
}

QString JsonProjectStore::autosavePath(const QString& projectPath) {
    return projectPath + ".autosave.pbt.json";
}

bool JsonProjectStore::saveAutosave(const Project& project, const QString& path, QString* error) {
    return save(project, autosavePath(path), error);
}

bool JsonProjectStore::hasAutosave(const QString& path) {
    return QFileInfo::exists(autosavePath(path));
}

bool JsonProjectStore::discardAutosave(const QString& path) {
    const auto autosave = autosavePath(path);
    return !QFileInfo::exists(autosave) || QFile::remove(autosave);
}

} // namespace pbt::persistence
