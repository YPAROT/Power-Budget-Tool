// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once

#include <optional>
#include <string_view>

namespace pbt::domain {

bool validateCustomLawExpression(std::string_view expression);
std::optional<double> evaluateCustomLaw(std::string_view expression,
                                        double outputPower);

} // namespace pbt::domain
