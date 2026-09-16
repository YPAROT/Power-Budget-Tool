#include "persistence/json_project_store.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
namespace pbt::persistence {bool JsonProjectStore::save(const domain::Project&p,const QString&path,QString*e){QJsonObject root{{"formatVersion",QJsonObject{{"major",1},{"minor",0}}},{"name",QString::fromStdString(p.name)}};QJsonArray cs;for(auto&[id,c]:p.schematic.components())cs.append(QJsonObject{{"id",QString::fromStdString(id.value())},{"name",QString::fromStdString(c.name)},{"enabled",c.enabled}});root["schematic"]=QJsonObject{{"components",cs}};root["modes"]=QJsonArray{};root["scenarios"]=QJsonArray{};root["profiles"]=QJsonArray{};root["snapshots"]=QJsonArray{};QSaveFile f(path);if(!f.open(QIODevice::WriteOnly)){if(e)*e=f.errorString();return false;}if(f.write(QJsonDocument(root).toJson())<0||!f.commit()){if(e)*e=f.errorString();return false;}return true;}}
