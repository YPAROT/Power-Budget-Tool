// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once

#include "domain/calculator.h"

#include <functional>
#include <cstdint>
#include <memory>

namespace pbt::application {

struct BlockPromotionResult {
    domain::OperationResult operation;
    std::optional<domain::BlockId> blockId;
    std::vector<domain::BlockPortId> createdPorts;
};

struct BlockCreationResult {
    domain::OperationResult operation;
    std::optional<domain::BlockId> blockId;
    std::vector<domain::BlockPortId> createdPorts;
};

struct BoardComponentConfiguration {
    std::string reference;
    bool included{true};
    domain::PhysicalComponentCategory category{domain::PhysicalComponentCategory::Electrical};
};

struct BoardLayerStackupEdit {
    std::string layerName;
    std::optional<std::string> material;
    std::optional<double> thicknessMm;
};

struct BoardChangeResult {
    domain::OperationResult operation;
    std::vector<std::string> removedAssociations;
    std::vector<std::string> replacedAssociations;
    std::vector<std::string> addedReferences;
    std::vector<std::string> removedReferences;
    std::vector<std::string> modifiedReferences;
};

struct BoardAssociationPreview {
    domain::OperationResult operation;
    std::vector<std::string> replacedAssociations;
};

struct BoardAssociationTargetInfo {
    std::string type;
    std::string name;
    std::string path;
};

struct BoardThermalReference {
    std::string reference;
    domain::BoardAssociationTarget target;
    domain::PowerW dissipation;
    double areaMm2{};
    double densityWPerMm2{};
    bool fallbackArea{};
};

struct BoardThermalMap {
    domain::OperationResult operation;
    domain::AnalysisStatus analysisStatus{domain::AnalysisStatus::Valid};
    std::vector<domain::Diagnostic> analysisDiagnostics;
    domain::PowerW blockLoss;
    domain::PowerW associatedLoss;
    domain::PowerW residualLoss;
    double boardAreaMm2{};
    double residualDensityWPerMm2{};
    double maximumDensityWPerMm2{};
    std::vector<BoardThermalReference> references;
};

class Command {
public:
    virtual ~Command() = default;
    virtual domain::OperationResult apply(domain::Project&) = 0;
    virtual void undo(domain::Project&) = 0;
};

class ProjectService {
public:
    domain::OperationResult duplicateComponent(const domain::ComponentId&, domain::ComponentId* copy = nullptr,
                                                std::optional<domain::Point> position = std::nullopt);
    domain::OperationResult duplicateBlock(const domain::BlockId&, domain::BlockId* copy = nullptr);
    const domain::Project& project() const { return project_; }
    std::optional<domain::BlockId> schematicBlockForComponent(domain::ComponentId) const;
    domain::Project& bootstrapProject() { return project_; }

