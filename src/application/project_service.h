#pragma once
#include "domain/calculator.h"
#include <functional>
#include <memory>
namespace pbt::application {class Command{public:virtual~Command()=default;virtual domain::OperationResult apply(domain::Project&)=0;virtual void undo(domain::Project&)=0;};class ProjectService{domain::Project project_;std::vector<std::unique_ptr<Command>>undo_,redo_;public:domain::Project const&project()const{return project_;}domain::Project& bootstrapProject(){return project_;}void replaceProject(domain::Project);domain::OperationResult mutate(const std::function<domain::OperationResult(domain::Project&)>&);domain::OperationResult updateComponent(domain::Component);domain::OperationResult execute(std::unique_ptr<Command>);bool undo();bool redo();domain::AnalysisResult analyze(std::optional<domain::ModeId> = std::nullopt,std::optional<domain::ProfileId> = std::nullopt)const;};}
