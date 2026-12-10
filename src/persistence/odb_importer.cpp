// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "persistence/odb_importer.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <QtCore/private/qzipreader_p.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <limits>
#include <set>

namespace pbt::persistence { namespace {
QString normalized(QString value){value.replace('\\','/');while(value.startsWith("./"))value.remove(0,2);return value.toLower();}
std::string value(const QByteArray&data,const QString&key){const auto match=QRegularExpression(QStringLiteral("(?:^|\\n)%1=([^\\r\\n]*)").arg(QRegularExpression::escape(key))).match(QString::fromUtf8(data));return match.captured(1).trimmed().toStdString();}
double unitFactor(const QByteArray&data,double fallback=1.0){const auto text=QString::fromUtf8(data);if(text.contains(QRegularExpression(QStringLiteral("(?:^|\\n)\\s*(?:U\\s+|UNITS=)(?:IN|INCH)(?:\\s|$)"),QRegularExpression::CaseInsensitiveOption)))return 25.4;if(text.contains(QRegularExpression(QStringLiteral("(?:^|\\n)\\s*(?:U\\s+|UNITS=)MM(?:\\s|$)"),QRegularExpression::CaseInsensitiveOption)))return 1.0;return fallback;}
int curveSegments(double radius,double sweep=2*M_PI){constexpr double tolerance=0.005;if(radius<=0)return 1;const double angle=2*std::acos(std::clamp(1.0-tolerance/radius,-1.0,1.0));const double fraction=std::abs(sweep)/(2*M_PI);return std::clamp(int(std::ceil(std::abs(sweep)/std::max(angle,1.0e-6))),std::max(1,int(std::ceil(16*fraction))),std::max(1,int(std::ceil(4096*fraction))));}
double signedArea(const std::vector<domain::BoardPoint>&polygon){double area=0;if(polygon.size()<3)return 0;for(std::size_t i=0,j=polygon.size()-1;i<polygon.size();j=i++)area+=polygon[j].xMm*polygon[i].yMm-polygon[i].xMm*polygon[j].yMm;return area/2;}
std::vector<std::vector<domain::BoardPoint>> parseContours(const QByteArray&data,double fallback=1.0){std::vector<std::vector<domain::BoardPoint>>contours;std::vector<domain::BoardPoint>*current=nullptr;const double factor=unitFactor(data,fallback);for(const auto&raw:QString::fromUtf8(data).split(QRegularExpression("\\r?\\n"))){const auto fields=raw.trimmed().split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);if(fields.size()>=3&&fields[0]=="OB"){contours.emplace_back();current=&contours.back();current->push_back({fields[1].toDouble()*factor,fields[2].toDouble()*factor});}else if(fields.size()>=3&&fields[0]=="OS"&&current)current->push_back({fields[1].toDouble()*factor,fields[2].toDouble()*factor});else if(fields.size()>=6&&fields[0]=="OC"&&current&&!current->empty()){const double endX=fields[1].toDouble()*factor,endY=fields[2].toDouble()*factor,cx=fields[3].toDouble()*factor,cy=fields[4].toDouble()*factor;const auto start=current->back();double a0=std::atan2(start.yMm-cy,start.xMm-cx),a1=std::atan2(endY-cy,endX-cx);const bool clockwise=fields[5].compare("Y",Qt::CaseInsensitive)==0;if(clockwise)while(a1>=a0)a1-=2*M_PI;else while(a1<=a0)a1+=2*M_PI;const double radius=std::hypot(start.xMm-cx,start.yMm-cy),sweep=a1-a0;const int segments=curveSegments(radius,sweep);for(int i=1;i<=segments;++i){const double angle=a0+sweep*i/segments;current->push_back({cx+radius*std::cos(angle),cy+radius*std::sin(angle)});}}}contours.erase(std::remove_if(contours.begin(),contours.end(),[](const auto&contour){return contour.size()<3;}),contours.end());return contours;}
domain::PhysicalComponentCategory suggestion(const QString&reference,const QString&part,const QString&mount){const auto token=(reference+" "+part).toLower();if(token.contains("logo")||token.contains("silk")||token.contains("drawing"))return domain::PhysicalComponentCategory::Marking;if(reference.startsWith("MIR",Qt::CaseInsensitive)||token.contains("fiducial"))return domain::PhysicalComponentCategory::Fiducial;if(mount=="2"||token.contains("screw")||token.contains("hole")||token.contains("meca"))return domain::PhysicalComponentCategory::Mechanical;return domain::PhysicalComponentCategory::Electrical;}
struct PackageData{QString name;double minX{},minY{},maxX{},maxY{};std::vector<std::vector<domain::BoardPoint>>contours;};
std::vector<PackageData> parsePackages(const QByteArray&data,double fallback){std::vector<PackageData>packages;const double factor=unitFactor(data,fallback);PackageData*current=nullptr;bool contour=false,beforePins=false;std::vector<domain::BoardPoint>*path=nullptr;for(const auto&raw:QString::fromUtf8(data).split(QRegularExpression("\\r?\\n"))){const auto line=raw.trimmed();const auto f=line.split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);if(f.size()>=7&&f[0]=="PKG"){bool ok[4]{};PackageData value;value.name=f[1];value.minX=f[3].toDouble(&ok[0])*factor;value.minY=f[4].toDouble(&ok[1])*factor;value.maxX=f[5].toDouble(&ok[2])*factor;value.maxY=f[6].toDouble(&ok[3])*factor;if(ok[0]&&ok[1]&&ok[2]&&ok[3]){packages.push_back(value);current=&packages.back();beforePins=true;contour=false;path=nullptr;}continue;}if(!current||!beforePins)continue;if(!f.empty()&&f[0]=="PIN"){beforePins=false;continue;}auto addRect=[&](double x,double y,double w,double h){current->contours.push_back({{x,y},{x+w,y},{x+w,y+h},{x,y+h}});};if(f.size()>=5&&f[0]=="RC")addRect(f[1].toDouble()*factor,f[2].toDouble()*factor,f[3].toDouble()*factor,f[4].toDouble()*factor);else if(f.size()>=4&&f[0]=="SQ"){const double x=f[1].toDouble()*factor,y=f[2].toDouble()*factor,h=f[3].toDouble()*factor;addRect(x-h,y-h,2*h,2*h);}else if(f.size()>=4&&f[0]=="CR"){const double x=f[1].toDouble()*factor,y=f[2].toDouble()*factor,r=f[3].toDouble()*factor;std::vector<domain::BoardPoint>circle;const int segments=curveSegments(r);for(int i=0;i<segments;++i){const double a=2*M_PI*i/segments;circle.push_back({x+r*std::cos(a),y+r*std::sin(a)});}current->contours.push_back(std::move(circle));}else if(line=="CT"){contour=true;path=nullptr;}else if(contour&&f.size()>=3&&(f[0]=="OB"||f[0]=="OS")){if(f[0]=="OB"||!path){current->contours.emplace_back();path=&current->contours.back();}path->push_back({f[1].toDouble()*factor,f[2].toDouble()*factor});}else if(contour&&f.size()>=6&&f[0]=="OC"&&path&&!path->empty()){const double endX=f[1].toDouble()*factor,endY=f[2].toDouble()*factor,cx=f[3].toDouble()*factor,cy=f[4].toDouble()*factor;const auto start=path->back();double a0=std::atan2(start.yMm-cy,start.xMm-cx),a1=std::atan2(endY-cy,endX-cx);const bool clockwise=f[5].compare("Y",Qt::CaseInsensitive)==0;if(clockwise)while(a1>=a0)a1-=2*M_PI;else while(a1<=a0)a1+=2*M_PI;const double sweep=a1-a0,radius=std::hypot(start.xMm-cx,start.yMm-cy);const int segments=curveSegments(radius,sweep);for(int i=1;i<=segments;++i){const double a=a0+sweep*i/segments;path->push_back({cx+radius*std::cos(a),cy+radius*std::sin(a)});}}else if(line=="CE")contour=false;}return packages;}
domain::BoardPoint transformed(domain::BoardPoint point,const domain::PhysicalComponent&component,bool mirrored){if(mirrored)point.xMm=-point.xMm;const double a=-component.rotationDeg*M_PI/180.0;return{component.positionXmm+point.xMm*std::cos(a)-point.yMm*std::sin(a),component.positionYmm+point.xMm*std::sin(a)+point.yMm*std::cos(a)};}
void addPackageGeometry(domain::BoardAttachment*board,const domain::PhysicalComponent&component,const PackageData*package,bool mirrored){std::vector<std::vector<domain::BoardPoint>>contours;if(package)contours=package->contours;if(contours.empty()){const double w=component.widthMm>0?component.widthMm:1.0,h=component.heightMm>0?component.heightMm:1.0;contours.push_back({{-w/2,-h/2},{w/2,-h/2},{w/2,h/2},{-w/2,h/2}});}for(auto points:contours){for(auto&point:points)point=transformed(point,component,mirrored);board->renderFeatures.push_back({domain::BoardRenderKind::PackageOutline,component.reference,component.side,std::move(points),true});}}
QString xmlAttribute(const QXmlStreamAttributes& attributes, const QString& name) {
    for (const auto& attribute : attributes)
        if (attribute.name().compare(name, Qt::CaseInsensitive) == 0) return attribute.value().toString();
    return {};
}

