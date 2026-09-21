// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once
#include "domain/model.h"
#include <QString>
namespace pbt::persistence {struct LoadResult{std::optional<domain::Project> project;QString error;};class JsonProjectStore{public:static bool save(const domain::Project&,const QString&,QString*error=nullptr);static LoadResult load(const QString&);static QString autosavePath(const QString&);static bool saveAutosave(const domain::Project&,const QString&,QString*error=nullptr);static bool hasAutosave(const QString&);static bool discardAutosave(const QString&);};}
