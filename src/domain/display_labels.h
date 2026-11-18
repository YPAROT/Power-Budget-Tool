// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once

#include "domain/calculator.h"

#include <set>

namespace pbt::domain {

std::string entityDisplayName(const Project&, LimitEntity, const std::string& entityId);
std::string connectionDisplayName(const Project&, const ConnectionId&);
std::set<RailId> connectedRailGroup(const Project&, const RailId&);
std::optional<std::string> resolvedRailIdentity(const Project&, const RailId&);

}