    void replaceProject(domain::Project, bool modified = false);
    bool isModified() const { return modified_; }
    std::uint64_t changeSerial() const { return changeSerial_; }
    void markSaved() { modified_ = false; }
    domain::OperationResult mutate(const std::function<domain::OperationResult(domain::Project&)>&);
    domain::OperationResult addComponent(domain::Component, domain::Point position,
                                         std::optional<domain::BlockId> block = std::nullopt);
    domain::OperationResult deleteComponent(const domain::ComponentId&);
    domain::OperationResult addConnection(domain::Net, const domain::PortId& producer,
                                          const domain::PortId& consumer);
    domain::OperationResult deleteNet(const domain::NetId&);
    domain::OperationResult renameRail(const domain::RailId&, std::string label);
    domain::OperationResult setRailLabelVisible(const domain::RailId&, bool);
    domain::OperationResult setRailLabelPosition(const domain::RailId&, domain::Point);
    domain::OperationResult connectViaRailReference(const domain::RailId&, const domain::PortId&, domain::Point);
    domain::OperationResult setRailReferencePosition(const domain::ConnectionId&, int endpoint,
                                                   std::optional<domain::Point>);
    domain::OperationResult setConnectionWaypoints(const domain::ConnectionId&, std::vector<domain::Point>);
    domain::OperationResult dropConnection(const domain::PortId& start,
                                           std::optional<domain::PortId> target,
                                           domain::Point dropPosition);
    domain::OperationResult dropEndpoint(const domain::ConnectionId&, int endpoint,
                                         std::optional<domain::PortId>, domain::Point);
    domain::OperationResult deleteConnection(const domain::ConnectionId&);
    domain::OperationResult updateComponent(domain::Component,
                                            std::optional<domain::ModeId> mode = std::nullopt,
                                            std::optional<bool> contextualEnabled = std::nullopt);
    domain::OperationResult createMode(domain::ModeId, std::string name,
                                       std::optional<domain::ModeId> sourceMode = std::nullopt);
    // These copy commands preserve the destination identity and are each undoable.
    domain::OperationResult loadModeIntoCurrentState(const domain::ModeId&);
    domain::OperationResult saveCurrentStateIntoMode(const domain::ModeId&);
    std::vector<domain::ScenarioId> scenariosUsingMode(const domain::ModeId&) const;
    domain::OperationResult renameMode(const domain::ModeId&, std::string name);
    domain::OperationResult setComponentEnabled(const domain::ComponentId&, bool,
                                                std::optional<domain::ModeId> = std::nullopt);
    domain::OperationResult deleteMode(const domain::ModeId&, bool deleteReferencingScenarios = false);
    domain::OperationResult createScenario(domain::ScenarioId, std::string name, double marginFactor = 1.0);
    domain::OperationResult renameScenario(const domain::ScenarioId&, std::string name);
    domain::OperationResult setScenarioMargin(const domain::ScenarioId&, double);
    domain::OperationResult addScenarioSegment(const domain::ScenarioId&, domain::ModeId, domain::DurationS,
                                               std::optional<std::size_t> index = std::nullopt);
    domain::OperationResult updateScenarioSegment(const domain::ScenarioId&, std::size_t,
                                                  domain::ModeId, domain::DurationS);
    domain::OperationResult moveScenarioSegment(const domain::ScenarioId&, std::size_t, std::size_t);
    domain::OperationResult removeScenarioSegment(const domain::ScenarioId&, std::size_t);
    domain::OperationResult createScenarioRepeatBlock(const domain::ScenarioId&, std::size_t first,
                                                      std::size_t count, std::size_t repetitions);
    domain::OperationResult setScenarioRepeatCount(const domain::ScenarioId&, std::size_t index,
                                                   std::size_t repetitions);
    domain::OperationResult dissolveScenarioRepeatBlock(const domain::ScenarioId&, std::size_t index);
    domain::OperationResult deleteScenario(const domain::ScenarioId&);
    domain::OperationResult setPowerEntityStyle(const domain::ScenarioId&,
                                                domain::PowerEntityKey,
                                                domain::PowerEntityStyle);
    domain::OperationResult setPowerMetricVisible(const domain::ScenarioId&,
                                                  domain::PowerSeriesMetric, bool);
    domain::OperationResult createProfile(domain::ProfileId, std::string name);
    domain::OperationResult updateProfile(domain::AnalysisProfile);
    domain::OperationResult deleteProfile(const domain::ProfileId&);
    domain::OperationResult createSnapshot(domain::SnapshotId, std::string name,
                                           std::string timestamp, std::string comment,
                                           std::optional<domain::ProfileId> = std::nullopt);
    domain::OperationResult deleteSnapshot(const domain::SnapshotId&);
    domain::OperationResult createContainer(domain::Container,
                                            std::vector<domain::ContainerId> childContainers = {},
                                            double extraMargin = 0.0,
                                            std::optional<domain::BlockId> owner = std::nullopt);
    domain::OperationResult updateContainer(domain::Container, double extraMargin);
    domain::OperationResult deleteContainer(const domain::ContainerId&);
    domain::OperationResult setContainerEnabled(const domain::ContainerId&, bool,
                                                std::optional<domain::ModeId> = std::nullopt);
    domain::OperationResult toggleBlockEnabled(const domain::BlockId&,
                                               std::optional<domain::ModeId> = std::nullopt);
    domain::OperationResult createBlock(domain::HierarchicalBlock,
                                        std::optional<domain::Point> position = std::nullopt);
    BlockCreationResult createBlockFromSelection(
        std::string name, std::optional<domain::BlockId> parent,
        std::vector<domain::ComponentId> components,
        std::vector<domain::ContainerId> containers,
        std::vector<domain::BlockId> childBlocks);
    domain::OperationResult updateBlock(domain::HierarchicalBlock);
    enum class BlockDeletion { MoveContentsUp, DeleteContents };
    domain::OperationResult deleteBlock(const domain::BlockId&,
                                        BlockDeletion = BlockDeletion::MoveContentsUp);
    domain::OperationResult setBlockBoard(const domain::BlockId&, std::optional<domain::BoardAttachment>);
    BoardChangeResult replaceBlockBoard(const domain::BlockId&, domain::BoardAttachment);
    BoardChangeResult configureBlockBoard(const domain::BlockId&,
                                          const std::vector<BoardComponentConfiguration>&);
    domain::OperationResult updateBoardStackup(const domain::BlockId&, std::string variantId,
                                               const std::vector<BoardLayerStackupEdit>&);
    BoardAssociationPreview previewBoardAssociation(const domain::BlockId&, const std::string&,
                                                     const domain::BoardAssociationTarget&) const;
    BoardChangeResult associateBoardTarget(const domain::BlockId&, const std::string&,
                                           const domain::BoardAssociationTarget&, bool replaceConflicts);
    BoardChangeResult dissociateBoardComponent(const domain::BlockId&, const std::string&);
    bool isBoardAssociationCandidate(const domain::BlockId&,
                                     const domain::BoardAssociationTarget&) const;
    std::optional<BoardAssociationTargetInfo> describeBoardAssociationTarget(
        const domain::BoardAssociationTarget&) const;
    domain::PowerW boardAssociationLoss(const domain::BoardAssociationTarget&,
                                        const domain::AnalysisResult&) const;
    BoardThermalMap computeBoardThermalMap(
        const domain::BlockId&,
        std::optional<domain::ModeId> mode = std::nullopt) const;
    BlockPromotionResult promoteContainerToBlock(const domain::ContainerId&,
                                                  std::optional<domain::BlockId> parent = std::nullopt);
    domain::OperationResult addBlockPort(const domain::BlockId&, const domain::RailId&,
                                         domain::PortDirection, std::string name);
    domain::OperationResult setBlockPortNoConnect(const domain::BlockId&, const domain::BlockPortId&, bool internal, bool marked);
    domain::OperationResult updateBlockPort(const domain::BlockId&, domain::BlockPort);
    domain::OperationResult moveBlockPort(const domain::BlockId&, const domain::BlockPortId&, bool up);
    domain::OperationResult setBlockPortPosition(const domain::BlockId&, const domain::BlockPortId&, domain::Point);
    domain::OperationResult deleteBlockPort(const domain::BlockId&, const domain::BlockPortId&);
    domain::OperationResult synchronizeBlockPorts(const domain::BlockId&, bool removeUnused);
    domain::OperationResult connectToBlockPort(const domain::BlockId&,
                                                const domain::BlockPortId&,
                                                const domain::PortId& externalPort);
    domain::OperationResult connectInternalBlockPort(const domain::BlockId&,
                                                      const domain::BlockPortId&,
                                                      const domain::PortId& internalPort);
    domain::OperationResult connectBlockPortToRail(const domain::BlockId&,
                                                    const domain::BlockPortId&,
                                                    const domain::RailId&);
    domain::OperationResult dropBlockPortConnection(const domain::BlockId&,
                                                     const domain::BlockPortId&,
                                                     domain::Point position);
    domain::OperationResult connectBlockPorts(const domain::BlockId&,
                                               const domain::BlockPortId&,
                                               const domain::BlockId&,
                                               const domain::BlockPortId&);
    domain::OperationResult connectConnectionEndpointToBlockPort(const domain::ConnectionId&,int,
                                                                  const domain::BlockId&,
                                                                  const domain::BlockPortId&);
    domain::OperationResult execute(std::unique_ptr<Command>);
    bool undo();
    bool redo();
    domain::AnalysisResult analyze(std::optional<domain::ModeId> = std::nullopt,
                                   std::optional<domain::ProfileId> = std::nullopt) const;

private:
    domain::Project project_;
    std::vector<std::unique_ptr<Command>> undo_;
    std::vector<std::unique_ptr<Command>> redo_;
    bool modified_{};
    std::uint64_t changeSerial_{};
};

} // namespace pbt::application
