#pragma once

#include "domain/calculator.h"

namespace pbt::domain {

std::string entityDisplayName(const Project&, LimitEntity, const std::string& entityId);
std::string connectionDisplayName(const Project&, const ConnectionId&);

}
