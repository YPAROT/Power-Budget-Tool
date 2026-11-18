// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "persistence/odb_copper_geometry.h"
#include "persistence/copper_geometry_codec.h"
#include <clipper2/clipper.h>
#include <QPainterPath>
#include <QRegularExpression>
#include <QTransform>
#include <algorithm>
#include <cmath>
#include <map>

namespace pbt::persistence { namespace {

using namespace Clipper2Lib;
constexpr double kClipperScale=1000.0; // one integer unit is one micrometre
constexpr double kCurveToleranceMm=0.005;

int curveSegments(double radius,double sweep=2*M_PI){
    if(radius<=0||std::abs(sweep)<=0)return 1;
    const double maximumAngle=2*std::acos(std::clamp(1.0-kCurveToleranceMm/radius,-1.0,1.0));
    const double fraction=std::abs(sweep)/(2*M_PI);
    const int lower=std::max(1,int(std::ceil(16*fraction)));
    const int upper=std::max(lower,int(std::ceil(4096*fraction)));
    return std::clamp(int(std::ceil(std::abs(sweep)/std::max(maximumAngle,1.0e-6))),lower,upper);
}

QPainterPath ellipsePath(double width,double height){
    QPainterPath path;const int count=curveSegments(std::max(width,height)/2);
    for(int i=0;i<count;++i){const double a=2*M_PI*i/count;const QPointF point(width*std::cos(a)/2,height*std::sin(a)/2);if(i==0)path.moveTo(point);else path.lineTo(point);}path.closeSubpath();return path;
}

double unitFactor(const QByteArray& data) {
    const auto text=QString::fromUtf8(data);
    if(text.contains(QRegularExpression("(?:^|\\n)\\s*(?:U\\s+|UNITS=)(?:IN|INCH)(?:\\s|$)",QRegularExpression::CaseInsensitiveOption)))return 25.4;
    return 1.0;
}

QPainterPath pathFromContours(const std::vector<std::vector<domain::BoardPoint>>& contours) {
    QPainterPath result;result.setFillRule(Qt::OddEvenFill);
    for(const auto&contour:contours){if(contour.size()<3)continue;QPainterPath path(QPointF(contour.front().xMm,contour.front().yMm));for(std::size_t i=1;i<contour.size();++i)path.lineTo(contour[i].xMm,contour[i].yMm);path.closeSubpath();result.addPath(path);}return result;
}

QPainterPath surfacePath(const std::vector<std::vector<domain::BoardPoint>>&contours,const std::vector<bool>&holes);

Paths64 clipperPaths(const QPainterPath&path){Paths64 result;for(const auto&polygon:path.toSubpathPolygons()){Path64 value;value.reserve(std::size_t(polygon.size()));for(const auto&point:polygon)value.push_back(Point64{std::int64_t(std::llround(point.x()*kClipperScale)),std::int64_t(std::llround(point.y()*kClipperScale))});if(value.size()>1&&value.front()==value.back())value.pop_back();if(value.size()>=3)result.push_back(std::move(value));}return result;}

QPainterPath painterPath(const Paths64&paths){QPainterPath result;result.setFillRule(Qt::OddEvenFill);for(const auto&polygon:paths){if(polygon.size()<3)continue;QPainterPath path(QPointF(double(polygon.front().x)/kClipperScale,double(polygon.front().y)/kClipperScale));for(std::size_t i=1;i<polygon.size();++i)path.lineTo(double(polygon[i].x)/kClipperScale,double(polygon[i].y)/kClipperScale);path.closeSubpath();result.addPath(path);}return result;}

QPainterPath strokePath(const std::vector<domain::BoardPoint>&points,double width){
    if(points.empty()||width<=0)return{};Path64 center;center.reserve(points.size());for(const auto&point:points)center.push_back({std::int64_t(std::llround(point.xMm*kClipperScale)),std::int64_t(std::llround(point.yMm*kClipperScale))});ClipperOffset offset(2.0,kCurveToleranceMm*kClipperScale);offset.AddPath(center,JoinType::Round,EndType::Round);Paths64 result;offset.Execute(width*kClipperScale/2,result);return painterPath(result);
}

QPainterPath booleanPath(ClipType type,const QPainterPath&subject,const QPainterPath&clip={}){Clipper64 engine;engine.AddSubject(clipperPaths(subject));if(!clip.isEmpty())engine.AddClip(clipperPaths(clip));Paths64 solution;engine.Execute(type,FillRule::NonZero,solution);return painterPath(solution);}

QPainterPath surfacePath(const std::vector<std::vector<domain::BoardPoint>>&contours,const std::vector<bool>&holes){Paths64 islands,openings;for(std::size_t i=0;i<contours.size();++i){auto paths=clipperPaths(pathFromContours({contours[i]}));auto&target=i<holes.size()&&holes[i]?openings:islands;target.insert(target.end(),std::make_move_iterator(paths.begin()),std::make_move_iterator(paths.end()));}Clipper64 engine;engine.AddSubject(islands);engine.AddClip(openings);Paths64 solution;engine.Execute(ClipType::Difference,FillRule::NonZero,solution);return painterPath(solution);}

double pathArea(const QPainterPath& path) {
    return std::abs(Area(clipperPaths(path)))/(kClipperScale*kClipperScale);
}

QPainterPath unionBatches(std::vector<QPainterPath> paths,const std::function<bool()>&cancelled={}) {
    constexpr std::size_t batchSize=128;
    while(paths.size()>1){if(cancelled&&cancelled())return {};std::vector<QPainterPath>next;next.reserve((paths.size()+batchSize-1)/batchSize);for(std::size_t begin=0;begin<paths.size();begin+=batchSize){Paths64 subjects;const auto end=std::min(paths.size(),begin+batchSize);for(std::size_t i=begin;i<end;++i){if(cancelled&&cancelled())return {};auto converted=clipperPaths(paths[i]);subjects.insert(subjects.end(),std::make_move_iterator(converted.begin()),std::make_move_iterator(converted.end()));}next.push_back(painterPath(Union(subjects,FillRule::NonZero)));}paths=std::move(next);}return paths.empty()?QPainterPath{}:paths.front();
}

struct Symbol{QPainterPath shape;double strokeWidth{};QString name;};

Symbol standardSymbol(const QString&name,double factor){
    Symbol symbol;symbol.name=name;const auto scaled=[factor](const QString&v){return v.toDouble()*factor/1000.0;};
    auto m=QRegularExpression("^(r|s)([0-9.]+)$",QRegularExpression::CaseInsensitiveOption).match(name);
    if(m.hasMatch()){const double d=scaled(m.captured(2));const QRectF r(-d/2,-d/2,d,d);if(m.captured(1).compare("r",Qt::CaseInsensitive)==0)symbol.shape=ellipsePath(d,d);else symbol.shape.addRect(r);symbol.strokeWidth=d;return symbol;}
    m=QRegularExpression("^(rect|oval)([0-9.]+)x([0-9.]+)(?:xr([0-9.]+))?$",QRegularExpression::CaseInsensitiveOption).match(name);
    if(m.hasMatch()){const double w=scaled(m.captured(2)),h=scaled(m.captured(3)),radius=m.captured(4).isEmpty()?0:scaled(m.captured(4));const QRectF r(-w/2,-h/2,w,h);if(m.captured(1).compare("oval",Qt::CaseInsensitive)==0)symbol.shape=ellipsePath(w,h);else if(radius>0){const double rr=std::min({radius,w/2,h/2});std::vector<domain::BoardPoint>points;auto corner=[&](double cx,double cy,double start){const int n=curveSegments(rr,M_PI/2);for(int i=0;i<=n;++i){const double a=start+i*(M_PI/2)/n;points.push_back({cx+rr*std::cos(a),cy+rr*std::sin(a)});}};corner(w/2-rr,-h/2+rr,-M_PI/2);corner(w/2-rr,h/2-rr,0);corner(-w/2+rr,h/2-rr,M_PI/2);corner(-w/2+rr,-h/2+rr,M_PI);symbol.shape=pathFromContours({points});}else symbol.shape.addRect(r);symbol.strokeWidth=std::min(w,h);return symbol;}
    m=QRegularExpression("^(di|oct)([0-9.]+)$",QRegularExpression::CaseInsensitiveOption).match(name);
    if(m.hasMatch()){const int count=m.captured(1).compare("di",Qt::CaseInsensitive)==0?4:8;const double d=scaled(m.captured(2)),radius=d/2,offset=count==4?0:M_PI/8;QPolygonF polygon;for(int i=0;i<count;++i){const double a=offset+2*M_PI*i/count;polygon<<QPointF(radius*std::cos(a),radius*std::sin(a));}symbol.shape.addPolygon(polygon);symbol.shape.closeSubpath();symbol.strokeWidth=d;return symbol;}
    m=QRegularExpression("^donut_(r|s)([0-9.]+)x([0-9.]+)$",QRegularExpression::CaseInsensitiveOption).match(name);
    if(m.hasMatch()){const double outer=scaled(m.captured(2)),inner=scaled(m.captured(3));QPainterPath a,b;const QRectF ro(-outer/2,-outer/2,outer,outer),ri(-inner/2,-inner/2,inner,inner);if(m.captured(1).compare("r",Qt::CaseInsensitive)==0){a=ellipsePath(outer,outer);b=ellipsePath(inner,inner);}else{a.addRect(ro);b.addRect(ri);}symbol.shape=booleanPath(ClipType::Difference,a,b);symbol.strokeWidth=outer;return symbol;}
    m=QRegularExpression("^donut_o([0-9.]+)x([0-9.]+)x([0-9.]+)$",QRegularExpression::CaseInsensitiveOption).match(name);
    if(m.hasMatch()){const double w=scaled(m.captured(1)),h=scaled(m.captured(2)),line=scaled(m.captured(3)),iw=std::max(0.0,w-2*line),ih=std::max(0.0,h-2*line);symbol.shape=booleanPath(ClipType::Difference,ellipsePath(w,h),ellipsePath(iw,ih));symbol.strokeWidth=std::min(w,h);return symbol;}
    return symbol;
}

void addArc(std::vector<domain::BoardPoint>*points,double endX,double endY,double cx,double cy,bool clockwise){const auto start=points->back();double a0=std::atan2(start.yMm-cy,start.xMm-cx),a1=std::atan2(endY-cy,endX-cx);if(clockwise)while(a1>=a0)a1-=2*M_PI;else while(a1<=a0)a1+=2*M_PI;const double radius=std::hypot(start.xMm-cx,start.yMm-cy),sweep=a1-a0;const int count=curveSegments(radius,sweep);for(int i=1;i<=count;++i){const double a=a0+sweep*i/count;points->push_back({cx+radius*std::cos(a),cy+radius*std::sin(a)});}}

QPainterPath customSymbolPath(const QByteArray&data,const std::map<QString,QByteArray>&library,int depth){
    if(depth>8)return {};const double factor=unitFactor(data);std::map<int,Symbol>symbols;std::vector<QPainterPath>positive,negative;bool inSurface=false,surfaceNegative=false;std::vector<std::vector<domain::BoardPoint>>contours;std::vector<bool>holes;std::vector<domain::BoardPoint>*contour=nullptr;
    auto append=[&](QPainterPath path,bool neg){if(!path.isEmpty())(neg?negative:positive).push_back(std::move(path));};auto flushSurface=[&]{if(inSurface)append(surfacePath(contours,holes),surfaceNegative);inSurface=false;contour=nullptr;};
    for(const auto&raw:QString::fromUtf8(data).split(QRegularExpression("\\r?\\n"))){const auto text=raw.trimmed();auto definition=QRegularExpression("^\\$(\\d+)\\s+(\\S+)").match(text);if(definition.hasMatch()){auto symbol=standardSymbol(definition.captured(2),factor);if(symbol.shape.isEmpty()){const auto found=library.find(definition.captured(2).toLower());if(found!=library.end()){symbol.shape=customSymbolPath(found->second,library,depth+1);symbol.strokeWidth=std::min(symbol.shape.boundingRect().width(),symbol.shape.boundingRect().height());symbol.name=definition.captured(2);}}symbols[definition.captured(1).toInt()]=std::move(symbol);continue;}const auto f=text.section(';',0,0).split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);if(f.empty())continue;
        if(f[0]=="S"){flushSurface();inSurface=true;surfaceNegative=f.size()>1&&f[1].compare("N",Qt::CaseInsensitive)==0;contours.clear();holes.clear();continue;}if(inSurface&&f.size()>=3&&(f[0]=="OB"||f[0]=="OS")){if(f[0]=="OB"||!contour){contours.emplace_back();holes.push_back(f.size()>3&&f[3].compare("H",Qt::CaseInsensitive)==0);contour=&contours.back();}contour->push_back({f[1].toDouble()*factor,f[2].toDouble()*factor});continue;}if(inSurface&&f.size()>=6&&f[0]=="OC"&&contour&&!contour->empty()){addArc(contour,f[1].toDouble()*factor,f[2].toDouble()*factor,f[3].toDouble()*factor,f[4].toDouble()*factor,f[5].compare("Y",Qt::CaseInsensitive)==0);continue;}if(inSurface&&f[0]=="OE"){contour=nullptr;continue;}
        if(f[0]=="P"&&f.size()>=4){flushSurface();const auto found=symbols.find(f[3].toInt());if(found==symbols.end()||found->second.shape.isEmpty())continue;QTransform t;t.translate(f[1].toDouble()*factor,f[2].toDouble()*factor);if(f.size()>5)t.rotate(f[5].toDouble());if(f.size()>6&&(f[6].compare("Y",Qt::CaseInsensitive)==0||f[6]=="1"))t.scale(-1,1);append(t.map(found->second.shape),f.size()>4&&f[4].compare("N",Qt::CaseInsensitive)==0);continue;}
        if(f[0]=="L"&&f.size()>=6){flushSurface();const auto found=symbols.find(f[5].toInt());if(found==symbols.end()||found->second.strokeWidth<=0)continue;std::vector<domain::BoardPoint>center{{f[1].toDouble()*factor,f[2].toDouble()*factor},{f[3].toDouble()*factor,f[4].toDouble()*factor}};append(strokePath(center,found->second.strokeWidth),f.size()>6&&f[6].compare("N",Qt::CaseInsensitive)==0);}
    }
    flushSurface();
    return booleanPath(ClipType::Difference,unionBatches(std::move(positive)),unionBatches(std::move(negative)));
}

} // namespace

