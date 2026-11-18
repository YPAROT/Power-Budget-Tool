// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once
#include "domain/model.h"
#include <QString>

namespace pbt::persistence {
struct CopperGeometryEncoding {
    std::vector<std::uint8_t> blob;
    std::uint64_t pointCount{};
    std::uint32_t contourCount{};
};
CopperGeometryEncoding encodeCopperGeometry(const std::vector<std::vector<domain::BoardPoint>>& contours);
bool decodeCopperGeometry(const std::vector<std::uint8_t>& blob,
                          std::vector<std::vector<domain::BoardPoint>>* contours,
                          QString* error = nullptr);
}
