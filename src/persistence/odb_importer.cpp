// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "persistence/odb_importer.h"
#include "persistence/odb_copper_geometry.h"
#include "persistence/copper_geometry_codec.h"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QPainterPath>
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
bool insidePolygon(double x,double y,const std::vector<domain::BoardPoint>&polygon){bool inside=false;for(std::size_t i=0,j=polygon.size()-1;polygon.size()>=3&&i<polygon.size();j=i++){const auto&a=polygon[i];const auto&b=polygon[j];if(((a.yMm>y)!=(b.yMm>y))&&(x<(b.xMm-a.xMm)*(y-a.yMm)/(b.yMm-a.yMm)+a.xMm))inside=!inside;}return inside;}
bool insideContours(double x,double y,const std::vector<std::vector<domain::BoardPoint>>&contours){bool inside=false;for(const auto&contour:contours)if(insidePolygon(x,y,contour))inside=!inside;return inside;}
std::vector<std::vector<domain::BoardPoint>> parseContours(const QByteArray&data,double fallback=1.0){std::vector<std::vector<domain::BoardPoint>>contours;std::vector<domain::BoardPoint>*current=nullptr;const double factor=unitFactor(data,fallback);for(const auto&raw:QString::fromUtf8(data).split(QRegularExpression("\\r?\\n"))){const auto fields=raw.trimmed().split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);if(fields.size()>=3&&fields[0]=="OB"){contours.emplace_back();current=&contours.back();current->push_back({fields[1].toDouble()*factor,fields[2].toDouble()*factor});}else if(fields.size()>=3&&fields[0]=="OS"&&current)current->push_back({fields[1].toDouble()*factor,fields[2].toDouble()*factor});else if(fields.size()>=6&&fields[0]=="OC"&&current&&!current->empty()){const double endX=fields[1].toDouble()*factor,endY=fields[2].toDouble()*factor,cx=fields[3].toDouble()*factor,cy=fields[4].toDouble()*factor;const auto start=current->back();double a0=std::atan2(start.yMm-cy,start.xMm-cx),a1=std::atan2(endY-cy,endX-cx);const bool clockwise=fields[5].compare("Y",Qt::CaseInsensitive)==0;if(clockwise)while(a1>=a0)a1-=2*M_PI;else while(a1<=a0)a1+=2*M_PI;const double radius=std::hypot(start.xMm-cx,start.yMm-cy),sweep=a1-a0;const int segments=curveSegments(radius,sweep);for(int i=1;i<=segments;++i){const double angle=a0+sweep*i/segments;current->push_back({cx+radius*std::cos(angle),cy+radius*std::sin(angle)});}}}contours.erase(std::remove_if(contours.begin(),contours.end(),[](const auto&contour){return contour.size()<3;}),contours.end());return contours;}
domain::PhysicalComponentCategory suggestion(const QString&reference,const QString&part,const QString&mount){const auto token=(reference+" "+part).toLower();if(token.contains("logo")||token.contains("silk")||token.contains("drawing"))return domain::PhysicalComponentCategory::Marking;if(reference.startsWith("MIR",Qt::CaseInsensitive)||token.contains("fiducial"))return domain::PhysicalComponentCategory::Fiducial;if(mount=="2"||token.contains("screw")||token.contains("hole")||token.contains("meca"))return domain::PhysicalComponentCategory::Mechanical;return domain::PhysicalComponentCategory::Electrical;}
struct PackageData{QString name;double minX{},minY{},maxX{},maxY{};std::vector<std::vector<domain::BoardPoint>>contours;};
std::vector<PackageData> parsePackages(const QByteArray&data,double fallback){std::vector<PackageData>packages;const double factor=unitFactor(data,fallback);PackageData*current=nullptr;bool contour=false,beforePins=false;std::vector<domain::BoardPoint>*path=nullptr;for(const auto&raw:QString::fromUtf8(data).split(QRegularExpression("\\r?\\n"))){const auto line=raw.trimmed();const auto f=line.split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);if(f.size()>=7&&f[0]=="PKG"){bool ok[4]{};PackageData value;value.name=f[1];value.minX=f[3].toDouble(&ok[0])*factor;value.minY=f[4].toDouble(&ok[1])*factor;value.maxX=f[5].toDouble(&ok[2])*factor;value.maxY=f[6].toDouble(&ok[3])*factor;if(ok[0]&&ok[1]&&ok[2]&&ok[3]){packages.push_back(value);current=&packages.back();beforePins=true;contour=false;path=nullptr;}continue;}if(!current||!beforePins)continue;if(!f.empty()&&f[0]=="PIN"){beforePins=false;continue;}auto addRect=[&](double x,double y,double w,double h){current->contours.push_back({{x,y},{x+w,y},{x+w,y+h},{x,y+h}});};if(f.size()>=5&&f[0]=="RC")addRect(f[1].toDouble()*factor,f[2].toDouble()*factor,f[3].toDouble()*factor,f[4].toDouble()*factor);else if(f.size()>=4&&f[0]=="SQ"){const double x=f[1].toDouble()*factor,y=f[2].toDouble()*factor,h=f[3].toDouble()*factor;addRect(x-h,y-h,2*h,2*h);}else if(f.size()>=4&&f[0]=="CR"){const double x=f[1].toDouble()*factor,y=f[2].toDouble()*factor,r=f[3].toDouble()*factor;std::vector<domain::BoardPoint>circle;const int segments=curveSegments(r);for(int i=0;i<segments;++i){const double a=2*M_PI*i/segments;circle.push_back({x+r*std::cos(a),y+r*std::sin(a)});}current->contours.push_back(std::move(circle));}else if(line=="CT"){contour=true;path=nullptr;}else if(contour&&f.size()>=3&&(f[0]=="OB"||f[0]=="OS")){if(f[0]=="OB"||!path){current->contours.emplace_back();path=&current->contours.back();}path->push_back({f[1].toDouble()*factor,f[2].toDouble()*factor});}else if(contour&&f.size()>=6&&f[0]=="OC"&&path&&!path->empty()){const double endX=f[1].toDouble()*factor,endY=f[2].toDouble()*factor,cx=f[3].toDouble()*factor,cy=f[4].toDouble()*factor;const auto start=path->back();double a0=std::atan2(start.yMm-cy,start.xMm-cx),a1=std::atan2(endY-cy,endX-cx);const bool clockwise=f[5].compare("Y",Qt::CaseInsensitive)==0;if(clockwise)while(a1>=a0)a1-=2*M_PI;else while(a1<=a0)a1+=2*M_PI;const double sweep=a1-a0,radius=std::hypot(start.xMm-cx,start.yMm-cy);const int segments=curveSegments(radius,sweep);for(int i=1;i<=segments;++i){const double a=a0+sweep*i/segments;path->push_back({cx+radius*std::cos(a),cy+radius*std::sin(a)});}}else if(line=="CE")contour=false;}return packages;}
domain::BoardPoint transformed(domain::BoardPoint point,const domain::PhysicalComponent&component,bool mirrored){if(mirrored)point.xMm=-point.xMm;const double a=-component.rotationDeg*M_PI/180.0;return{component.positionXmm+point.xMm*std::cos(a)-point.yMm*std::sin(a),component.positionYmm+point.xMm*std::sin(a)+point.yMm*std::cos(a)};}
void addPackageGeometry(domain::BoardAttachment*board,const domain::PhysicalComponent&component,const PackageData*package,bool mirrored){std::vector<std::vector<domain::BoardPoint>>contours;if(package)contours=package->contours;if(contours.empty()){const double w=component.widthMm>0?component.widthMm:1.0,h=component.heightMm>0?component.heightMm:1.0;contours.push_back({{-w/2,-h/2},{w/2,-h/2},{w/2,h/2},{-w/2,h/2}});}for(auto points:contours){for(auto&point:points)point=transformed(point,component,mirrored);board->renderFeatures.push_back({domain::BoardRenderKind::PackageOutline,component.reference,component.side,std::move(points),true});}}
struct FeatureLink{QString reference;int feature{};domain::BoardRenderKind kind{domain::BoardRenderKind::CopperTrack};};
std::vector<FeatureLink> featureLinks(const QByteArray&eda,int layerIndex,const QString&,const std::map<int,QString>&){std::vector<FeatureLink>links;QString subnet;for(const auto&raw:QString::fromUtf8(eda).split(QRegularExpression("\\r?\\n"))){const auto f=raw.trimmed().split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);if(f.empty())continue;if(f[0]=="SNT")subnet=f.size()>1?f[1]:QString{};else if(f.size()>=4&&f[0]=="FID"&&f[1]=="C"&&f[2].toInt()==layerIndex&&subnet=="TRC")links.push_back({{},f[3].toInt(),domain::BoardRenderKind::CopperTrack});}return links;}
void addRenderFeatures(const QByteArray&features,const std::vector<FeatureLink>&links,const QString&side,const QString&layerName,domain::BoardAttachment*board,double fallback){if(links.empty())return;std::map<int,const FeatureLink*>linksByFeature;for(const auto&link:links)linksByFeature.try_emplace(link.feature,&link);std::map<int,std::pair<double,double>>symbols;const double factor=unitFactor(features,fallback);int index=-1;for(const auto&raw:QString::fromUtf8(features).split(QRegularExpression("\\r?\\n"))){const auto line=raw.trimmed();auto sm=QRegularExpression("^\\$(\\d+)\\s+(?:r|s)([0-9.]+)$",QRegularExpression::CaseInsensitiveOption).match(line);if(sm.hasMatch()){const double d=sm.captured(2).toDouble()*factor/1000.0;symbols[sm.captured(1).toInt()]={d,d};continue;}sm=QRegularExpression("^\\$(\\d+)\\s+(?:rect|oval)([0-9.]+)x([0-9.]+)",QRegularExpression::CaseInsensitiveOption).match(line);if(sm.hasMatch()){symbols[sm.captured(1).toInt()]={sm.captured(2).toDouble()*factor/1000.0,sm.captured(3).toDouble()*factor/1000.0};continue;}if(!line.startsWith("P ")&&!line.startsWith("L ")&&!line.startsWith("A ")&&!line.startsWith("S "))continue;++index;const auto link=linksByFeature.find(index);if(link==linksByFeature.end())continue;const auto f=line.section(';',0,0).split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);std::vector<domain::BoardPoint>points;if(f[0]=="P"&&f.size()>=4){const double x=f[1].toDouble()*factor,y=f[2].toDouble()*factor;const auto [w,h]=symbols[f[3].toInt()];if(w<=0||h<=0)continue;points={{x-w/2,y-h/2},{x+w/2,y-h/2},{x+w/2,y+h/2},{x-w/2,y+h/2}};}else if(f[0]=="L"&&f.size()>=6){const double x1=f[1].toDouble()*factor,y1=f[2].toDouble()*factor,x2=f[3].toDouble()*factor,y2=f[4].toDouble()*factor;const double width=symbols[f[5].toInt()].first;if(width<=0)continue;const double dx=x2-x1,dy=y2-y1,length=std::hypot(dx,dy);if(length<=1e-12)continue;const double nx=-dy/length*width/2,ny=dx/length*width/2;points={{x1+nx,y1+ny},{x2+nx,y2+ny},{x2-nx,y2-ny},{x1-nx,y1-ny}};}else if(f[0]=="A"&&f.size()>=8){const double x1=f[1].toDouble()*factor,y1=f[2].toDouble()*factor,x2=f[3].toDouble()*factor,y2=f[4].toDouble()*factor,cx=f[5].toDouble()*factor,cy=f[6].toDouble()*factor,width=symbols[f[7].toInt()].first;if(width<=0)continue;double a0=std::atan2(y1-cy,x1-cx),a1=std::atan2(y2-cy,x2-cx);const bool clockwise=f.size()>10&&f[10].compare("Y",Qt::CaseInsensitive)==0;if(clockwise)while(a1>=a0)a1-=2*M_PI;else while(a1<=a0)a1+=2*M_PI;const double sweep=a1-a0,radius=std::hypot(x1-cx,y1-cy),inner=std::max(0.0,radius-width/2);const int segments=curveSegments(radius,sweep);for(int i=0;i<=segments;++i){const double a=a0+sweep*i/segments;points.push_back({cx+(radius+width/2)*std::cos(a),cy+(radius+width/2)*std::sin(a)});}for(int i=segments;i>=0;--i){const double a=a0+sweep*i/segments;points.push_back({cx+inner*std::cos(a),cy+inner*std::sin(a)});}}else continue;board->renderFeatures.push_back({link->second->kind,link->second->reference.toStdString(),side.toStdString(),std::move(points),true,layerName.toStdString()});}}

