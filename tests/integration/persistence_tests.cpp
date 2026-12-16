// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include <QtTest>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtCore/private/qzipwriter_p.h>
#include <QtCore/private/qzipreader_p.h>
#include "persistence/project_bundle.h"
#include "persistence/odb_importer.h"
#include "persistence/xlsx_exporter.h"
#include "domain/calculator.h"
using namespace pbt::domain;using namespace pbt::persistence;
// These fixtures exercise the JSON payload in isolation from the project container.
struct JsonFixture {
    static bool save(const Project& project, const QString& path, QString* error)
    {
        QFile file(path);
        const auto json = JsonProjectStore::encode(project);
        if (file.open(QIODevice::WriteOnly) && file.write(json) == json.size()) return true;
        if (error) *error = file.errorString();
        return false;
    }

    static LoadResult load(const QString& path)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) return {{}, file.errorString()};
        return JsonProjectStore::decode(file.readAll());
    }
};
static Project sample();
class PersistenceTests : public QObject {
    Q_OBJECT
private slots:
    void roundTrip();
    void repairsOrphanConnectionsOnLoad();
    void roundTripsGroupedBlocksAndNc();
    void rejectsFutureMajor();
    void autosaveLifecycle();
    void bundlesSharedArchivesAndRejectsChangedBytes();
    void rejectsIncompleteMode();
    void rejectsFormerMajor();
    void exportsNativeXlsx();
    void importsGenericOdbReferencesAndReportsRealDuplicates();
    void reportsOdbImportProgress();
    void persistsBoardRenderGeometry();
    void roundTripsTypedBoardAssociations();
};

