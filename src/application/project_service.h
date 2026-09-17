#pragma once

#include "domain/calculator.h"

#include <functional>
#include <memory>

namespace pbt::application {

class Command {
public:
    virtual ~Command() = default;
    virtual domain::OperationResult apply(domain::Project&) = 0;
    virtual void undo(domain::Project&) = 0;
};

class ProjectService {
public:
    const domain::Project& project() const { return project_; }
    domain::Project& bootstrapProject() { return project_; }

    void replaceProject(domain::Project);
    domain::OperationResult mutate(const std::function<domain::OperationResult(domain::Project&)>&);
    domain::OperationResult addComponent(domain::Component, domain::Point position);
    domain::OperationResult addConnection(domain::Net, const domain::PortId& producer,
                                          const domain::PortId& consumer);
    domain::OperationResult deleteNet(const domain::NetId&);
    domain::OperationResult setConnectionWaypoints(const domain::NetId&, const domain::BranchId&,
                                                   std::vector<domain::Point>);
    domain::OperationResult dropConnection(const domain::PortId& start,
                                           std::optional<domain::PortId> target,
                                           domain::Point dropPosition);
    domain::OperationResult dropProducer(const domain::NetId&, std::optional<domain::PortId>, domain::Point);
    domain::OperationResult dropConsumer(const domain::NetId&, const domain::BranchId&,
                                         std::optional<domain::PortId>, domain::Point);
    domain::OperationResult updateComponent(domain::Component,
                                            std::optional<domain::ModeId> mode = std::nullopt,
                                            std::optional<bool> contextualEnabled = std::nullopt);
    domain::OperationResult createMode(domain::ModeId, std::string name,
                                       std::optional<domain::ModeId> sourceMode = std::nullopt);
    domain::OperationResult renameMode(const domain::ModeId&, std::string name);
    domain::OperationResult setComponentEnabled(const domain::ComponentId&, bool,
                                                std::optional<domain::ModeId> = std::nullopt);
    domain::OperationResult deleteMode(const domain::ModeId&, bool deleteReferencingScenarios = false);
    domain::OperationResult execute(std::unique_ptr<Command>);
    bool undo();
    bool redo();
    domain::AnalysisResult analyze(std::optional<domain::ModeId> = std::nullopt,
                                   std::optional<domain::ProfileId> = std::nullopt) const;

private:
    domain::Project project_;
    std::vector<std::unique_ptr<Command>> undo_;
    std::vector<std::unique_ptr<Command>> redo_;
};

} // namespace pbt::application