#if 0 // Copper polygonization lives in odb_copper_geometry.cpp.
QPainterPath pathFromContours(const std::vector<std::vector<domain::BoardPoint>>& contours) {
    QPainterPath result;
    result.setFillRule(Qt::OddEvenFill);
    for (const auto& contour : contours) {
        if (contour.size() < 3) continue;
        QPainterPath path(QPointF(contour.front().xMm, contour.front().yMm));
        for (std::size_t index = 1; index < contour.size(); ++index)
            path.lineTo(contour[index].xMm, contour[index].yMm);
        path.closeSubpath();
        result.addPath(path);
    }
    return result;
}

double painterPathArea(const QPainterPath& path) {
    double area = 0.0;
    for (const auto& polygon : path.toFillPolygons()) {
        double twice = 0.0;
        for (qsizetype index = 0; index < polygon.size(); ++index) {
            const auto& a = polygon[index];
            const auto& b = polygon[(index + 1) % polygon.size()];
            twice += a.x() * b.y() - b.x() * a.y();
        }
        area += std::abs(twice) * 0.5;
    }
    return area;
}

QPainterPath unionBatches(std::vector<QPainterPath> paths) {
    if (paths.empty()) return {};
    while (paths.size() > 1) {
        std::vector<QPainterPath> next;
        next.reserve((paths.size() + 1) / 2);
        for (std::size_t index = 0; index < paths.size(); index += 2)
            next.push_back(index + 1 < paths.size() ? paths[index].united(paths[index + 1]) : std::move(paths[index]));
        paths = std::move(next);
    }
    return paths.front().simplified();
}

