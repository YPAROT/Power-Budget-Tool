// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once
#include "domain/model.h"
#include <QByteArray>
#include <QString>

namespace pbt::persistence {
struct LoadResult {
    std::optional<domain::Project> project;
    QString error;
    std::size_t removedOrphanConnections{};
};

class JsonProjectStore {
public:
    static QByteArray encode(const domain::Project&);
    static LoadResult decode(const QByteArray&);
};
} // namespace pbt::persistence
