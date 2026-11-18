// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include <QtTest>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtCore/private/qzipwriter_p.h>
#include "persistence/json_project_store.h"
#include "persistence/copper_geometry_codec.h"
#include "persistence/odb_importer.h"
#include "persistence/xlsx_exporter.h"
#include "domain/calculator.h"
using namespace pbt::domain;using namespace pbt::persistence;
static Project sample();
class PersistenceTests : public QObject {
    Q_OBJECT
private slots:
    void roundTrip();
    void rejectsFutureMajor();
    void autosaveLifecycle();
    void rejectsIncompleteMode();
    void rejectsFormerMajor();
    void exportsNativeXlsx();
    void importsGenericOdbReferencesAndReportsRealDuplicates();
    void importsCustomCopperSymbols();
    void compressesCopperGeometryLosslesslyAtMicrometreResolution();
    void migratesVersion14CopperContoursToCompressedGeometry();
    void reportsOdbImportProgress();
    void migratesLegacyCrossBoundaryRailToScopedPorts();
    void persistsBoardRenderGeometryAndLoadsVersion10Fallback();
    void migratesVersion11BoardMappings();
    void roundTripsTypedBoardAssociations();
};

void PersistenceTests::persistsBoardRenderGeometryAndLoadsVersion10Fallback(){QTemporaryDir dir;auto project=sample();auto&board=*project.blocks.begin()->second.board;board.renderFeatures.push_back({BoardRenderKind::PackageOutline,"U1","TOP",{{1,2},{3,2},{3,4}},true,"L1"});const auto path=dir.filePath("geometry.pbt.json");QString error;QVERIFY2(JsonProjectStore::save(project,path,&error),qPrintable(error));QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));auto root=QJsonDocument::fromJson(file.readAll()).object();file.close();QCOMPARE(root["formatVersion"].toObject()["minor"].toInt(),15);auto loaded=JsonProjectStore::load(path);QVERIFY2(loaded.project.has_value(),qPrintable(loaded.error));const auto&feature=loaded.project->blocks.begin()->second.board->renderFeatures.front();QCOMPARE(feature.reference,std::string("U1"));QCOMPARE(feature.layer,std::string("L1"));QCOMPARE(feature.points.size(),size_t(3));QCOMPARE(feature.points.back().yMm,4.0);auto version=root["formatVersion"].toObject();version["minor"]=12;root["formatVersion"]=version;auto blocks=root["blocks"].toArray();auto block=blocks[0].toObject();auto oldBoard=block["board"].toObject();auto oldFeatures=oldBoard["renderFeatures"].toArray();auto oldFeature=oldFeatures[0].toObject();oldFeature.remove("layer");oldFeatures[0]=oldFeature;oldBoard["renderFeatures"]=oldFeatures;block["board"]=oldBoard;blocks[0]=block;root["blocks"]=blocks;QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write(QJsonDocument(root).toJson());file.close();loaded=JsonProjectStore::load(path);QVERIFY2(loaded.project.has_value(),qPrintable(loaded.error));QCOMPARE(loaded.project->blocks.begin()->second.board->renderFeatures.front().layer,std::string{});version["minor"]=10;root["formatVersion"]=version;oldBoard.remove("renderFeatures");block["board"]=oldBoard;blocks[0]=block;root["blocks"]=blocks;QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write(QJsonDocument(root).toJson());file.close();loaded=JsonProjectStore::load(path);QVERIFY2(loaded.project.has_value(),qPrintable(loaded.error));QVERIFY(loaded.project->blocks.begin()->second.board->renderFeatures.empty());}
void PersistenceTests::migratesVersion11BoardMappings(){QTemporaryDir dir;const auto path=dir.filePath("v11.pbt.json");QString error;QVERIFY(JsonProjectStore::save(sample(),path,&error));QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));auto root=QJsonDocument::fromJson(file.readAll()).object();file.close();auto version=root["formatVersion"].toObject();version["minor"]=11;root["formatVersion"]=version;auto blocks=root["blocks"].toArray();auto block=blocks[0].toObject();auto board=block["board"].toObject();const auto association=board["associations"].toArray().at(0).toObject();board.remove("associations");QJsonObject mappings;mappings[association["targetId"].toString()]=association["reference"];board["mappings"]=mappings;block["board"]=board;blocks[0]=block;root["blocks"]=blocks;QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write(QJsonDocument(root).toJson());file.close();const auto loaded=JsonProjectStore::load(path);QVERIFY2(loaded.project.has_value(),qPrintable(loaded.error));const auto&restored=loaded.project->blocks.begin()->second.board->associations.front();QVERIFY(std::holds_alternative<ComponentId>(restored.target));QCOMPARE(restored.reference,std::string("U1"));}
void PersistenceTests::roundTripsTypedBoardAssociations(){QTemporaryDir dir;Project project;auto a=makeLoad("A",{1}),b=makeLoad("B",{2});QVERIFY(project.schematic.addComponent(a).accepted);QVERIFY(project.schematic.addComponent(b).accepted);Container container{newId<ContainerTag>(),"Package",{}, {a.id}};QVERIFY(project.schematic.addContainer(container).accepted);HierarchicalBlock owner{newId<BlockTag>(),"Board"};owner.containers={container.id};HierarchicalBlock child{newId<BlockTag>(),"Child",owner.id};child.components={b.id};BoardAttachment board;PhysicalComponent u1;u1.reference="U1";PhysicalComponent u2;u2.reference="U2";board.components={u1,u2};board.associations={{container.id,"U1"},{child.id,"U2"}};owner.board=board;project.blocks[owner.id]=owner;project.blocks[child.id]=child;const auto path=dir.filePath("typed.pbt.json");QString error;QVERIFY2(JsonProjectStore::save(project,path,&error),qPrintable(error));const auto loaded=JsonProjectStore::load(path);QVERIFY2(loaded.project.has_value(),qPrintable(loaded.error));const auto&associations=loaded.project->blocks.at(owner.id).board->associations;QCOMPARE(associations.size(),size_t(2));QVERIFY(std::holds_alternative<ContainerId>(associations[0].target));QVERIFY(std::holds_alternative<BlockId>(associations[1].target));}

