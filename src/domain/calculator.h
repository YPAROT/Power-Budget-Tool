#pragma once
#include "domain/model.h"
namespace pbt::domain {class Calculator{public:AnalysisResult calculate(const Project&,std::optional<ModeId> = std::nullopt,std::optional<ProfileId> = std::nullopt)const;std::vector<ScenarioResult> calculateScenarios(const Project&,std::optional<ProfileId> = std::nullopt)const;};}