struct CopperSymbol { QPainterPath shape; double strokeWidth{}; QString name; };

CopperSymbol parseStandardCopperSymbol(const QString& name,double factor) {
    CopperSymbol symbol;symbol.name=name;
    const auto scaled=[factor](const QString& value){return value.toDouble()*factor/1000.0;};
    auto match=QRegularExpression("^(r|s)([0-9.]+)$",QRegularExpression::CaseInsensitiveOption).match(name);
    if(match.hasMatch()){const double size=scaled(match.captured(2));const QRectF bounds(-size/2,-size/2,size,size);if(match.captured(1).compare("r",Qt::CaseInsensitive)==0)symbol.shape.addEllipse(bounds);else symbol.shape.addRect(bounds);symbol.strokeWidth=size;return symbol;}
    match=QRegularExpression("^(rect|oval)([0-9.]+)x([0-9.]+)(?:xr([0-9.]+))?$",QRegularExpression::CaseInsensitiveOption).match(name);
    if(match.hasMatch()){const double width=scaled(match.captured(2)),height=scaled(match.captured(3)),radius=match.captured(4).isEmpty()?0.0:scaled(match.captured(4));const QRectF bounds(-width/2,-height/2,width,height);if(match.captured(1).compare("oval",Qt::CaseInsensitive)==0)symbol.shape.addEllipse(bounds);else if(radius>0)symbol.shape.addRoundedRect(bounds,radius,radius,Qt::AbsoluteSize);else symbol.shape.addRect(bounds);symbol.strokeWidth=std::min(width,height);return symbol;}
    match=QRegularExpression("^(di|oct)([0-9.]+)$",QRegularExpression::CaseInsensitiveOption).match(name);
    if(match.hasMatch()){const int sides=match.captured(1).compare("di",Qt::CaseInsensitive)==0?4:8;const double diameter=scaled(match.captured(2)),radius=diameter/2;QPolygonF polygon;const double offset=sides==4?0.0:M_PI/8;for(int index=0;index<sides;++index){const double angle=offset+2*M_PI*index/sides;polygon<<QPointF(radius*std::cos(angle),radius*std::sin(angle));}symbol.shape.addPolygon(polygon);symbol.shape.closeSubpath();symbol.strokeWidth=diameter;return symbol;}
    match=QRegularExpression("^donut_(r|s)([0-9.]+)x([0-9.]+)$",QRegularExpression::CaseInsensitiveOption).match(name);
    if(match.hasMatch()){const double outer=scaled(match.captured(2)),inner=scaled(match.captured(3));QPainterPath outside,inside;const QRectF outerRect(-outer/2,-outer/2,outer,outer),innerRect(-inner/2,-inner/2,inner,inner);if(match.captured(1).compare("r",Qt::CaseInsensitive)==0){outside.addEllipse(outerRect);inside.addEllipse(innerRect);}else{outside.addRect(outerRect);inside.addRect(innerRect);}symbol.shape=outside.subtracted(inside);symbol.strokeWidth=outer;return symbol;}
    match=QRegularExpression("^donut_o([0-9.]+)x([0-9.]+)x([0-9.]+)$",QRegularExpression::CaseInsensitiveOption).match(name);
    if(match.hasMatch()){const double width=scaled(match.captured(1)),height=scaled(match.captured(2)),line=scaled(match.captured(3));QPainterPath outside,inside;outside.addEllipse(QRectF(-width/2,-height/2,width,height));const double iw=std::max(0.0,width-2*line),ih=std::max(0.0,height-2*line);inside.addEllipse(QRectF(-iw/2,-ih/2,iw,ih));symbol.shape=outside.subtracted(inside);symbol.strokeWidth=std::min(width,height);return symbol;}
    return symbol;
}