double stackupUnitFactor(QString unit) {
    unit = unit.trimmed().toUpper();
    if (unit == "MM") return 1.0;
    if (unit == "UM" || unit == "MICRON" || unit == "MICRONS") return 0.001;
    if (unit == "IN" || unit == "INCH") return 25.4;
    return 0.0254; // ODB++ stackup defaults to MIL.
}

std::vector<domain::BoardStackupVariant> parseStackup(const QByteArray& xml, QStringList* warnings) {
    struct Material { QString name, unit; std::optional<double> thickness, finished, weight; };
    struct PendingLayer { QString name, material, unit; std::optional<double> thickness, finished, weight; };
    struct PendingVariant { domain::BoardStackupVariant value; QString defaultUnit{"MIL"}; std::map<QString,Material> materials; std::vector<PendingLayer> layers; };
    std::vector<PendingVariant> pending;
    PendingVariant* variant = nullptr;
    Material* material = nullptr;
    PendingLayer* layer = nullptr;
    int supplierIndex = 0;
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement()) {
            const auto tag = reader.name().toString();
            const auto attributes = reader.attributes();
            if (tag.compare("StackupFile", Qt::CaseInsensitive) == 0) {
                // Applied to variants created below when present.
            } else if (tag.compare("EdaData", Qt::CaseInsensitive) == 0 || tag.compare("SupplierData", Qt::CaseInsensitive) == 0) {
                pending.emplace_back(); variant = &pending.back();
                variant->value.edaData = tag.compare("EdaData", Qt::CaseInsensitive) == 0;
                const auto company = xmlAttribute(attributes, "CompanyName");
                variant->value.id = variant->value.edaData ? "eda" : QString("supplier-%1").arg(++supplierIndex).toStdString();
                variant->value.name = (variant->value.edaData ? QStringLiteral("CAO") : QStringLiteral("Fournisseur") + (company.isEmpty() ? QString(" %1").arg(supplierIndex) : QString(" · ") + company)).toStdString();
            } else if (variant && tag.compare("Stackup", Qt::CaseInsensitive) == 0) {
                const auto name = xmlAttribute(attributes, "StackupName");
                if (!name.isEmpty()) variant->value.name += " · " + name.toStdString();
                const auto units = xmlAttribute(attributes, "DefaultUnits"); if (!units.isEmpty()) variant->defaultUnit = units;
            } else if (variant && tag.compare("Material", Qt::CaseInsensitive) == 0 && !layer) {
                Material value; value.name = xmlAttribute(attributes, "MaterialName"); value.unit = variant->defaultUnit;
                variant->materials[value.name.toLower()] = value; material = &variant->materials[value.name.toLower()];
            } else if (material && tag.compare("Conductor", Qt::CaseInsensitive) == 0) {
                bool ok=false; const double weight=xmlAttribute(attributes,"CopperWeight_oz_ft2").toDouble(&ok); if(ok)material->weight=weight;
            } else if (material && tag.compare("Default_Thickness", Qt::CaseInsensitive) == 0) {
                bool ok=false; const double thickness=xmlAttribute(attributes,"Thickness").toDouble(&ok); if(ok)material->thickness=thickness;
                bool finishedOk=false; const double finished=xmlAttribute(attributes,"Finished_Thickness").toDouble(&finishedOk); if(finishedOk)material->finished=finished;
                const auto units=xmlAttribute(attributes,"Units"); if(!units.isEmpty())material->unit=units;
            } else if (variant && tag.compare("Layer", Qt::CaseInsensitive) == 0) {
                variant->layers.emplace_back(); layer=&variant->layers.back(); layer->name=xmlAttribute(attributes,"LayerName"); layer->unit=variant->defaultUnit;
                layer->material=xmlAttribute(attributes,"MaterialName");
                bool ok=false;const double thickness=xmlAttribute(attributes,"Thickness").toDouble(&ok);if(ok)layer->thickness=thickness;
                bool finishedOk=false;const double finished=xmlAttribute(attributes,"Finished_Thickness").toDouble(&finishedOk);if(finishedOk)layer->finished=finished;
                const auto units=xmlAttribute(attributes,"Units");if(!units.isEmpty())layer->unit=units;
            } else if (layer && (tag.compare("SpecRef",Qt::CaseInsensitive)==0 || tag.compare("Material",Qt::CaseInsensitive)==0)) {
                const auto name=xmlAttribute(attributes,"MaterialName");if(!name.isEmpty())layer->material=name;
            }
        } else if (reader.isEndElement()) {
            const auto tag=reader.name().toString();
            if(tag.compare("Material",Qt::CaseInsensitive)==0)material=nullptr;
            else if(tag.compare("Layer",Qt::CaseInsensitive)==0)layer=nullptr;
            else if(tag.compare("EdaData",Qt::CaseInsensitive)==0||tag.compare("SupplierData",Qt::CaseInsensitive)==0)variant=nullptr;
        }
    }
    if (reader.hasError()) warnings->push_back(QStringLiteral("Stackup XML invalide : ") + reader.errorString());
    std::vector<domain::BoardStackupVariant> result;
    for (auto& item : pending) {
        for (const auto& source : item.layers) {
            domain::BoardStackupLayerValue value; value.layerName=source.name.toStdString(); value.material=source.material.toStdString(); value.originalUnit=source.unit.toStdString();
            auto thickness=source.finished?source.finished:source.thickness; auto weight=source.weight;
            if(const auto found=item.materials.find(source.material.toLower());found!=item.materials.end()){
                if(value.material.empty())value.material=found->second.name.toStdString();
                if(!thickness)thickness=found->second.finished?found->second.finished:found->second.thickness;
                if(!weight)weight=found->second.weight;
                if(!source.finished&&!source.thickness)value.originalUnit=found->second.unit.toStdString();
            }
            if(thickness)value.thicknessMm=*thickness*stackupUnitFactor(QString::fromStdString(value.originalUnit));
            value.copperWeightOzFt2=weight; item.value.layers.push_back(std::move(value));
        }
        result.push_back(std::move(item.value));
    }
    return result;
}

