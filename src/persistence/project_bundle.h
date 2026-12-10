// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once

#include "persistence/json_project_store.h"

#include <QTemporaryDir>
#include <functional>

class QSaveFile;

namespace pbt::persistence {

class ProjectArchives final {
public:
    QString path(const QString& sha256) const;
    bool store(const QString& sha256, const QByteArray& bytes, QString* error);

private:
    QTemporaryDir directory_;
};

class ProjectBundle final {
public:
    static bool save(const domain::Project&, const ProjectArchives&, const QString& path, QString* error,
                     const std::function<bool(QSaveFile&)>& commit = {});
    static LoadResult load(const QString& path, ProjectArchives&);
    static QString autosavePath(const QString& path);
    static bool hasAutosave(const QString& path);
    static bool discardAutosave(const QString& path);
};

} // namespace pbt::persistence