void PersistenceTests::migratesLegacyCrossBoundaryRailToScopedPorts(){QTemporaryDir dir;const auto path=dir.filePath("legacy.pbt.json");Project project;auto source=makeSource("S",{12}),load=makeLoad("L",{3});QVERIFY(project.schematic.addComponent(source).accepted);QVERIFY(project.schematic.addComponent(load).accepted);auto rail=makeNet("12V");QVERIFY(project.schematic.addNet(rail).accepted);QVERIFY(project.schematic.addConnection(rail.id,{newId<ConnectionTag>(),source.output,load.input}).accepted);HierarchicalBlock block{newId<BlockTag>(),"B"};block.components={load.id};block.ports.push_back({newId<BlockPortTag>(),"VIN",PortDirection::Input,rail.id});project.blocks[block.id]=block;QString error;QVERIFY2(JsonProjectStore::save(project,path,&error),qPrintable(error));QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));auto root=QJsonDocument::fromJson(file.readAll()).object();file.close();auto version=root["formatVersion"].toObject();version["minor"]=9;root["formatVersion"]=version;auto schematic=root["schematic"].toObject();auto rails=schematic["rails"].toArray();for(int i=0;i<rails.size();++i){auto object=rails[i].toObject();object.remove("scope");rails[i]=object;}schematic["rails"]=rails;root["schematic"]=schematic;QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write(QJsonDocument(root).toJson());file.close();auto loaded=JsonProjectStore::load(path);QVERIFY2(loaded.project.has_value(),qPrintable(loaded.error));const auto&value=*loaded.project;QCOMPARE(value.schematic.nets().size(),size_t(2));QCOMPARE(value.schematic.nets().at(rail.id).scope,std::optional<BlockId>{block.id});const auto portId=value.blocks.at(block.id).ports.front().id;int linkedFaces=0;for(const auto&[id,net]:value.schematic.nets()){Q_UNUSED(id);for(const auto&connection:net.connections)linkedFaces+=(connection.blockEndpointA==portId||connection.blockEndpointB==portId)?1:0;}QCOMPARE(linkedFaces,2);}
static void writeOdb(const QString&path,const QByteArray&components,const QByteArray&source="KiCad",const QByteArray&eda={},const QByteArray&features=QByteArray("U MM\n$0 r1000\nP 10 10 0 1 0 0\n"),const QByteArray&customSymbol={},const QByteArray&matrix={}){QZipWriter archive(path);archive.addFile("job/misc/info",QByteArray("ODB_VERSION_MAJOR=8\nODB_VERSION_MINOR=1\nODB_SOURCE=")+source+'\n');archive.addFile("job/steps/board/profile",QByteArray("U MM\nOB 0 0\nOS 100 0\nOS 100 50\nOS 0 50\nOE\n"));archive.addFile("job/matrix/matrix",matrix.isEmpty()?QByteArray("LAYER {\nROW=1\nCONTEXT=BOARD\nTYPE=SIGNAL\nNAME=top\n}\n"):matrix);archive.addFile("job/steps/board/layers/comp_+_top/components",components);if(!eda.isEmpty())archive.addFile("job/steps/board/eda/data",eda);archive.addFile("job/steps/board/layers/top/features",features);if(!customSymbol.isEmpty())archive.addFile("job/symbols/custom_pad/features",customSymbol);archive.close();}
static Project sample(){
    Project p;
    p.name="Mission";
    auto source=makeSource("Bus",{28}),load=makeLoad("Payload",{12});
    auto n=makeNet("");
    auto so=*source.output,li=*load.input;
    auto converter=makeDcDcConverter("DC/DC",{5},{{{0},{0.8}},{{10},{0.9}}});
    auto custom=makeCustomLawComponent("Custom",{-5},"Pout / 0.75 + 0.1");
    p.schematic.addComponent(source);p.schematic.addComponent(load);p.schematic.addComponent(converter);p.schematic.addComponent(custom);p.schematic.addNet(n);
    auto connectionId=newId<ConnectionTag>();p.schematic.addConnection(n.id,{connectionId,so,li});
    OperatingMode m{newId<ModeTag>(),"On",{{source.id,true},{load.id,true},{converter.id,true},{custom.id,true}}};
    p.modes[m.id]=m;
    const auto scenarioId=newId<ScenarioTag>();
    OperationalScenario scenario{scenarioId,"Ops",1.2};
    scenario.timeline.push_back(TimelineRepeatBlock{{{m.id,{10}}},3});
    p.scenarios.emplace(scenarioId,std::move(scenario));
    AnalysisProfile profile{newId<ProfileTag>(),"Flight"};
    profile.sourceCurrentMax[source.id]={2.5};
    profile.sourcePowerMax[source.id]={50};
    profile.componentLossMax[load.id]={15};
    profile.globalLossMax=PowerW{20};
    p.profiles[profile.id]=profile;
    AnalysisSnapshot snapshot{newId<SnapshotTag>(),"Baseline","2026-09-16T10:00:00Z","Reference",profile.id};snapshot.nominal=Calculator{}.calculate(p,std::nullopt,profile.id);for(auto result:Calculator{}.calculateScenarios(p,profile.id))snapshot.scenarios[result.scenario]=std::move(result);p.snapshots.push_back(std::move(snapshot));
    p.presentation.components[source.id]={Point{12.5,42}};
    p.presentation.components[load.id]={Point{220,42}};
    p.presentation.connections[connectionId].waypoints={{100,20},{150,20}};
    p.presentation.rails[n.id].labelPosition=Point{125,12};
    p.presentation.scenarioCharts[scenarioId].entities[{PowerSeriesEntity::System,""}]={true,{17,34,51}};p.presentation.scenarioCharts[scenarioId].entities[{PowerSeriesEntity::Connection,connectionId.value()}]={true,{80,90,100}};p.presentation.scenarioCharts[scenarioId].showInput=true;
    Container container{newId<ContainerTag>(),"Payload box",{}, {load.id}};p.schematic.addContainer(container);p.presentation.containers[container.id]={{0,0},12};
    HierarchicalBlock block{newId<BlockTag>(),"Payload board"};block.components={load.id};block.containers={container.id};BoardAttachment board;board.sourceFileName="payload.zip";board.sourceSha256="abc";board.odbVersion="8.1";board.profile={{0,0},{100,0},{100,50},{0,50}};PhysicalComponent physical;physical.reference="U1";physical.packageName="QFN";physical.included=true;board.components.push_back(physical);BoardLayer layer;layer.name="L1";layer.order=1;layer.type=BoardLayerType::Signal;layer.thicknessMm=0.035;layer.material="Copper";layer.globalCopperFill=0.42;layer.boardAreaMm2=5000;layer.copperAreaMm2=2100;layer.copperContours={{{0,0},{42,0},{42,50},{0,50}}};board.layers.push_back(layer);board.associations.push_back({load.id,"U1"});block.board=board;p.blocks[block.id]=block;
    return p;
}
void PersistenceTests::roundTrip(){
    QTemporaryDir d;auto path=d.filePath("x.pbt.json");auto p=sample();BoardLayer bottom;bottom.name="L2";bottom.order=2;bottom.type=BoardLayerType::Signal;bottom.copperIndex=2;bottom.position=BoardLayerPosition::Bottom;p.blocks.begin()->second.board->layers.push_back(bottom);p.presentation.blocks[p.blocks.begin()->first]={{345.0,-72.0}};p.blocks.begin()->second.ports.push_back({newId<BlockPortTag>(),"28V input",PortDirection::Input,p.schematic.nets().begin()->first});const auto blockPortId=p.blocks.begin()->second.ports.front().id;p.presentation.blockPorts[blockPortId]={{-120.0,44.0}};QString error;
    const auto scopedRail=p.schematic.nets().begin()->first;QVERIFY(p.schematic.setNetScope(scopedRail,p.blocks.begin()->first).accepted);std::optional<PortId>sourceOutput;for(const auto&[id,component]:p.schematic.components()){Q_UNUSED(id);if(std::holds_alternative<SourceSpec>(component.spec))sourceOutput=component.output;}QVERIFY(sourceOutput);Connection boundary{newId<ConnectionTag>()};boundary.endpointA=sourceOutput;boundary.blockEndpointB=blockPortId;QVERIFY(p.schematic.addConnection(scopedRail,boundary).accepted);
    QVERIFY2(JsonProjectStore::save(p,path,&error),qPrintable(error));
    auto r=JsonProjectStore::load(path);QVERIFY2(r.project.has_value(),qPrintable(r.error));
    const auto& loaded=*r.project;
    QCOMPARE(loaded.name,std::string("Mission"));
    QCOMPARE(loaded.schematic.components().size(),size_t(4));
    QCOMPARE(loaded.schematic.nets().size(),size_t(1));
    QCOMPARE(loaded.modes.size(),size_t(1));
    QCOMPARE(loaded.scenarios.size(),size_t(1));
    QCOMPARE(loaded.profiles.size(),size_t(1));
    QCOMPARE(loaded.snapshots.size(),size_t(1));
    QCOMPARE(loaded.snapshots.front().comment,std::string("Reference"));
    QCOMPARE(loaded.presentation.blockPorts.at(blockPortId).position.x,-120.0);
    QCOMPARE(loaded.presentation.blockPorts.at(blockPortId).position.y,44.0);
    QCOMPARE(loaded.snapshots.front().nominal.totalSourcePower.value,12.0);
    QCOMPARE(loaded.snapshots.front().scenarios.begin()->second.nominalEnergyJ,360.0);
    const auto& repeat=std::get<TimelineRepeatBlock>(loaded.scenarios.begin()->second.timeline.front());QCOMPARE(repeat.repetitions,size_t(3));QCOMPARE(repeat.segments.front().duration.value,10.0);
    QCOMPARE(loaded.profiles.begin()->second.globalLossMax->value,20.0);
    QCOMPARE(loaded.presentation.components.size(),size_t(2));
    QCOMPARE(loaded.schematic.containers().size(),size_t(1));
    QCOMPARE(loaded.blocks.size(),size_t(1));
    QCOMPARE(loaded.presentation.blocks.at(loaded.blocks.begin()->first).position.x,345.0);
    QCOMPARE(loaded.presentation.blocks.at(loaded.blocks.begin()->first).position.y,-72.0);
    QVERIFY(loaded.blocks.begin()->second.board.has_value());
    QCOMPARE(loaded.blocks.begin()->second.ports.size(),size_t(1));
    QCOMPARE(loaded.blocks.begin()->second.ports.front().name,std::string("28V input"));
    QCOMPARE(loaded.schematic.nets().at(scopedRail).scope,std::optional<BlockId>{loaded.blocks.begin()->first});QVERIFY(std::ranges::any_of(loaded.schematic.nets().at(scopedRail).connections,[&](const auto&connection){return connection.blockEndpointA==blockPortId||connection.blockEndpointB==blockPortId;}));
    QCOMPARE(loaded.blocks.begin()->second.board->components.front().reference,std::string("U1"));
    QCOMPARE(loaded.blocks.begin()->second.board->layers.size(),size_t(3));
    QCOMPARE(loaded.blocks.begin()->second.board->layers[1].type,BoardLayerType::Dielectric);
    std::vector<std::vector<BoardPoint>> decodedCopper;
    QString copperError;
    QVERIFY2(decodeCopperGeometry(loaded.blocks.begin()->second.board->layers.front().copperGeometryBlob,&decodedCopper,&copperError),qPrintable(copperError));
    QCOMPARE(decodedCopper.front().size(),size_t(4));
    QCOMPARE(loaded.presentation.containers.begin()->second.extraMargin,12.0);
    bool hasSourcePosition=false,hasLoadPosition=false;
    for(const auto& [id,layout]:loaded.presentation.components){
        Q_UNUSED(id);
        hasSourcePosition=hasSourcePosition||layout.position.x==12.5;
        hasLoadPosition=hasLoadPosition||layout.position.x==220.0;
    }
    QVERIFY(hasSourcePosition);
    QVERIFY(hasLoadPosition);
    QCOMPARE(loaded.presentation.connections.begin()->second.waypoints.size(),size_t(2));
    QCOMPARE(loaded.schematic.nets().begin()->second.name,std::string("28V"));
    QVERIFY(loaded.schematic.nets().begin()->second.automaticName);
    QCOMPARE(loaded.presentation.rails.begin()->second.labelPosition->x,125.0);
    const auto& layout=loaded.presentation.scenarioCharts.at(loaded.scenarios.begin()->first);QCOMPARE(layout.entities.size(),size_t(2));QVERIFY(layout.entities.at({PowerSeriesEntity::System,""}).visible);QCOMPARE(layout.entities.at({PowerSeriesEntity::System,""}).color.green,34);QCOMPARE(layout.entities.at({PowerSeriesEntity::Connection,loaded.schematic.nets().begin()->second.connections.front().id.value()}).color.blue,100);QVERIFY(layout.showInput);QVERIFY(layout.showLoss);
    bool foundDcDc=false;for(const auto&[id,component]:loaded.schematic.components()){Q_UNUSED(id);if(const auto* spec=std::get_if<DcDcConverterSpec>(&component.spec)){foundDcDc=true;QCOMPARE(spec->curve.size(),size_t(2));QCOMPARE(spec->curve.back().efficiency.value,0.9);}}QVERIFY(foundDcDc);
    bool foundCustom=false;for(const auto&[id,component]:loaded.schematic.components()){Q_UNUSED(id);if(const auto* spec=std::get_if<CustomLawComponentSpec>(&component.spec)){foundCustom=true;QCOMPARE(spec->outputVoltage.value,-5.0);QCOMPARE(spec->expression,std::string("Pout / 0.75 + 0.1"));}}QVERIFY(foundCustom);
}
void PersistenceTests::rejectsFutureMajor(){QTemporaryDir d;auto path=d.filePath("future.pbt.json");QFile f(path);QVERIFY(f.open(QIODevice::WriteOnly));f.write(R"({"formatVersion":{"major":99,"minor":0}})");f.close();auto r=JsonProjectStore::load(path);QVERIFY(!r.project);QVERIFY(!r.error.isEmpty());}
void PersistenceTests::autosaveLifecycle(){QTemporaryDir d;auto path=d.filePath("x.pbt.json");QString e;QVERIFY(JsonProjectStore::saveAutosave(sample(),path,&e));QVERIFY(JsonProjectStore::hasAutosave(path));QVERIFY(JsonProjectStore::discardAutosave(path));QVERIFY(!JsonProjectStore::hasAutosave(path));}
void PersistenceTests::rejectsIncompleteMode(){QTemporaryDir d;auto path=d.filePath("incomplete.pbt.json");auto p=sample();p.modes.begin()->second.states.clear();QString error;QVERIFY(JsonProjectStore::save(p,path,&error));auto r=JsonProjectStore::load(path);QVERIFY(!r.project);QVERIFY(!r.error.isEmpty());}
void PersistenceTests::rejectsFormerMajor(){for(int major:{1,2,3}){QTemporaryDir d;auto path=d.filePath(QString("old-%1.pbt.json").arg(major));QFile f(path);QVERIFY(f.open(QIODevice::WriteOnly));f.write(QString(R"({"formatVersion":{"major":%1,"minor":0}})").arg(major).toUtf8());f.close();QVERIFY(!JsonProjectStore::load(path).project);}}
void PersistenceTests::exportsNativeXlsx(){QTemporaryDir d;const auto path=d.filePath("analysis.xlsx");QString error;XlsxSheet summary{"Résumé",{{QString("Projet"),QString("Mission")},{QString("Énergie"),12.5}}};XlsxSheet data{"Données",{{QString("Début (s)"),QString("Puissance (W)")},{0.0,4.4444}}};QVERIFY2(XlsxExporter::save(path,{summary,data},&error),qPrintable(error));QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));const auto bytes=file.readAll();QVERIFY(bytes.startsWith("PK\x03\x04"));QVERIFY(bytes.contains("xl/worksheets/sheet1.xml"));QVERIFY(bytes.contains("Mission"));QVERIFY(bytes.contains("4.4444"));QVERIFY(bytes.contains(QString("Données").toUtf8()));}
void PersistenceTests::importsGenericOdbReferencesAndReportsRealDuplicates(){QTemporaryDir d;const auto accepted=d.filePath("generic.zip");writeOdb(accepted,QByteArray("@0 .comp_mount_type\nCMP 0 10 10 0 N G*** Logo_First ;0=0\nCMP 0 20 10 0 N G*** Logo_Second ;0=0\nCMP 0 30 10 0 N FIX1 VIS_M2.5 ;0=2\n"));const auto imported=OdbImporter::readArchive(accepted);QVERIFY2(imported.board.has_value(),qPrintable(imported.error));QCOMPARE(imported.board->components.size(),size_t(3));QCOMPARE(imported.board->components[0].reference,std::string("G_UNASSIGNED_1"));QCOMPARE(imported.board->components[1].reference,std::string("G_UNASSIGNED_2"));QCOMPARE(imported.board->components[2].suggestedCategory,PhysicalComponentCategory::Mechanical);QVERIFY(!imported.warnings.filter("renommé").isEmpty());const auto geometry=d.filePath("geometry.zip");writeOdb(geometry,QByteArray("U MM\nCMP 0 10 10 90 N U1 QFN ;\n"),"KiCad",QByteArray("UNITS=MM\nPKG QFN X -2 -1 2 1\nRC -2 -1 4 2\nPIN 1\nSNT TOP T 0 X\nFID C 1 0\nSNT TRC\nFID C 1 1\n"),QByteArray("U MM\n$0 r1000\nP 10 10 0 1 0 0\nL 5 5 15 5 0 1 0\nS P 0\nOB 20 20\nOS 30 20\nOS 30 30\nOS 20 30\nOE\n"));const auto rendered=OdbImporter::readArchive(geometry);QVERIFY2(rendered.board.has_value(),qPrintable(rendered.error));QCOMPARE(rendered.board->components.front().packageName,std::string("QFN"));QCOMPARE(rendered.board->components.front().widthMm,4.0);QVERIFY(std::ranges::any_of(rendered.board->renderFeatures,[](const auto&f){return f.kind==BoardRenderKind::PackageOutline&&f.reference=="U1";}));QVERIFY(std::ranges::none_of(rendered.board->renderFeatures,[](const auto&f){return f.kind==BoardRenderKind::Pad;}));QVERIFY(std::ranges::any_of(rendered.board->renderFeatures,[](const auto&f){return f.kind==BoardRenderKind::CopperTrack&&f.layer=="top";}));QVERIFY(!rendered.board->layers.front().copperGeometryBlob.empty());QVERIFY(rendered.board->layers.front().globalCopperFill>0.0);QVERIFY(rendered.board->layers.front().copperAreaMm2>100.0);const auto rejected=d.filePath("duplicate.zip");writeOdb(rejected,QByteArray("CMP 0 10 10 0 N R1 RES ;\nCMP 0 20 10 0 N r1 RES ;\n"));const auto duplicate=OdbImporter::readArchive(rejected);QVERIFY(!duplicate.board);QVERIFY(duplicate.error.contains("R1"));QVERIFY(duplicate.error.contains("TOP"));}
void PersistenceTests::importsCustomCopperSymbols(){QTemporaryDir d;const auto path=d.filePath("custom.zip");writeOdb(path,QByteArray("CMP 0 10 10 0 N U1 RES ;\n"),"KiCad",{},QByteArray("U MM\n$0 custom_pad\nP 25 20 0 P 0 N\n"),QByteArray("U MM\nS P 0\nOB -3 -2 I\nOS 3 -2\nOS 3 2\nOS -3 2\nOE\nOB -1 -1 H\nOS 1 -1\nOS 1 1\nOS -1 1\nOE\n"));const auto imported=OdbImporter::readArchive(path);QVERIFY2(imported.board.has_value(),qPrintable(imported.error));const auto&layer=imported.board->layers.front();QVERIFY(layer.copperAreaComplete);QVERIFY2(std::abs(layer.copperAreaMm2-20.0)<0.05,qPrintable(QString::number(layer.copperAreaMm2,'f',6)));}
void PersistenceTests::compressesCopperGeometryLosslesslyAtMicrometreResolution(){
    const std::vector<std::vector<BoardPoint>> source{{{1.0004,-2.0004},{1.1236,-2.5006},{9.9996,4.0004}},{{0,0},{0.005,0},{0.005,0.005}}};
    const auto encoded=encodeCopperGeometry(source);
    QCOMPARE(encoded.contourCount,std::uint32_t(2));
    QCOMPARE(encoded.pointCount,std::uint64_t(6));
    QVERIFY(!encoded.blob.empty());
    std::vector<std::vector<BoardPoint>> decoded;QString error;
    QVERIFY2(decodeCopperGeometry(encoded.blob,&decoded,&error),qPrintable(error));
    QCOMPARE(decoded.size(),source.size());
    QCOMPARE(decoded[0].size(),source[0].size());
    QVERIFY(std::abs(decoded[0][1].xMm-1.124)<1e-12);
    QVERIFY(std::abs(decoded[0][1].yMm+2.501)<1e-12);
}
void PersistenceTests::migratesVersion14CopperContoursToCompressedGeometry(){
    QTemporaryDir directory;const auto path=directory.filePath("v14.pbt.json");QString error;QVERIFY(JsonProjectStore::save(sample(),path,&error));
    QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));auto root=QJsonDocument::fromJson(file.readAll()).object();file.close();auto version=root["formatVersion"].toObject();version["minor"]=14;root["formatVersion"]=version;
    auto blocks=root["blocks"].toArray();auto block=blocks[0].toObject();auto board=block["board"].toObject();auto layers=board["layers"].toArray();auto layer=layers[0].toObject();layer.remove("copperGeometry");layer.remove("copperPointCount");layer.remove("copperContourCount");layer["copperContours"]=QJsonArray{QJsonArray{QJsonObject{{"x",0},{"y",0}},QJsonObject{{"x",10},{"y",0}},QJsonObject{{"x",10},{"y",5}},QJsonObject{{"x",0},{"y",5}}}};layers[0]=layer;board["layers"]=layers;block["board"]=board;blocks[0]=block;root["blocks"]=blocks;
    QVERIFY(file.open(QIODevice::WriteOnly|QIODevice::Truncate));file.write(QJsonDocument(root).toJson());file.close();const auto loaded=JsonProjectStore::load(path);QVERIFY2(loaded.project,qPrintable(loaded.error));const auto&loadedLayer=loaded.project->blocks.begin()->second.board->layers.front();QVERIFY(loadedLayer.copperContours.empty());QVERIFY(!loadedLayer.copperGeometryBlob.empty());std::vector<std::vector<BoardPoint>>decoded;QVERIFY(decodeCopperGeometry(loadedLayer.copperGeometryBlob,&decoded));QCOMPARE(decoded.front().size(),std::size_t(4));
}
void PersistenceTests::reportsOdbImportProgress(){QTemporaryDir d;const auto path=d.filePath("progress.zip");writeOdb(path,QByteArray("CMP 0 10 10 0 N U1 RES ;\n"),"KiCad",{},QByteArray("U MM\n$0 r1000\nP 10 10 0 1 0 0\n"),{},QByteArray("LAYER {\nROW=1\nCONTEXT=BOARD\nTYPE=SIGNAL\nNAME=top\n}\nLAYER {\nROW=2\nCONTEXT=BOARD\nTYPE=SIGNAL\nNAME=bottom\n}\n"));QStringList stages;std::vector<int>values;const auto result=OdbImporter::readArchive(path,[&](const QString&stage,int percent){stages<<stage;values.push_back(percent);});QVERIFY2(result.board.has_value(),qPrintable(result.error));QCOMPARE(result.board->layers.size(),size_t(3));QCOMPARE(result.board->layers[0].type,BoardLayerType::Signal);QCOMPARE(result.board->layers[1].type,BoardLayerType::Dielectric);QCOMPARE(result.board->layers[2].type,BoardLayerType::Signal);QVERIFY(!stages.filter("Import des composants").isEmpty());QVERIFY(!stages.filter("Import du cuivre vectoriel — 0").isEmpty());QCOMPARE(values.back(),100);for(std::size_t index=1;index<values.size();++index)QVERIFY(values[index]>=values[index-1]);}
QTEST_APPLESS_MAIN(PersistenceTests)
#include "persistence_tests.moc"