void applyStackupVariant(domain::BoardAttachment* board) {
    const auto selected=std::ranges::find_if(board->stackupVariants,[&](const auto&variant){return variant.id==board->selectedStackupVariant;});
    for(auto& layer:board->layers){layer.thicknessMm.reset();layer.material.clear();layer.copperWeightOzFt2.reset();layer.stackupOrigin=domain::BoardStackupOrigin::Missing;if(selected!=board->stackupVariants.end()){const auto value=std::ranges::find_if(selected->layers,[&](const auto&candidate){return QString::fromStdString(candidate.layerName).compare(QString::fromStdString(layer.name),Qt::CaseInsensitive)==0;});if(value!=selected->layers.end()){layer.thicknessMm=value->thicknessMm;layer.material=value->material;layer.copperWeightOzFt2=value->copperWeightOzFt2;layer.stackupOrigin=selected->edaData?domain::BoardStackupOrigin::EdaData:domain::BoardStackupOrigin::SupplierData;}}if(layer.manualOverride.material){layer.material=*layer.manualOverride.material;layer.stackupOrigin=domain::BoardStackupOrigin::Manual;}if(layer.manualOverride.thicknessMm){layer.thicknessMm=layer.manualOverride.thicknessMm;layer.stackupOrigin=domain::BoardStackupOrigin::Manual;}}
}


}
QString odbProjectReference(const QString& reference, QMap<QString, int>& placeholderCounters)
{
    const auto source = reference.trimmed().toUpper();
    if (!source.contains('*') && !source.contains('?')) return source;
    auto prefix = source;
    prefix.remove(QRegularExpression("[^A-Z0-9]+"));
    if (prefix.isEmpty()) prefix = "UNASSIGNED";
    return QString("%1_UNASSIGNED_%2").arg(prefix).arg(++placeholderCounters[source]);
}

