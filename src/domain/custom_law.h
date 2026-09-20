#pragma once

#include <optional>
#include <string_view>

namespace pbt::domain {

bool validateCustomLawExpression(std::string_view expression);
std::optional<double> evaluateCustomLaw(std::string_view expression,
                                        double outputPower);

} // namespace pbt::domain
