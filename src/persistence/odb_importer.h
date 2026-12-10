// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once
#include "domain/model.h"
#include <QByteArray>
#include <QMap>
#include <QString>
#include <QStringList>
#include <functional>

namespace pbt::persistence {
QString odbProjectReference(const QString& reference, QMap<QString, int>& placeholderCounters);
struct OdbImportResult { std::optional<domain::BoardAttachment> board; QString error; QStringList warnings; QByteArray archiveBytes; };
using OdbImportProgress = std::function<void(const QString& stage, int percent)>;
class OdbImporter final { public: static OdbImportResult readArchive(const QString& path, OdbImportProgress progress = {}); };
}