void PersistenceTests::persistsBoardRenderGeometry(){QTemporaryDir dir;auto project=sample();auto&board=*project.blocks.begin()->second.board;board.renderFeatures.push_back({BoardRenderKind::PackageOutline,"U1","TOP",{{1,2},{3,2},{3,4}},true});const auto path=dir.filePath("geometry.pbt.json");QString error;QVERIFY2(JsonFixture::save(project,path,&error),qPrintable(error));QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));auto root=QJsonDocument::fromJson(file.readAll()).object();file.close();QCOMPARE(root["formatVersion"].toObject()["minor"].toInt(),15);auto loaded=JsonFixture::load(path);QVERIFY2(loaded.project.has_value(),qPrintable(loaded.error));const auto&feature=loaded.project->blocks.begin()->second.board->renderFeatures.front();QCOMPARE(feature.reference,std::string("U1"));QCOMPARE(feature.points.size(),size_t(3));QCOMPARE(feature.points.back().yMm,4.0);}
void PersistenceTests::roundTripsTypedBoardAssociations(){QTemporaryDir dir;Project project;auto a=makeLoad("A",{1}),b=makeLoad("B",{2});QVERIFY(project.schematic.addComponent(a).accepted);QVERIFY(project.schematic.addComponent(b).accepted);Container container{newId<ContainerTag>(),"Package",{}, {a.id}};QVERIFY(project.schematic.addContainer(container).accepted);HierarchicalBlock owner{newId<BlockTag>(),"Board"};owner.containers={container.id};HierarchicalBlock child{newId<BlockTag>(),"Child",owner.id};child.components={b.id};BoardAttachment board;PhysicalComponent u1;u1.reference="U1";PhysicalComponent u2;u2.reference="U2";board.components={u1,u2};board.associations={{container.id,"U1"},{child.id,"U2"}};owner.board=board;project.blocks[owner.id]=owner;project.blocks[child.id]=child;const auto path=dir.filePath("typed.pbt.json");QString error;QVERIFY2(JsonFixture::save(project,path,&error),qPrintable(error));const auto loaded=JsonFixture::load(path);QVERIFY2(loaded.project.has_value(),qPrintable(loaded.error));const auto&associations=loaded.project->blocks.at(owner.id).board->associations;QCOMPARE(associations.size(),size_t(2));QVERIFY(std::holds_alternative<ContainerId>(associations[0].target));QVERIFY(std::holds_alternative<BlockId>(associations[1].target));}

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
    p.presentation.connections[connectionId].referenceA=Point{175,20};
    p.presentation.rails[n.id].labelPosition=Point{125,12};
    p.presentation.rails[n.id].labelVisible=false;
    p.presentation.scenarioCharts[scenarioId].entities[{PowerSeriesEntity::System,""}]={true,{17,34,51}};p.presentation.scenarioCharts[scenarioId].entities[{PowerSeriesEntity::Connection,connectionId.value()}]={true,{80,90,100}};p.presentation.scenarioCharts[scenarioId].showInput=true;p.presentation.scenarioCharts[scenarioId].showPortCurrent=true;p.presentation.scenarioCharts[scenarioId].entities[{PowerSeriesEntity::Port,so.value()}]={true,{21,22,23}};
    Container container{newId<ContainerTag>(),"Payload box",{}, {load.id}};p.schematic.addContainer(container);p.presentation.containers[container.id]={{0,0},12};
    HierarchicalBlock block{newId<BlockTag>(),"Payload board"};block.components={load.id};block.containers={container.id};BoardAttachment board;board.sourceFileName="payload.zip";board.sourceSha256="abc";board.odbVersion="8.1";board.profile={{0,0},{100,0},{100,50},{0,50}};PhysicalComponent physical;physical.reference="U1";physical.packageName="QFN";physical.included=true;board.components.push_back(physical);BoardLayer layer;layer.name="L1";layer.order=1;layer.type=BoardLayerType::Signal;layer.thicknessMm=0.035;layer.material="Copper";board.layers.push_back(layer);board.associations.push_back({load.id,"U1"});block.board=board;p.blocks[block.id]=block;
    return p;
}
void PersistenceTests::roundTripsGroupedBlocksAndNc() {
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    Project project;
    HierarchicalBlock block{newId<BlockTag>(), "Bloc"};
    auto rail = makeNet("Réserve");
    rail.scope = block.id;
    QVERIFY(project.schematic.addNet(rail).accepted);
    block.ports.push_back({newId<BlockPortTag>(), "Réserve", PortDirection::Output,
                           rail.id, true, true});
    auto input = makeNet("Entrée de réserve");
    input.scope = block.id;
    QVERIFY(project.schematic.addNet(input).accepted);
    const auto load = makeLoad("Charge NC", {1});
    QVERIFY(project.schematic.addComponent(load).accepted);
    const BlockPort inputPort{newId<BlockPortTag>(), "Entrée", PortDirection::Input, input.id, false, true};
    block.components.push_back(load.id);
    block.ports.push_back(inputPort);
    QVERIFY(project.schematic.addConnection(input.id,
        {newId<ConnectionTag>(), std::nullopt, load.input, inputPort.id}).accepted);
    project.blocks.emplace(block.id, block);
    AnalysisSnapshot snapshot{newId<SnapshotTag>(), "Configuration NC", "2026-12-15T10:00:00Z"};
    snapshot.nominal = Calculator{}.calculate(project);
    project.snapshots.push_back(std::move(snapshot));
    const Container group{newId<ContainerTag>(), "Groupe", {}, {}, {block.id}};
    QVERIFY(project.schematic.addContainer(group).accepted);
    const auto path = directory.filePath("group.json");
    QString error;
    QVERIFY2(JsonFixture::save(project, path, &error), qPrintable(error));
    const auto loaded = JsonFixture::load(path);
    QVERIFY2(loaded.project, qPrintable(loaded.error));
    QCOMPARE(loaded.project->schematic.containers().at(group.id).blocks, group.blocks);
    const auto& port = loaded.project->blocks.at(block.id).ports.front();
    QVERIFY(port.internalNc);
    QVERIFY(port.externalNc);
    const auto& result = loaded.project->snapshots.front().nominal;
    QVERIFY(result.components.at(load.id).unpoweredByNoConnect);
    QCOMPARE(result.blocks.at(block.id).noConnectComponents, std::size_t(1));
}