bool buildCopperGeometry(const QByteArray&data,const std::vector<std::vector<domain::BoardPoint>>&profileContours,domain::BoardLayer*layer,QStringList*warnings,const std::map<QString,QByteArray>&customSymbols,const std::function<bool()>&cancelled){
    if(data.isEmpty()||profileContours.empty())return true;const double factor=unitFactor(data);std::map<int,Symbol>symbols;std::vector<QPainterPath>positive,negative;std::map<QString,int>unsupportedNames;int unsupported=0;bool inSurface=false,surfaceNegative=false;std::vector<std::vector<domain::BoardPoint>>surfaceContours;std::vector<bool>surfaceHoles;std::vector<domain::BoardPoint>*surface=nullptr;
    auto append=[&](QPainterPath path,bool isNegative){if(!path.isEmpty())(isNegative?negative:positive).push_back(std::move(path));};auto flushSurface=[&]{if(inSurface)append(surfacePath(surfaceContours,surfaceHoles),surfaceNegative);inSurface=false;surface=nullptr;};
    auto flash=[&](int id,double x,double y,double rotation,bool mirror){const auto found=symbols.find(id);if(found==symbols.end()||found->second.shape.isEmpty())return QPainterPath{};QTransform t;t.translate(x,y);t.rotate(rotation);if(mirror)t.scale(-1,1);return t.map(found->second.shape);};
    for(const auto&raw:QString::fromUtf8(data).split(QRegularExpression("\\r?\\n"))){if(cancelled&&cancelled())return false;const auto text=raw.trimmed();auto match=QRegularExpression("^\\$(\\d+)\\s+(\\S+)").match(text);if(match.hasMatch()){auto symbol=standardSymbol(match.captured(2),factor);if(symbol.shape.isEmpty()){const auto custom=customSymbols.find(match.captured(2).toLower());if(custom!=customSymbols.end()){symbol.shape=customSymbolPath(custom->second,customSymbols,0);symbol.strokeWidth=std::min(symbol.shape.boundingRect().width(),symbol.shape.boundingRect().height());}if(symbol.shape.isEmpty())unsupportedNames[symbol.name]++;}symbols[match.captured(1).toInt()]=std::move(symbol);continue;}const auto f=text.section(';',0,0).split(QRegularExpression("\\s+"),Qt::SkipEmptyParts);if(f.empty())continue;
        if(f[0]=="S"){flushSurface();inSurface=true;surfaceNegative=f.size()>1&&f[1].compare("N",Qt::CaseInsensitive)==0;surfaceContours.clear();surfaceHoles.clear();continue;}
        if(inSurface&&f.size()>=3&&(f[0]=="OB"||f[0]=="OS")){if(f[0]=="OB"||!surface){surfaceContours.emplace_back();surfaceHoles.push_back(f.size()>3&&f[3].compare("H",Qt::CaseInsensitive)==0);surface=&surfaceContours.back();}surface->push_back({f[1].toDouble()*factor,f[2].toDouble()*factor});continue;}
        if(inSurface&&f.size()>=6&&f[0]=="OC"&&surface&&!surface->empty()){addArc(surface,f[1].toDouble()*factor,f[2].toDouble()*factor,f[3].toDouble()*factor,f[4].toDouble()*factor,f[5].compare("Y",Qt::CaseInsensitive)==0);continue;}
        if(inSurface&&f[0]=="OE"){surface=nullptr;continue;}
        if(f[0]=="P"&&f.size()>=4){flushSurface();const bool neg=f.size()>4&&f[4].compare("N",Qt::CaseInsensitive)==0;const auto path=flash(f[3].toInt(),f[1].toDouble()*factor,f[2].toDouble()*factor,f.size()>5?f[5].toDouble():0.0,f.size()>6&&(f[6].compare("Y",Qt::CaseInsensitive)==0||f[6]=="1"));if(path.isEmpty()){++unsupported;const auto it=symbols.find(f[3].toInt());if(it!=symbols.end())unsupportedNames[it->second.name]++;}else append(path,neg);continue;}
        if((f[0]=="L"&&f.size()>=6)||(f[0]=="A"&&f.size()>=8)){flushSurface();const bool line=f[0]=="L";const int symbolId=f[line?5:7].toInt(),polarityIndex=line?6:8;const auto it=symbols.find(symbolId);if(it==symbols.end()||it->second.strokeWidth<=0){++unsupported;if(it!=symbols.end())unsupportedNames[it->second.name]++;continue;}std::vector<domain::BoardPoint>center{{f[1].toDouble()*factor,f[2].toDouble()*factor}};if(line)center.push_back({f[3].toDouble()*factor,f[4].toDouble()*factor});else addArc(&center,f[3].toDouble()*factor,f[4].toDouble()*factor,f[5].toDouble()*factor,f[6].toDouble()*factor,f.size()>10&&f[10].compare("Y",Qt::CaseInsensitive)==0);append(strokePath(center,it->second.strokeWidth),f.size()>polarityIndex&&f[polarityIndex].compare("N",Qt::CaseInsensitive)==0);}
    }
    flushSurface();
    const auto profile=pathFromContours(profileContours);auto unitedPositive=unionBatches(std::move(positive),cancelled);if(cancelled&&cancelled())return false;QPainterPath copper=layer->negativePolarity?booleanPath(ClipType::Difference,profile,unitedPositive):std::move(unitedPositive);auto unitedNegative=unionBatches(std::move(negative),cancelled);if(cancelled&&cancelled())return false;copper=booleanPath(ClipType::Intersection,booleanPath(ClipType::Difference,copper,unitedNegative),profile);layer->copperContours.clear();for(const auto&polygon:copper.toSubpathPolygons()){std::vector<domain::BoardPoint>contour;for(const auto&point:polygon)contour.push_back({point.x(),point.y()});if(contour.size()>=3)layer->copperContours.push_back(std::move(contour));}layer->boardAreaMm2=pathArea(profile);layer->copperAreaMm2=pathArea(copper);layer->globalCopperFill=layer->boardAreaMm2>0?layer->copperAreaMm2/layer->boardAreaMm2:0;layer->copperAreaComplete=unsupported==0&&unsupportedNames.empty();const auto encoded=encodeCopperGeometry(layer->copperContours);layer->copperGeometryBlob=encoded.blob;layer->copperPointCount=encoded.pointCount;layer->copperContourCount=encoded.contourCount;layer->copperContours.clear();if(!layer->copperAreaComplete){QStringList names;for(const auto&[name,count]:unsupportedNames)if(!name.isEmpty())names<<QString("%1 (%2)").arg(name).arg(count);warnings->push_back(QString("%1 : symboles ou primitives cuivre non pris en charge ; taux incomplet%2").arg(QString::fromStdString(layer->name),names.isEmpty()?QString{}:QString(" — ")+names.join(", ")));}return true;
}

} // namespace pbt::persistence
