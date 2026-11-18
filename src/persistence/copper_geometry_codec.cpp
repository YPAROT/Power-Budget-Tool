// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "persistence/copper_geometry_codec.h"
#include <QByteArray>
#include <cmath>
#include <limits>

namespace pbt::persistence {
namespace {
constexpr double scale = 1000.0; // integer micrometres
constexpr std::uint64_t maxContours = 10'000'000;
constexpr std::uint64_t maxPoints = 200'000'000;
void varuint(QByteArray& out, std::uint64_t value) {
    while (value >= 0x80) { out.append(char((value & 0x7f) | 0x80)); value >>= 7; }
    out.append(char(value));
}
void sint(QByteArray& out, std::int64_t value) {
    varuint(out, (std::uint64_t(value) << 1) ^ std::uint64_t(value >> 63));
}
bool readVar(const QByteArray& data, qsizetype& offset, std::uint64_t* value) {
    *value = 0;
    for (unsigned shift = 0; shift < 64 && offset < data.size(); shift += 7) {
        const auto byte = std::uint8_t(data.at(offset++));
        *value |= std::uint64_t(byte & 0x7f) << shift;
        if (!(byte & 0x80)) return true;
    }
    return false;
}
bool readSint(const QByteArray& data, qsizetype& offset, std::int64_t* value) {
    std::uint64_t encoded{};
    if (!readVar(data, offset, &encoded)) return false;
    *value = std::int64_t((encoded >> 1) ^ std::uint64_t(-std::int64_t(encoded & 1)));
    return true;
}
}

CopperGeometryEncoding encodeCopperGeometry(const std::vector<std::vector<domain::BoardPoint>>& contours) {
    QByteArray raw("PBC1", 4);
    varuint(raw, contours.size());
    CopperGeometryEncoding result;
    result.contourCount = std::uint32_t(std::min<std::size_t>(contours.size(), std::numeric_limits<std::uint32_t>::max()));
    for (const auto& contour : contours) {
        varuint(raw, contour.size());
        result.pointCount += contour.size();
        std::int64_t previousX{}, previousY{};
        for (const auto& point : contour) {
            const auto x = std::int64_t(std::llround(point.xMm * scale));
            const auto y = std::int64_t(std::llround(point.yMm * scale));
            sint(raw, x - previousX); sint(raw, y - previousY);
            previousX = x; previousY = y;
        }
    }
    const auto compressed = qCompress(raw, 6);
    result.blob.assign(reinterpret_cast<const std::uint8_t*>(compressed.constData()),
                       reinterpret_cast<const std::uint8_t*>(compressed.constData() + compressed.size()));
    return result;
}

bool decodeCopperGeometry(const std::vector<std::uint8_t>& blob,
                          std::vector<std::vector<domain::BoardPoint>>* contours,
                          QString* error) {
    contours->clear();
    if (blob.empty()) return true;
    const QByteArray compressed(reinterpret_cast<const char*>(blob.data()), qsizetype(blob.size()));
    const auto raw = qUncompress(compressed);
    if (raw.size() < 4 || raw.first(4) != "PBC1") { if (error) *error = "Géométrie cuivre compressée invalide"; return false; }
    qsizetype offset = 4;
    std::uint64_t contourCount{};
    if (!readVar(raw, offset, &contourCount) || contourCount > maxContours) { if (error) *error = "Nombre de contours cuivre invalide"; return false; }
    contours->reserve(std::size_t(contourCount));
    std::uint64_t total{};
    for (std::uint64_t c = 0; c < contourCount; ++c) {
        std::uint64_t count{};
        if (!readVar(raw, offset, &count) || count > maxPoints || total + count > maxPoints) { if (error) *error = "Nombre de points cuivre invalide"; return false; }
        total += count;
        std::vector<domain::BoardPoint> contour;
        contour.reserve(std::size_t(count));
        std::int64_t x{}, y{};
        for (std::uint64_t i = 0; i < count; ++i) {
            std::int64_t dx{}, dy{};
            if (!readSint(raw, offset, &dx) || !readSint(raw, offset, &dy)) { if (error) *error = "Blob cuivre tronqué"; return false; }
            x += dx; y += dy;
            contour.push_back({double(x) / scale, double(y) / scale});
        }
        contours->push_back(std::move(contour));
    }
    if (offset != raw.size()) { if (error) *error = "Données supplémentaires dans le blob cuivre"; return false; }
    return true;
}
}