void buildCopperGeometry(const QByteArray& data,
                         const std::vector<std::vector<domain::BoardPoint>>& profileContours,
                         domain::BoardLayer* layer, QStringList* warnings) {
    if (data.isEmpty() || profileContours.empty()) return;
    const double factor = unitFactor(data);
    std::map<int, CopperSymbol> symbols;
    std::vector<QPainterPath> positive, negative;
    bool inSurface = false;
    bool surfaceNegative = false;
    std::vector<std::vector<domain::BoardPoint>> surfaceContours;
    std::vector<domain::BoardPoint>* surface = nullptr;
    int unsupported = 0;
    std::map<QString,int> unsupportedSymbols;
    auto append = [&](QPainterPath path, bool isNegative) {
        if (path.isEmpty()) return;
        (isNegative ? negative : positive).push_back(std::move(path));
    };
    auto symbolPath = [&](int id, double x, double y, double rotation, bool mirrored) {
        QPainterPath path;
        const auto found = symbols.find(id);
        if (found == symbols.end() || found->second.shape.isEmpty()) return path;
        QTransform transform;
        transform.translate(x,y);
        transform.rotate(rotation);
        if (mirrored) transform.scale(-1.0,1.0);
        return transform.map(found->second.shape);
    };
    for (const auto& raw : QString::fromUtf8(data).split(QRegularExpression("\\r?\\n"))) {
        const auto text = raw.trimmed();
        auto match = QRegularExpression("^\\$(\\d+)\\s+(\\S+)").match(text);
        if (match.hasMatch()) {auto symbol=parseStandardCopperSymbol(match.captured(2),factor);if(symbol.shape.isEmpty())unsupportedSymbols[match.captured(2)]++;symbols[match.captured(1).toInt()]=std::move(symbol);continue;}
        const auto fields = text.section(';', 0, 0).split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        if (fields.empty()) continue;
        if (fields[0] == "S") { inSurface = true; surfaceNegative = fields.size() > 1 && fields[1].compare("N", Qt::CaseInsensitive) == 0; surfaceContours.clear(); surface = nullptr; continue; }
        if (inSurface && fields.size() >= 3 && (fields[0] == "OB" || fields[0] == "OS")) {
            if (fields[0] == "OB" || !surface) { surfaceContours.emplace_back(); surface = &surfaceContours.back(); }
            surface->push_back({fields[1].toDouble() * factor, fields[2].toDouble() * factor}); continue;
        }
        if (inSurface && fields.size() >= 6 && fields[0] == "OC" && surface && !surface->empty()) {
            const double endX=fields[1].toDouble()*factor,endY=fields[2].toDouble()*factor,cx=fields[3].toDouble()*factor,cy=fields[4].toDouble()*factor;const auto start=surface->back();double a0=std::atan2(start.yMm-cy,start.xMm-cx),a1=std::atan2(endY-cy,endX-cx);const bool clockwise=fields[5].compare("Y",Qt::CaseInsensitive)==0;if(clockwise)while(a1>=a0)a1-=2*M_PI;else while(a1<=a0)a1+=2*M_PI;const double radius=std::hypot(start.xMm-cx,start.yMm-cy),sweep=a1-a0;const int segments=std::max(4,int(std::ceil(std::abs(sweep)/(M_PI/90))));for(int i=1;i<=segments;++i){const double angle=a0+sweep*i/segments;surface->push_back({cx+radius*std::cos(angle),cy+radius*std::sin(angle)});}continue;
        }
        if (inSurface && fields[0] == "OE") { append(pathFromContours(surfaceContours), surfaceNegative); inSurface = false; surface = nullptr; continue; }
        if (fields[0] == "P" && fields.size() >= 4) {
            const bool isNegative=fields.size()>4&&fields[4].compare("N",Qt::CaseInsensitive)==0;
            const double rotation=fields.size()>5?fields[5].toDouble():0.0;const bool mirrored=fields.size()>6&&fields[6].compare("Y",Qt::CaseInsensitive)==0;
            const auto path = symbolPath(fields[3].toInt(), fields[1].toDouble() * factor, fields[2].toDouble() * factor,rotation,mirrored);
            if (path.isEmpty()) {++unsupported;const auto found=symbols.find(fields[3].toInt());if(found!=symbols.end())unsupportedSymbols[found->second.name]++;} else append(path, isNegative);
        } else if ((fields[0] == "L" && fields.size() >= 6) || (fields[0] == "A" && fields.size() >= 8)) {
            const int polarityIndex=fields[0]=="L"?6:8;const bool isNegative=fields.size()>polarityIndex&&fields[polarityIndex].compare("N",Qt::CaseInsensitive)==0;
            const int symbolIndex = fields[0] == "L" ? fields[5].toInt() : fields[7].toInt();
            const auto symbol = symbols.find(symbolIndex);
            if (symbol == symbols.end() || symbol->second.strokeWidth <= 0) { ++unsupported;if(symbol!=symbols.end())unsupportedSymbols[symbol->second.name]++;continue; }
            QPainterPath center(QPointF(fields[1].toDouble()*factor, fields[2].toDouble()*factor));
            if (fields[0] == "L") center.lineTo(fields[3].toDouble()*factor, fields[4].toDouble()*factor);
            else { const double x1=fields[1].toDouble()*factor,y1=fields[2].toDouble()*factor,x2=fields[3].toDouble()*factor,y2=fields[4].toDouble()*factor,cx=fields[5].toDouble()*factor,cy=fields[6].toDouble()*factor;double a0=std::atan2(y1-cy,x1-cx),a1=std::atan2(y2-cy,x2-cx);const bool clockwise=fields.size()>10&&fields[10].compare("Y",Qt::CaseInsensitive)==0;if(clockwise)while(a1>=a0)a1-=2*M_PI;else while(a1<=a0)a1+=2*M_PI;const int segments=std::max(6,int(std::ceil(std::abs(a1-a0)/(M_PI/90))));for(int i=1;i<=segments;++i){const double angle=a0+(a1-a0)*i/segments,r=std::hypot(x1-cx,y1-cy);center.lineTo(cx+r*std::cos(angle),cy+r*std::sin(angle));} }
            QPainterPathStroker stroker; stroker.setWidth(symbol->second.strokeWidth); stroker.setCapStyle(Qt::RoundCap); stroker.setJoinStyle(Qt::RoundJoin); append(stroker.createStroke(center), isNegative);
        }
    }
    const auto profile = pathFromContours(profileContours);
    QPainterPath copper = layer->negativePolarity ? profile.subtracted(unionBatches(std::move(positive))) : unionBatches(std::move(positive));
    copper = copper.subtracted(unionBatches(std::move(negative))).intersected(profile).simplified();
    layer->copperContours.clear();
    for (const auto& polygon : copper.toFillPolygons()) { std::vector<domain::BoardPoint> contour; contour.reserve(std::size_t(polygon.size())); for (const auto& point : polygon) contour.push_back({point.x(), point.y()}); if (contour.size() >= 3) layer->copperContours.push_back(std::move(contour)); }
    layer->boardAreaMm2 = painterPathArea(profile);
    layer->copperAreaMm2 = painterPathArea(copper);
    layer->globalCopperFill = layer->boardAreaMm2 > 0 ? layer->copperAreaMm2 / layer->boardAreaMm2 : 0.0;
    layer->copperAreaComplete = unsupported == 0;
    if (unsupported || !unsupportedSymbols.empty()) {QStringList names;for(const auto&[name,count]:unsupportedSymbols)if(!name.isEmpty())names<<QString("%1 (%2)").arg(name).arg(count);warnings->push_back(QString("%1 : %2 primitive(s) ou symbole(s) cuivre non pris en charge ; taux incomplet%3").arg(QString::fromStdString(layer->name)).arg(unsupported).arg(names.isEmpty()?QString{}:QString(" — ")+names.join(", ")));}
}
#endif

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

