// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once

#include <QString>
#include <variant>
#include <vector>

namespace pbt::persistence {

using XlsxCell = std::variant<QString, double>;
struct XlsxSheet { QString name; std::vector<std::vector<XlsxCell>> rows; };

class XlsxExporter {
public:
    static bool save(const QString& path, const std::vector<XlsxSheet>& sheets, QString* error = nullptr);
};

} // namespace pbt::persistence
