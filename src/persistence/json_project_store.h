#pragma once
#include "domain/model.h"
#include <QString>
namespace pbt::persistence {class JsonProjectStore{public:static bool save(const domain::Project&,const QString&,QString*error=nullptr);};}