#if 0
[[maybe_unused]] void buildCopperGrid(const QByteArray&data,const std::vector<std::vector<domain::BoardPoint>>&profileContours,domain::BoardLayer*layer,QStringList*warnings){if(data.isEmpty()||profileContours.empty())return;struct Shape{bool line{};double x1{},y1{},x2{},y2{},radius{};};const double factor=unitFactor(data);std::map<int,double>diameters;std::vector<Shape>shapes;std::vector<std::vector<domain::BoardPoint>>surfaces;std::vector<domain::BoardPoint>*surface=nullptr;bool inSurface=false;for(const auto&raw:QString::fromUtf8(data).split(QRegularExpression("\\r?\\n"))){const auto text=raw.trimmed();const auto surfaceFields=text.split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);if(text.startsWith("S ")){inSurface=true;surface=nullptr;continue;}if(inSurface&&surfaceFields.size()>=3&&(surfaceFields[0]=="OB"||surfaceFields[0]=="OS")){if(surfaceFields[0]=="OB"||!surface){surfaces.emplace_back();surface=&surfaces.back();}surface->push_back({surfaceFields[1].toDouble()*factor,surfaceFields[2].toDouble()*factor});continue;}if(inSurface&&surfaceFields.size()>=6&&surfaceFields[0]=="OC"&&surface&&!surface->empty()){const double endX=surfaceFields[1].toDouble()*factor,endY=surfaceFields[2].toDouble()*factor,cx=surfaceFields[3].toDouble()*factor,cy=surfaceFields[4].toDouble()*factor;const auto start=surface->back();double a0=std::atan2(start.yMm-cy,start.xMm-cx),a1=std::atan2(endY-cy,endX-cx);const bool clockwise=surfaceFields[5].compare("Y",Qt::CaseInsensitive)==0;if(clockwise)while(a1>=a0)a1-=2*M_PI;else while(a1<=a0)a1+=2*M_PI;const int segments=std::max(4,int(std::ceil(std::abs(a1-a0)/(M_PI/36))));for(int i=1;i<=segments;++i){const double angle=a0+(a1-a0)*i/segments,radius=std::hypot(start.xMm-cx,start.yMm-cy);surface->push_back({cx+radius*std::cos(angle),cy+radius*std::sin(angle)});}continue;}if(inSurface&&text=="OE"){inSurface=false;surface=nullptr;continue;}auto symbol=QRegularExpression("^\\$(\\d+)\\s+r([0-9.]+)$",QRegularExpression::CaseInsensitiveOption).match(text);if(symbol.hasMatch()){diameters[symbol.captured(1).toInt()]=symbol.captured(2).toDouble()*factor/1000.0;continue;}const auto fields=text.section(';',0,0).split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);if(fields.size()>=4&&fields[0]=="P"){bool xok=false,yok=false;const double x=fields[1].toDouble(&xok)*factor,y=fields[2].toDouble(&yok)*factor;if(xok&&yok)shapes.push_back({false,x,y,0,0,diameters[fields[3].toInt()]/2});}else if(fields.size()>=6&&fields[0]=="L"){bool a=false,b=false,c=false,d=false;const double x1=fields[1].toDouble(&a)*factor,y1=fields[2].toDouble(&b)*factor,x2=fields[3].toDouble(&c)*factor,y2=fields[4].toDouble(&d)*factor;if(a&&b&&c&&d)shapes.push_back({true,x1,y1,x2,y2,diameters[fields[5].toInt()]/2});}else if(fields.size()>=8&&fields[0]=="A"){const double x1=fields[1].toDouble()*factor,y1=fields[2].toDouble()*factor,x2=fields[3].toDouble()*factor,y2=fields[4].toDouble()*factor,cx=fields[5].toDouble()*factor,cy=fields[6].toDouble()*factor,radius=diameters[fields[7].toInt()]/2;double a0=std::atan2(y1-cy,x1-cx),a1=std::atan2(y2-cy,x2-cx);const bool clockwise=fields.size()>10&&fields[10].compare("Y",Qt::CaseInsensitive)==0;if(clockwise)while(a1>=a0)a1-=2*M_PI;else while(a1<=a0)a1+=2*M_PI;const int segments=std::max(6,int(std::ceil(std::abs(a1-a0)/(M_PI/36))));double px=x1,py=y1;for(int i=1;i<=segments;++i){const double angle=a0+(a1-a0)*i/segments,nx=cx+std::hypot(x1-cx,y1-cy)*std::cos(angle),ny=cy+std::hypot(x1-cx,y1-cy)*std::sin(angle);shapes.push_back({true,px,py,nx,ny,radius});px=nx;py=ny;}}}if(shapes.empty()&&surfaces.empty())return;double minX=std::numeric_limits<double>::max(),minY=minX,maxX=std::numeric_limits<double>::lowest(),maxY=maxX;for(const auto&contour:profileContours)for(const auto&p:contour){minX=std::min(minX,p.xMm);minY=std::min(minY,p.yMm);maxX=std::max(maxX,p.xMm);maxY=std::max(maxY,p.yMm);}const double step=layer->gridStepMm;const int columns=std::max(0,int(std::ceil((maxX-minX)/step))),rows=std::max(0,int(std::ceil((maxY-minY)/step)));layer->copperCells.clear();layer->boardAreaMm2=0;layer->copperAreaMm2=0;constexpr int samples=8;const double sampleArea=(step/samples)*(step/samples);for(int row=0;row<rows;++row)for(int column=0;column<columns;++column){int boardSamples=0,copperSamples=0;for(int sy=0;sy<samples;++sy)for(int sx=0;sx<samples;++sx){const double x=minX+(column+(sx+.5)/samples)*step,y=minY+(row+(sy+.5)/samples)*step;if(!insideContours(x,y,profileContours))continue;++boardSamples;bool copper=false;for(const auto&s:shapes){if(!s.line)copper=std::hypot(x-s.x1,y-s.y1)<=s.radius;else{const double dx=s.x2-s.x1,dy=s.y2-s.y1,length2=dx*dx+dy*dy,t=length2?std::clamp(((x-s.x1)*dx+(y-s.y1)*dy)/length2,0.0,1.0):0.0;copper=std::hypot(x-(s.x1+t*dx),y-(s.y1+t*dy))<=s.radius;}if(copper)break;}if(!copper){bool surfaceCopper=false;for(const auto&polygon:surfaces){bool inside=false;for(std::size_t i=0,j=polygon.size()-1;polygon.size()>=3&&i<polygon.size();j=i++){const auto&a=polygon[i];const auto&b=polygon[j];if(((a.yMm>y)!=(b.yMm>y))&&(x<(b.xMm-a.xMm)*(y-a.yMm)/(b.yMm-a.yMm)+a.xMm))inside=!inside;}if(inside)surfaceCopper=!surfaceCopper;}copper=surfaceCopper;}copperSamples+=copper;}if(!boardSamples)continue;const double boardArea=boardSamples*sampleArea,copperArea=copperSamples*sampleArea,fill=copperArea/boardArea;layer->boardAreaMm2+=boardArea;layer->copperAreaMm2+=copperArea;if(fill>0)layer->copperCells.push_back({column,row,fill,boardArea,copperArea});}layer->globalCopperFill=layer->boardAreaMm2>0?layer->copperAreaMm2/layer->boardAreaMm2:0;}
#endif
}
OdbImportResult OdbImporter::readArchive(const QString&path,OdbImportProgress progress){OdbImportResult output;const auto report=[&](const QString&stage,int percent){if(progress)progress(stage,percent);};report(QStringLiteral("Lecture de l'archive…"),2);QFile source(path);if(!source.open(QIODevice::ReadOnly)){output.error=QStringLiteral("Archive ODB++ illisible.");return output;}if(source.size()>128LL*1024*1024){output.error=QStringLiteral("Archive ODB++ trop volumineuse.");return output;}const auto bytes=source.readAll();source.close();report(QStringLiteral("Ouverture de l'archive ZIP…"),8);QZipReader archive(path);if(!archive.exists()){output.error=QStringLiteral("Archive ZIP ODB++ invalide.");return output;}report(QStringLiteral("Indexation des fichiers ODB++…"),12);std::map<QString,QString>paths;const auto infos=archive.fileInfoList();if(infos.size()>10000){output.error=QStringLiteral("Archive contenant trop d'entrées.");return output;}qint64 expanded=0;for(const auto&info:infos){const auto clean=normalized(info.filePath);if(clean.startsWith('/')||clean.contains("../")||clean.count('/')>24||info.size>64LL*1024*1024){output.error=QStringLiteral("Chemin ou entrée dangereux dans l'archive.");return output;}expanded+=info.size;if(expanded>512LL*1024*1024){output.error=QStringLiteral("Archive décompressée trop volumineuse.");return output;}paths[clean]=info.filePath;}report(QString("Indexation terminée — %1 fichier(s)").arg(infos.size()),18);QString infoPath;for(const auto&[clean,original]:paths)if(clean.endsWith("misc/info")){infoPath=original;break;}if(infoPath.isEmpty()){output.error=QStringLiteral("Métadonnées ODB++ absentes.");return output;}const auto root=normalized(infoPath).left(normalized(infoPath).size()-QStringLiteral("misc/info").size());const auto info=archive.fileData(infoPath);domain::BoardAttachment board;board.sourceFileName=QFileInfo(path).fileName().toStdString();board.sourceSha256=QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex().toStdString();const auto major=value(info,"ODB_VERSION_MAJOR"),minor=value(info,"ODB_VERSION_MINOR");board.odbVersion=major+(minor.empty()?"":"."+minor);board.sourceCad=value(info,"ODB_SOURCE");QStringList steps;for(const auto&[clean,original]:paths){Q_UNUSED(original);const auto match=QRegularExpression(QRegularExpression::escape(root)+QStringLiteral("steps/([^/]+)/profile$")).match(clean);if(match.hasMatch())steps<<match.captured(1);}steps.removeDuplicates();if(steps.size()!=1){output.error=steps.isEmpty()?QStringLiteral("Aucun step ODB++ exploitable."):QStringLiteral("Plusieurs steps ODB++ sont présents.");return output;}board.stepName=steps.front().toStdString();const auto base=root+"steps/"+steps.front()+"/";report(QStringLiteral("Import du profil de carte…"),22);
 const auto profile=archive.fileData(paths[base+"profile"]);const double profileFactor=unitFactor(profile);board.profileContours=parseContours(profile);if(board.profileContours.empty()){output.error=QStringLiteral("Profil de carte ODB++ inexploitable.");return output;}const auto outer=std::max_element(board.profileContours.begin(),board.profileContours.end(),[](const auto&a,const auto&b){return std::abs(signedArea(a))<std::abs(signedArea(b));});board.profile=*outer;
 report(QString("Profil importé — %1 point(s)").arg(board.profile.size()),28);report(QStringLiteral("Import de la matrice et des couches…"),30);const auto matrix=QString::fromUtf8(archive.fileData(paths[root+"matrix/matrix"]));const QRegularExpression layerExpression(QStringLiteral("LAYER\\s*\\{([^}]*)\\}"),QRegularExpression::DotMatchesEverythingOption);auto layers=layerExpression.globalMatch(matrix);while(layers.hasNext()){const auto body=layers.next().captured(1);auto field=[&](const QString&name){return QRegularExpression(QStringLiteral("(?:^|\\n)\\s*%1=([^\\r\\n]*)").arg(name),QRegularExpression::CaseInsensitiveOption).match(body).captured(1).trimmed();};if(field("CONTEXT").compare("BOARD",Qt::CaseInsensitive)!=0)continue;const auto type=field("TYPE").toUpper();domain::BoardLayerType kind=domain::BoardLayerType::Other;if(type=="SIGNAL")kind=domain::BoardLayerType::Signal;else if(type=="POWER_GROUND")kind=domain::BoardLayerType::PowerGround;else if(type=="MIXED")kind=domain::BoardLayerType::Mixed;else if(type=="DIELECTRIC")kind=domain::BoardLayerType::Dielectric;else continue;domain::BoardLayer layer;layer.name=field("NAME").toStdString();layer.order=field("ROW").toInt();layer.type=kind;layer.negativePolarity=field("POLARITY").compare("NEGATIVE",Qt::CaseInsensitive)==0;board.layers.push_back(std::move(layer));}report(QString("Couches détectées — %1").arg(board.layers.size()),36);const auto stackupPath=root+"matrix/stackup.xml";if(paths.contains(stackupPath)){report(QStringLiteral("Lecture du stackup ODB++…"),38);board.stackupVariants=parseStackup(archive.fileData(paths[stackupPath]),&output.warnings);const auto eda=std::ranges::find_if(board.stackupVariants,[](const auto&variant){return variant.edaData;});if(eda!=board.stackupVariants.end())board.selectedStackupVariant=eda->id;else if(board.stackupVariants.size()==1)board.selectedStackupVariant=board.stackupVariants.front().id;}else output.warnings<<QStringLiteral("Stackup ODB++ absent : matériaux et épaisseurs à renseigner manuellement.");applyStackupVariant(&board);
 const double componentFallbackFactor=QString::fromStdString(board.sourceCad).contains("ZUKEN",Qt::CaseInsensitive)?25.4:profileFactor;
 const auto edaData=paths.contains(base+"eda/data")?archive.fileData(paths[base+"eda/data"]):QByteArray{};
 const auto packages=parsePackages(edaData,componentFallbackFactor);
 std::set<std::string>references;
 std::map<QString,int>placeholderCounters;
 std::map<QString,std::map<int,QString>>componentReferences;
 report(QStringLiteral("Import des composants — faces Top et Bottom…"),40);for(const auto side:{QStringLiteral("top"),QStringLiteral("bot")}){
  const auto componentPath=base+"layers/comp_+_"+side+"/components";if(!paths.contains(componentPath))continue;
  const auto data=archive.fileData(paths[componentPath]);const double factor=unitFactor(data,componentFallbackFactor);
  std::map<int,QString>attributeNames;
  int componentIndex=-1;
  for(const auto&raw:QString::fromUtf8(data).split(QRegularExpression("\\r?\\n"))){
   const auto line=raw.trimmed();
   const auto attribute=QRegularExpression("^@(\\d+)\\s+(\\S+)").match(line);
   if(attribute.hasMatch()){attributeNames[attribute.captured(1).toInt()]=attribute.captured(2);continue;}
   if(!line.startsWith("CMP "))continue;
   ++componentIndex;
   const auto sections=line.split(';');
   const auto fields=sections.front().split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);
   if(fields.size()<8){output.error=QString("Enregistrement CMP incomplet sur la face %1 : %2").arg(side.toUpper(),line);return output;}
   bool xok=false,yok=false,rok=false;
   domain::PhysicalComponent component;
   component.positionXmm=fields[2].toDouble(&xok)*factor;component.positionYmm=fields[3].toDouble(&yok)*factor;component.rotationDeg=fields[4].toDouble(&rok);component.side=side=="top"?"TOP":"BOTTOM";
   bool packageOk=false;const int packageIndex=fields[1].toInt(&packageOk);const bool mirrored=fields[5].compare("Y",Qt::CaseInsensitive)==0;
   auto reference=fields[6].trimmed().toUpper();const auto sourceReference=reference;const auto part=fields[7].trimmed();
   if(!xok||!yok||!rok){output.error=QString("Coordonnées ou rotation invalides pour « %1 » sur la face %2 : %3").arg(reference,side.toUpper(),line);return output;}
   if(reference.isEmpty()){output.error=QString("Référence ODB++ vide sur la face %1 : %2").arg(side.toUpper(),line);return output;}
   if(reference.contains('*')||reference.contains('?')){QString prefix=reference;prefix.remove(QRegularExpression("[^A-Z0-9]+"));if(prefix.isEmpty())prefix="UNASSIGNED";reference=QString("%1_UNASSIGNED_%2").arg(prefix).arg(++placeholderCounters[sourceReference]);component.warnings.push_back(QString("Repère générique %1 renommé %2").arg(sourceReference,reference).toStdString());output.warnings<<QString("Repère générique %1 renommé %2").arg(sourceReference,reference);}
   component.reference=reference.toStdString();
   componentReferences[side][componentIndex]=reference;
   const PackageData*package=packageOk&&packageIndex>=0&&std::size_t(packageIndex)<packages.size()?&packages[std::size_t(packageIndex)]:nullptr;if(package){component.packageName=package->name.toStdString();component.widthMm=package->maxX-package->minX;component.heightMm=package->maxY-package->minY;}else component.warnings.push_back("Géométrie de package absente : rectangle de secours");
   QString mount;
   if(sections.size()>1)for(const auto&assignment:sections[1].split(',',Qt::SkipEmptyParts)){const auto equal=assignment.indexOf('=');if(equal<=0)continue;bool indexOk=false;const auto index=assignment.left(equal).trimmed().toInt(&indexOk);if(indexOk&&attributeNames[index]==".comp_mount_type")mount=assignment.mid(equal+1).trimmed();}
   component.suggestedCategory=suggestion(reference,part,mount);component.category=component.suggestedCategory;
   if(!references.insert(component.reference).second){output.error=QString("Repère ODB++ réellement dupliqué : « %1 » (face %2).").arg(reference,side.toUpper());return output;}
   addPackageGeometry(&board,component,package,mirrored);board.components.push_back(std::move(component));
  }
 }
 if(board.components.empty()){output.error=QStringLiteral("Aucun composant ODB++ trouvé.");return output;}report(QString("Composants importés — %1").arg(board.components.size()),58);std::map<QString,QByteArray>customSymbols;for(const auto&[clean,original]:paths){const auto match=QRegularExpression("(?:^|/)symbols/([^/]+)/features$").match(clean);if(match.hasMatch())customSymbols[match.captured(1).toLower()]=archive.fileData(original);}const auto copperLayerCount=std::count_if(board.layers.begin(),board.layers.end(),[](const auto&layer){return layer.type!=domain::BoardLayerType::Dielectric;});std::size_t copperLayerIndex=0;report(QString("Import du cuivre vectoriel — 0 / %1 couche(s)").arg(copperLayerCount),60);for(auto&layer:board.layers){if(layer.type==domain::BoardLayerType::Dielectric)continue;const auto featurePath=base+"layers/"+QString::fromStdString(layer.name).toLower()+"/features";if(paths.contains(featurePath)){report(QString("%1 — lecture et conversion des primitives").arg(QString::fromStdString(layer.name)),60+int(copperLayerIndex*35/std::max<std::size_t>(1,copperLayerCount)));const auto features=archive.fileData(paths[featurePath]);for(const auto side:{QStringLiteral("top"),QStringLiteral("bot")}){auto links=featureLinks(edaData,layer.order,side,componentReferences[side]);if(side=="bot")links.erase(std::remove_if(links.begin(),links.end(),[](const auto&link){return link.kind==domain::BoardRenderKind::CopperTrack;}),links.end());addRenderFeatures(features,links,side=="top"?"TOP":"BOTTOM",QString::fromStdString(layer.name),&board,componentFallbackFactor);}report(QString("%1 — union, polarités et découpe au profil").arg(QString::fromStdString(layer.name)),62+int(copperLayerIndex*35/std::max<std::size_t>(1,copperLayerCount)));buildCopperGeometry(features,board.profileContours,&layer,&output.warnings,customSymbols);}else output.warnings<<QStringLiteral("Géométrie cuivre absente pour %1").arg(QString::fromStdString(layer.name));++copperLayerIndex;report(QString("Cuivre calculé — %1 / %2 couche(s) : %3").arg(copperLayerIndex).arg(copperLayerCount).arg(QString::fromStdString(layer.name)),60+int(copperLayerIndex*35/std::max<std::size_t>(1,copperLayerCount)));}report(QStringLiteral("Finalisation de la carte…"),97);std::stable_sort(board.layers.begin(),board.layers.end(),[](const auto&a,const auto&b){return a.order<b.order;});
 const auto selectedVariant=std::ranges::find_if(board.stackupVariants,[&](const auto&variant){return variant.id==board.selectedStackupVariant;});
 std::vector<domain::BoardLayer>stack;stack.reserve(board.layers.size()*2);int dielectricNumber=0;for(std::size_t index=0;index<board.layers.size();++index){stack.push_back(std::move(board.layers[index]));if(index+1>=board.layers.size())continue;const auto conductive=[](const auto&layer){return layer.type!=domain::BoardLayerType::Dielectric;};if(!conductive(stack.back())||!conductive(board.layers[index+1]))continue;
  bool inserted=false;if(selectedVariant!=board.stackupVariants.end()){const auto current=std::ranges::find_if(selectedVariant->layers,[&](const auto&value){return QString::fromStdString(value.layerName).compare(QString::fromStdString(stack.back().name),Qt::CaseInsensitive)==0;});const auto next=std::ranges::find_if(selectedVariant->layers,[&](const auto&value){return QString::fromStdString(value.layerName).compare(QString::fromStdString(board.layers[index+1].name),Qt::CaseInsensitive)==0;});if(current!=selectedVariant->layers.end()&&next!=selectedVariant->layers.end()&&current<next)for(auto value=std::next(current);value<next;++value){domain::BoardLayer dielectric;dielectric.name=value->layerName;dielectric.order=stack.back().order;dielectric.type=domain::BoardLayerType::Dielectric;dielectric.position=domain::BoardLayerPosition::NotApplicable;dielectric.material=value->material;dielectric.thicknessMm=value->thicknessMm;dielectric.stackupOrigin=selectedVariant->edaData?domain::BoardStackupOrigin::EdaData:domain::BoardStackupOrigin::SupplierData;stack.push_back(std::move(dielectric));inserted=true;}}
  if(!inserted){domain::BoardLayer dielectric;dielectric.name=QString("DIELECTRIC_%1").arg(++dielectricNumber).toStdString();dielectric.order=stack.back().order;dielectric.type=domain::BoardLayerType::Dielectric;dielectric.position=domain::BoardLayerPosition::NotApplicable;dielectric.stackupOrigin=domain::BoardStackupOrigin::Missing;stack.push_back(std::move(dielectric));}}
 board.layers=std::move(stack);int copperIndex=0;for(auto&layer:board.layers)if(layer.type!=domain::BoardLayerType::Dielectric)layer.copperIndex=++copperIndex;for(auto&layer:board.layers){if(!layer.copperIndex)layer.position=domain::BoardLayerPosition::NotApplicable;else if(layer.copperIndex==1)layer.position=domain::BoardLayerPosition::Top;else if(layer.copperIndex==copperIndex)layer.position=domain::BoardLayerPosition::Bottom;else layer.position=domain::BoardLayerPosition::Internal;}if(board.layers.empty())output.warnings<<QStringLiteral("Aucune couche conductrice exploitable.");for(const auto&component:board.components)if(component.suggestedCategory!=domain::PhysicalComponentCategory::Electrical)output.warnings<<QStringLiteral("Objets non électriques à vérifier.");output.warnings.removeDuplicates();output.board=std::move(board);report(QStringLiteral("Import ODB++ terminé"),100);return output;}
}
