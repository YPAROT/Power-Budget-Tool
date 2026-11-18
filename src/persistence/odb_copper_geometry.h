// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once

#include "domain/model.h"
#include <QByteArray>
#include <QStringList>
#include <functional>
#include <map>

namespace pbt::persistence {
bool buildCopperGeometry(const QByteArray& data,
                         const std::vector<std::vector<domain::BoardPoint>>& profileContours,
                         domain::BoardLayer* layer,
                         QStringList* warnings,
                         const std::map<QString,QByteArray>& customSymbols = {},
                         const std::function<bool()>& cancelled = {});
}