void PersistenceTests::roundTrip(){
    QTemporaryDir d;auto path=d.filePath("x.pbt.json");auto p=sample();
    BoardLayer dielectric;
    dielectric.name = "DIELECTRIC_1";
    dielectric.type = BoardLayerType::Dielectric;
    p.blocks.begin()->second.board->layers.push_back(dielectric);
    BoardLayer bottom;bottom.name="L2";bottom.order=2;bottom.type=BoardLayerType::Signal;bottom.copperIndex=2;bottom.position=BoardLayerPosition::Bottom;p.blocks.begin()->second.board->layers.push_back(bottom);p.presentation.blocks[p.blocks.begin()->first]={{345.0,-72.0}};p.blocks.begin()->second.ports.push_back({newId<BlockPortTag>(),"28V input",PortDirection::Input,p.schematic.nets().begin()->first});const auto blockPortId=p.blocks.begin()->second.ports.front().id;p.presentation.blockPorts[blockPortId]={{-120.0,44.0}};QString error;
    const auto scopedRail=p.schematic.nets().begin()->first;QVERIFY(p.schematic.setNetScope(scopedRail,p.blocks.begin()->first).accepted);std::optional<PortId>sourceOutput;for(const auto&[id,component]:p.schematic.components()){Q_UNUSED(id);if(std::holds_alternative<SourceSpec>(component.spec))sourceOutput=component.output;}QVERIFY(sourceOutput);Connection boundary{newId<ConnectionTag>()};boundary.endpointA=sourceOutput;boundary.blockEndpointB=blockPortId;QVERIFY(p.schematic.addConnection(scopedRail,boundary).accepted);
    QVERIFY2(JsonFixture::save(p,path,&error),qPrintable(error));
    auto r=JsonFixture::load(path);QVERIFY2(r.project.has_value(),qPrintable(r.error));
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
    const auto &flows = loaded.snapshots.front().nominal.ports;
    QVERIFY(!flows.empty());
    QVERIFY(std::ranges::any_of(flows, [](const auto &entry) { return entry.second.power.value == 12.; }));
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
    QCOMPARE(loaded.presentation.connections.begin()->second.referenceA->x,175.0);
    QCOMPARE(loaded.schematic.nets().begin()->second.name,std::string("28V"));
    QVERIFY(loaded.schematic.nets().begin()->second.automaticName);
    QCOMPARE(loaded.presentation.rails.begin()->second.labelPosition->x,125.0);
    QVERIFY(!loaded.presentation.rails.begin()->second.labelVisible);
    const auto& layout=loaded.presentation.scenarioCharts.at(loaded.scenarios.begin()->first);QCOMPARE(layout.entities.size(),size_t(3));QVERIFY(layout.showPortCurrent);QVERIFY(layout.entities.at({PowerSeriesEntity::System,""}).visible);QCOMPARE(layout.entities.at({PowerSeriesEntity::System,""}).color.green,34);QCOMPARE(layout.entities.at({PowerSeriesEntity::Connection,loaded.schematic.nets().begin()->second.connections.front().id.value()}).color.blue,100);QVERIFY(layout.showInput);QVERIFY(layout.showLoss);
    bool foundDcDc=false;for(const auto&[id,component]:loaded.schematic.components()){Q_UNUSED(id);if(const auto* spec=std::get_if<DcDcConverterSpec>(&component.spec)){foundDcDc=true;QCOMPARE(spec->curve.size(),size_t(2));QCOMPARE(spec->curve.back().efficiency.value,0.9);}}QVERIFY(foundDcDc);
    bool foundCustom=false;for(const auto&[id,component]:loaded.schematic.components()){Q_UNUSED(id);if(const auto* spec=std::get_if<CustomLawComponentSpec>(&component.spec)){foundCustom=true;QCOMPARE(spec->outputVoltage.value,-5.0);QCOMPARE(spec->expression,std::string("Pout / 0.75 + 0.1"));}}QVERIFY(foundCustom);
}
void PersistenceTests::rejectsFutureMajor(){QTemporaryDir d;auto path=d.filePath("future.pbt.json");QFile f(path);QVERIFY(f.open(QIODevice::WriteOnly));f.write(R"({"formatVersion":{"major":99,"minor":0}})");f.close();auto r=JsonFixture::load(path);QVERIFY(!r.project);QVERIFY(!r.error.isEmpty());}
void PersistenceTests::bundlesSharedArchivesAndRejectsChangedBytes()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto source = directory.filePath("board.zip");
    writeOdb(source, QByteArray("CMP 0 10 10 0 N U1 RES ;\n"));
    const auto imported = OdbImporter::readArchive(source);
    QVERIFY2(imported.board, qPrintable(imported.error));
    const auto hash = QString::fromStdString(imported.board->sourceSha256);
    Project project;
    project.name = "Deux cartes";
    for (const auto* name : {"Carte A", "Carte B"}) {
        HierarchicalBlock block{newId<BlockTag>(), name};
        block.board = imported.board;
        project.blocks.emplace(block.id, block);
    }

    ProjectArchives archives;
    QString error;
    const auto path = directory.filePath("project.pbt");
    QVERIFY(!ProjectBundle::save(project, archives, path, &error));
    QVERIFY2(archives.store(hash, imported.archiveBytes, &error), qPrintable(error));
    QVERIFY2(ProjectBundle::save(project, archives, path, &error), qPrintable(error));
    QZipReader reader(path);
    QCOMPARE(reader.fileInfoList().size(), 2);
    const auto entry = QString("odb/%1.zip").arg(hash);
    QCOMPARE(reader.fileData(entry), imported.archiveBytes);
    reader.close();

    ProjectArchives reopened;
    const auto restored = ProjectBundle::load(path, reopened);
    QVERIFY2(restored.project, qPrintable(restored.error));
    QCOMPARE(restored.project->blocks.size(), std::size_t(2));

    auto oldJson = QJsonDocument::fromJson(JsonProjectStore::encode(project)).object();
    auto blocks = oldJson["blocks"].toArray();
    auto first = blocks[0].toObject();
    auto oldBoard = first["board"].toObject();
    auto layers = oldBoard["layers"].toArray();
    auto layer = layers[0].toObject();
    layer["copperGeometry"] = "historical blob";
    layer["globalCopperFill"] = 0.75;
    layers[0] = layer;
    oldBoard["layers"] = layers;
    auto features = oldBoard["renderFeatures"].toArray();
    features.append(QJsonObject{{"kind", 2}});
    oldBoard["renderFeatures"] = features;
    first["board"] = oldBoard;
    blocks[0] = first;
    oldJson["blocks"] = blocks;
    const auto previousBundle = directory.filePath("previous.pbt");
    QZipWriter previous(previousBundle);
    previous.addFile("project.json", QJsonDocument(oldJson).toJson());
    previous.addFile(entry, imported.archiveBytes);
    previous.close();
    const auto previousProject = ProjectBundle::load(previousBundle, reopened);
    QVERIFY2(previousProject.project, qPrintable(previousProject.error));
    QCOMPARE(previousProject.project->blocks.begin()->second.board->renderFeatures.size(),
             imported.board->renderFeatures.size());
    QVERIFY(!JsonProjectStore::encode(*previousProject.project).contains("copperGeometry"));

    const auto corruptPath = directory.filePath("corrupt.pbt");
    QZipWriter corrupt(corruptPath);
    corrupt.addFile("project.json", JsonProjectStore::encode(project));
    auto modified = imported.archiveBytes;
    modified[0] = 'X';
    corrupt.addFile(entry, modified);
    corrupt.close();
    const auto failed = ProjectBundle::load(corruptPath, reopened);
    QVERIFY(!failed.project);
    QVERIFY(failed.error.contains("SHA-256"));

    const auto oldPath = directory.filePath("old.pbt.json");
    QVERIFY(JsonFixture::save(project, oldPath, &error));
    QVERIFY(!ProjectBundle::load(oldPath, reopened).project);
}