OdbImportResult OdbImporter::readArchive(const QString&path,OdbImportProgress progress){OdbImportResult output;const auto report=[&](const QString&stage,int percent){if(progress)progress(stage,percent);};report(QStringLiteral("Lecture de l'archive…"),2);QFile source(path);if(!source.open(QIODevice::ReadOnly)){output.error=QStringLiteral("Archive ODB++ illisible.");return output;}if(source.size()>128LL*1024*1024){output.error=QStringLiteral("Archive ODB++ trop volumineuse.");return output;}auto bytes=source.read(128LL*1024*1024+1);if(bytes.size()!=source.size()||bytes.size()>128LL*1024*1024){output.error=QStringLiteral("Lecture incomplète ou archive ODB++ trop volumineuse.");return output;}source.close();report(QStringLiteral("Ouverture de l'archive ZIP…"),8);QBuffer buffer(&bytes);buffer.open(QIODevice::ReadOnly);QZipReader archive(&buffer);if(archive.status()!=QZipReader::NoError){output.error=QStringLiteral("Archive ZIP ODB++ invalide.");return output;}report(QStringLiteral("Indexation des fichiers ODB++…"),12);std::map<QString,QString>paths;const auto infos=archive.fileInfoList();if(infos.size()>10000){output.error=QStringLiteral("Archive contenant trop d'entrées.");return output;}qint64 expanded=0;for(const auto&info:infos){const auto clean=normalized(info.filePath);if(clean.startsWith('/')||clean.contains("../")||clean.count('/')>24||info.size>64LL*1024*1024){output.error=QStringLiteral("Chemin ou entrée dangereux dans l'archive.");return output;}expanded+=info.size;if(expanded>512LL*1024*1024){output.error=QStringLiteral("Archive décompressée trop volumineuse.");return output;}paths[clean]=info.filePath;}report(QString("Indexation terminée — %1 fichier(s)").arg(infos.size()),18);QString infoPath;for(const auto&[clean,original]:paths)if(clean.endsWith("misc/info")){infoPath=original;break;}if(infoPath.isEmpty()){output.error=QStringLiteral("Métadonnées ODB++ absentes.");return output;}const auto root=normalized(infoPath).left(normalized(infoPath).size()-QStringLiteral("misc/info").size());const auto info=archive.fileData(infoPath);domain::BoardAttachment board;board.sourceFileName=QFileInfo(path).fileName().toStdString();board.sourceSha256=QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex().toStdString();const auto major=value(info,"ODB_VERSION_MAJOR"),minor=value(info,"ODB_VERSION_MINOR");board.odbVersion=major+(minor.empty()?"":"."+minor);board.sourceCad=value(info,"ODB_SOURCE");QStringList steps;for(const auto&[clean,original]:paths){Q_UNUSED(original);const auto match=QRegularExpression(QRegularExpression::escape(root)+QStringLiteral("steps/([^/]+)/profile$")).match(clean);if(match.hasMatch())steps<<match.captured(1);}steps.removeDuplicates();if(steps.size()!=1){output.error=steps.isEmpty()?QStringLiteral("Aucun step ODB++ exploitable."):QStringLiteral("Plusieurs steps ODB++ sont présents.");return output;}board.stepName=steps.front().toStdString();const auto base=root+"steps/"+steps.front()+"/";report(QStringLiteral("Import du profil de carte…"),22);
 const auto profile=archive.fileData(paths[base+"profile"]);const double profileFactor=unitFactor(profile);board.profileContours=parseContours(profile);if(board.profileContours.empty()){output.error=QStringLiteral("Profil de carte ODB++ inexploitable.");return output;}const auto outer=std::max_element(board.profileContours.begin(),board.profileContours.end(),[](const auto&a,const auto&b){return std::abs(signedArea(a))<std::abs(signedArea(b));});board.profile=*outer;
 report(QString("Profil importé — %1 point(s)").arg(board.profile.size()),28);report(QStringLiteral("Import de la matrice et des couches…"),30);const auto matrix=QString::fromUtf8(archive.fileData(paths[root+"matrix/matrix"]));const QRegularExpression layerExpression(QStringLiteral("LAYER\\s*\\{([^}]*)\\}"),QRegularExpression::DotMatchesEverythingOption);auto layers=layerExpression.globalMatch(matrix);while(layers.hasNext()){const auto body=layers.next().captured(1);auto field=[&](const QString&name){return QRegularExpression(QStringLiteral("(?:^|\\n)\\s*%1=([^\\r\\n]*)").arg(name),QRegularExpression::CaseInsensitiveOption).match(body).captured(1).trimmed();};if(field("CONTEXT").compare("BOARD",Qt::CaseInsensitive)!=0)continue;const auto type=field("TYPE").toUpper();domain::BoardLayerType kind=domain::BoardLayerType::Other;if(type=="SIGNAL")kind=domain::BoardLayerType::Signal;else if(type=="POWER_GROUND")kind=domain::BoardLayerType::PowerGround;else if(type=="MIXED")kind=domain::BoardLayerType::Mixed;else if(type=="DIELECTRIC")kind=domain::BoardLayerType::Dielectric;else continue;domain::BoardLayer layer;layer.name=field("NAME").toStdString();layer.order=field("ROW").toInt();layer.type=kind;board.layers.push_back(std::move(layer));}report(QString("Couches détectées — %1").arg(board.layers.size()),36);const auto stackupPath=root+"matrix/stackup.xml";if(paths.contains(stackupPath)){report(QStringLiteral("Lecture du stackup ODB++…"),38);board.stackupVariants=parseStackup(archive.fileData(paths[stackupPath]),&output.warnings);const auto eda=std::ranges::find_if(board.stackupVariants,[](const auto&variant){return variant.edaData;});if(eda!=board.stackupVariants.end())board.selectedStackupVariant=eda->id;else if(board.stackupVariants.size()==1)board.selectedStackupVariant=board.stackupVariants.front().id;}else output.warnings<<QStringLiteral("Stackup ODB++ absent : matériaux et épaisseurs à renseigner manuellement.");applyStackupVariant(&board);
 const double componentFallbackFactor=QString::fromStdString(board.sourceCad).contains("ZUKEN",Qt::CaseInsensitive)?25.4:profileFactor;
 const auto edaData=paths.contains(base+"eda/data")?archive.fileData(paths[base+"eda/data"]):QByteArray{};
 const auto packages=parsePackages(edaData,componentFallbackFactor);
 std::set<std::string>references;
 QMap<QString,int>placeholderCounters;
 report(QStringLiteral("Import des composants — faces Top et Bottom…"),40);for(const auto side:{QStringLiteral("top"),QStringLiteral("bot")}){
  const auto componentPath=base+"layers/comp_+_"+side+"/components";if(!paths.contains(componentPath))continue;
  const auto data=archive.fileData(paths[componentPath]);const double factor=unitFactor(data,componentFallbackFactor);
  std::map<int,QString>attributeNames;
  for(const auto&raw:QString::fromUtf8(data).split(QRegularExpression("\\r?\\n"))){
   const auto line=raw.trimmed();
   const auto attribute=QRegularExpression("^@(\\d+)\\s+(\\S+)").match(line);
   if(attribute.hasMatch()){attributeNames[attribute.captured(1).toInt()]=attribute.captured(2);continue;}
   if(!line.startsWith("CMP "))continue;
   const auto sections=line.split(';');
   const auto fields=sections.front().split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);
   if(fields.size()<8){output.error=QString("Enregistrement CMP incomplet sur la face %1 : %2").arg(side.toUpper(),line);return output;}
   bool xok=false,yok=false,rok=false;
   domain::PhysicalComponent component;
   component.positionXmm=fields[2].toDouble(&xok)*factor;component.positionYmm=fields[3].toDouble(&yok)*factor;component.rotationDeg=fields[4].toDouble(&rok);component.side=side=="top"?"TOP":"BOTTOM";
   bool packageOk=false;const int packageIndex=fields[1].toInt(&packageOk);const bool mirrored=fields[5].compare("Y",Qt::CaseInsensitive)==0;
   const auto sourceReference=fields[6].trimmed().toUpper();const auto part=fields[7].trimmed();
   if(!xok||!yok||!rok){output.error=QString("Coordonnées ou rotation invalides pour « %1 » sur la face %2 : %3").arg(sourceReference,side.toUpper(),line);return output;}
   if(sourceReference.isEmpty()){output.error=QString("Référence ODB++ vide sur la face %1 : %2").arg(side.toUpper(),line);return output;}
   const auto reference = odbProjectReference(sourceReference, placeholderCounters);
   if (reference != sourceReference) {
       const auto warning = QString("Repère générique %1 renommé %2").arg(sourceReference, reference);
       component.warnings.push_back(warning.toStdString());
       output.warnings << warning;
   }
   component.reference=reference.toStdString();
   const PackageData*package=packageOk&&packageIndex>=0&&std::size_t(packageIndex)<packages.size()?&packages[std::size_t(packageIndex)]:nullptr;if(package){component.packageName=package->name.toStdString();component.widthMm=package->maxX-package->minX;component.heightMm=package->maxY-package->minY;}else component.warnings.push_back("Géométrie de package absente : rectangle de secours");
   QString mount;
   if(sections.size()>1)for(const auto&assignment:sections[1].split(',',Qt::SkipEmptyParts)){const auto equal=assignment.indexOf('=');if(equal<=0)continue;bool indexOk=false;const auto index=assignment.left(equal).trimmed().toInt(&indexOk);if(indexOk&&attributeNames[index]==".comp_mount_type")mount=assignment.mid(equal+1).trimmed();}
   component.suggestedCategory=suggestion(reference,part,mount);component.category=component.suggestedCategory;
   if(!references.insert(component.reference).second){output.error=QString("Repère ODB++ réellement dupliqué : « %1 » (face %2).").arg(reference,side.toUpper());return output;}
   addPackageGeometry(&board,component,package,mirrored);board.components.push_back(std::move(component));
  }
 }
 if(board.components.empty()){output.error=QStringLiteral("Aucun composant ODB++ trouvé.");return output;}report(QString("Composants importés — %1").arg(board.components.size()),58);report(QStringLiteral("Finalisation de la carte…"),97);std::stable_sort(board.layers.begin(),board.layers.end(),[](const auto&a,const auto&b){return a.order<b.order;});
 const auto selectedVariant=std::ranges::find_if(board.stackupVariants,[&](const auto&variant){return variant.id==board.selectedStackupVariant;});
 std::vector<domain::BoardLayer>stack;stack.reserve(board.layers.size()*2);int dielectricNumber=0;for(std::size_t index=0;index<board.layers.size();++index){stack.push_back(std::move(board.layers[index]));if(index+1>=board.layers.size())continue;const auto conductive=[](const auto&layer){return layer.type!=domain::BoardLayerType::Dielectric;};if(!conductive(stack.back())||!conductive(board.layers[index+1]))continue;
  bool inserted=false;if(selectedVariant!=board.stackupVariants.end()){const auto current=std::ranges::find_if(selectedVariant->layers,[&](const auto&value){return QString::fromStdString(value.layerName).compare(QString::fromStdString(stack.back().name),Qt::CaseInsensitive)==0;});const auto next=std::ranges::find_if(selectedVariant->layers,[&](const auto&value){return QString::fromStdString(value.layerName).compare(QString::fromStdString(board.layers[index+1].name),Qt::CaseInsensitive)==0;});if(current!=selectedVariant->layers.end()&&next!=selectedVariant->layers.end()&&current<next)for(auto value=std::next(current);value<next;++value){domain::BoardLayer dielectric;dielectric.name=value->layerName;dielectric.order=stack.back().order;dielectric.type=domain::BoardLayerType::Dielectric;dielectric.position=domain::BoardLayerPosition::NotApplicable;dielectric.material=value->material;dielectric.thicknessMm=value->thicknessMm;dielectric.stackupOrigin=selectedVariant->edaData?domain::BoardStackupOrigin::EdaData:domain::BoardStackupOrigin::SupplierData;stack.push_back(std::move(dielectric));inserted=true;}}
  if(!inserted){domain::BoardLayer dielectric;dielectric.name=QString("DIELECTRIC_%1").arg(++dielectricNumber).toStdString();dielectric.order=stack.back().order;dielectric.type=domain::BoardLayerType::Dielectric;dielectric.position=domain::BoardLayerPosition::NotApplicable;dielectric.stackupOrigin=domain::BoardStackupOrigin::Missing;stack.push_back(std::move(dielectric));}}
 board.layers=std::move(stack);int copperIndex=0;for(auto&layer:board.layers)if(layer.type!=domain::BoardLayerType::Dielectric)layer.copperIndex=++copperIndex;for(auto&layer:board.layers){if(!layer.copperIndex)layer.position=domain::BoardLayerPosition::NotApplicable;else if(layer.copperIndex==1)layer.position=domain::BoardLayerPosition::Top;else if(layer.copperIndex==copperIndex)layer.position=domain::BoardLayerPosition::Bottom;else layer.position=domain::BoardLayerPosition::Internal;}if(board.layers.empty())output.warnings<<QStringLiteral("Aucune couche conductrice exploitable.");for(const auto&component:board.components)if(component.suggestedCategory!=domain::PhysicalComponentCategory::Electrical)output.warnings<<QStringLiteral("Objets non électriques à vérifier.");output.warnings.removeDuplicates();output.board=std::move(board);archive.close();output.archiveBytes=std::move(bytes);report(QStringLiteral("Import ODB++ terminé"),100);return output;}
}
