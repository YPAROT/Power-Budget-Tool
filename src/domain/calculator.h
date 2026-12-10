// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once
#include "domain/model.h"
namespace pbt::domain {
Project makeCalculationSnapshot(const Project&);

class Calculator{public:AnalysisResult calculate(const Project&,std::optional<ModeId> = std::nullopt,std::optional<ProfileId> = std::nullopt)const;std::vector<ScenarioResult> calculateScenarios(const Project&,std::optional<ProfileId> = std::nullopt)const;};
}