void PersistenceTests::autosaveLifecycle()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto path = directory.filePath("project.pbt");
    Project project;
    project.name = "Récupération";
    ProjectArchives archives;
    QString error;
    QVERIFY2(ProjectBundle::save(project, archives, ProjectBundle::autosavePath(path), &error), qPrintable(error));
    QVERIFY(ProjectBundle::hasAutosave(path));
    const auto loaded = ProjectBundle::load(ProjectBundle::autosavePath(path), archives);
    QVERIFY2(loaded.project, qPrintable(loaded.error));
    QCOMPARE(loaded.project->name, project.name);
    QVERIFY(ProjectBundle::discardAutosave(path));
    QVERIFY(!ProjectBundle::hasAutosave(path));
}

void PersistenceTests::rejectsIncompleteMode(){QTemporaryDir d;auto path=d.filePath("incomplete.pbt.json");auto p=sample();p.modes.begin()->second.states.clear();QString error;QVERIFY(JsonFixture::save(p,path,&error));auto r=JsonFixture::load(path);QVERIFY(!r.project);QVERIFY(!r.error.isEmpty());}
void PersistenceTests::rejectsFormerMajor(){for(int major:{1,2,3}){QTemporaryDir d;auto path=d.filePath(QString("old-%1.pbt.json").arg(major));QFile f(path);QVERIFY(f.open(QIODevice::WriteOnly));f.write(QString(R"({"formatVersion":{"major":%1,"minor":0}})").arg(major).toUtf8());f.close();QVERIFY(!JsonFixture::load(path).project);}}
void PersistenceTests::exportsNativeXlsx(){QTemporaryDir d;const auto path=d.filePath("analysis.xlsx");QString error;XlsxSheet summary{"Résumé",{{QString("Projet"),QString("Mission")},{QString("Énergie"),12.5}}};XlsxSheet data{"Données",{{QString("Début (s)"),QString("Puissance (W)")},{0.0,4.4444}}};QVERIFY2(XlsxExporter::save(path,{summary,data},&error),qPrintable(error));QFile file(path);QVERIFY(file.open(QIODevice::ReadOnly));const auto bytes=file.readAll();QVERIFY(bytes.startsWith("PK\x03\x04"));QVERIFY(bytes.contains("xl/worksheets/sheet1.xml"));QVERIFY(bytes.contains("Mission"));QVERIFY(bytes.contains("4.4444"));QVERIFY(bytes.contains(QString("Données").toUtf8()));}
void PersistenceTests::importsGenericOdbReferencesAndReportsRealDuplicates(){QTemporaryDir d;const auto accepted=d.filePath("generic.zip");writeOdb(accepted,QByteArray("@0 .comp_mount_type\nCMP 0 10 10 0 N G*** Logo_First ;0=0\nCMP 0 20 10 0 N G*** Logo_Second ;0=0\nCMP 0 30 10 0 N FIX1 VIS_M2.5 ;0=2\n"));const auto imported=OdbImporter::readArchive(accepted);QVERIFY2(imported.board.has_value(),qPrintable(imported.error));QCOMPARE(imported.board->components.size(),size_t(3));QCOMPARE(imported.board->components[0].reference,std::string("G_UNASSIGNED_1"));QCOMPARE(imported.board->components[1].reference,std::string("G_UNASSIGNED_2"));QCOMPARE(imported.board->components[2].suggestedCategory,PhysicalComponentCategory::Mechanical);QVERIFY(!imported.warnings.filter("renommé").isEmpty());const auto geometry=d.filePath("geometry.zip");writeOdb(geometry,QByteArray("U MM\nCMP 0 10 10 90 N U1 QFN ;\n"),"KiCad",QByteArray("UNITS=MM\nPKG QFN X -2 -1 2 1\nRC -2 -1 4 2\nPIN 1\nSNT TOP T 0 X\nFID C 1 0\nSNT TRC\nFID C 1 1\n"),QByteArray("U MM\n$0 r1000\nP 10 10 0 1 0 0\nL 5 5 15 5 0 1 0\nS P 0\nOB 20 20\nOS 30 20\nOS 30 30\nOS 20 30\nOE\n"));const auto rendered=OdbImporter::readArchive(geometry);QVERIFY2(rendered.board.has_value(),qPrintable(rendered.error));QCOMPARE(rendered.board->components.front().packageName,std::string("QFN"));QCOMPARE(rendered.board->components.front().widthMm,4.0);QVERIFY(std::ranges::any_of(rendered.board->renderFeatures,[](const auto&f){return f.kind==BoardRenderKind::PackageOutline&&f.reference=="U1";}));const auto rejected=d.filePath("duplicate.zip");writeOdb(rejected,QByteArray("CMP 0 10 10 0 N R1 RES ;\nCMP 0 20 10 0 N r1 RES ;\n"));const auto duplicate=OdbImporter::readArchive(rejected);QVERIFY(!duplicate.board);QVERIFY(duplicate.error.contains("R1"));QVERIFY(duplicate.error.contains("TOP"));}
void PersistenceTests::reportsOdbImportProgress(){QTemporaryDir d;const auto path=d.filePath("progress.zip");writeOdb(path,QByteArray("CMP 0 10 10 0 N U1 RES ;\n"),"KiCad",{},QByteArray("U MM\n$0 r1000\nP 10 10 0 1 0 0\n"),{},QByteArray("LAYER {\nROW=1\nCONTEXT=BOARD\nTYPE=SIGNAL\nNAME=top\n}\nLAYER {\nROW=2\nCONTEXT=BOARD\nTYPE=SIGNAL\nNAME=bottom\n}\n"));QStringList stages;std::vector<int>values;const auto result=OdbImporter::readArchive(path,[&](const QString&stage,int percent){stages<<stage;values.push_back(percent);});QVERIFY2(result.board.has_value(),qPrintable(result.error));QCOMPARE(result.board->layers.size(),size_t(3));QCOMPARE(result.board->layers[0].type,BoardLayerType::Signal);QCOMPARE(result.board->layers[1].type,BoardLayerType::Dielectric);QCOMPARE(result.board->layers[2].type,BoardLayerType::Signal);QVERIFY(!stages.filter("Import des composants").isEmpty());QVERIFY(!stages.filter("Finalisation de la carte").isEmpty());QCOMPARE(values.back(),100);for(std::size_t index=1;index<values.size();++index)QVERIFY(values[index]>=values[index-1]);}
void PersistenceTests::repairsOrphanConnectionsOnLoad() {
    Project project;
    const auto source = makeSource("Source", {5});
    QVERIFY(project.schematic.addComponent(source).accepted);
    const auto unused = makeNet("Orphan");
    const auto shared = makeNet("Shared");
    auto published = makeNet("Published");
    HierarchicalBlock block{newId<BlockTag>(), "EP"};
    published.scope = block.id;
    block.ports.push_back({newId<BlockPortTag>(), "VIN", PortDirection::Input, published.id});
    project.blocks.emplace(block.id, block);
    for (const auto& rail : {unused, shared, published}) {
        QVERIFY(project.schematic.addNet(rail).accepted);
        const auto id = newId<ConnectionTag>();
        QVERIFY(project.schematic.addConnection(rail.id, Connection{id}).accepted);
        project.presentation.connections[id].danglingA = Point{10, 20};
        project.presentation.rails[rail.id].labelVisible = false;
    }
    const auto pending = newId<ConnectionTag>();
    QVERIFY(project.schematic.addConnection(shared.id, {pending, source.output}).accepted);
    project.presentation.connections[pending].danglingB = Point{30, 40};

    const auto result = JsonProjectStore::decode(JsonProjectStore::encode(project));
    QVERIFY2(result.project, qPrintable(result.error));
    QCOMPARE(result.removedOrphanConnections, std::size_t(3));
    const auto& repaired = *result.project;
    QVERIFY(!repaired.schematic.nets().contains(unused.id));
    QVERIFY(!repaired.presentation.rails.contains(unused.id));
    QVERIFY(repaired.schematic.nets().at(published.id).connections.empty());
    QCOMPARE(repaired.schematic.nets().at(shared.id).connections.front().id, pending);
    QCOMPARE(repaired.presentation.connections.size(), std::size_t(1));
    QCOMPARE(repaired.presentation.connections.at(pending).danglingB->x, 30.0);
    QCOMPARE(JsonProjectStore::decode(JsonProjectStore::encode(repaired)).removedOrphanConnections, std::size_t(0));
}

QTEST_APPLESS_MAIN(PersistenceTests)
#include "persistence_tests.moc"
