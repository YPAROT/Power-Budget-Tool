// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once
#include "application/project_service.h"
#include <odbdesign/widgets/board_widget.h>
#include <QColor>
#include <QMainWindow>
#include <functional>
#include <map>
#include <memory>
#include <optional>

class QStackedWidget;
class QDoubleSpinBox;
template<class T> class QFutureWatcher;
namespace odbdesign { class Product; }
class QAction;class QComboBox;class QLabel;class QLineEdit;class QResizeEvent;class QSplitter;class QTableWidget;class QWidget;
namespace pbt::persistence { class ProjectArchives; }
namespace pbt::presentation {
class BoardViewWindow final : public QMainWindow {
public:
    BoardViewWindow(application::ProjectService&,std::function<void(domain::BlockId,std::string)> beginAssociation,std::function<void()> projectChanged,QWidget*parent=nullptr,
                    std::shared_ptr<const persistence::ProjectArchives> archives = {});
    void refresh(std::optional<domain::BlockId> preferred=std::nullopt,const QString&reference={});
    void openConfiguration();
    void fitBoard();
    std::optional<domain::BlockId> activeBlock()const{return activeBlock_;}
protected:void closeEvent(QCloseEvent*)override;void resizeEvent(QResizeEvent*)override;
private:
    void rebuild();void rebuildAnalysisSelector();void rebuildLayerSelector();void activateLayer(int);const domain::BoardLayer* activeLayer()const;void renderBoard();void rebuildTable();void selectReference(const QString&,bool fromTable=false);void dissociate(const QString&);void openLayers();void positionThermalLegend();
    void openColors();
    bool renderSdkBoard(const domain::BoardAttachment&, const domain::BoardLayer*, bool external,
                        const application::BoardThermalMap*, bool fit);
    void prepareCopperMeasurements(const QString&, const odbdesign::Product&, const std::string&);
    void showThermalStatus(const application::BoardThermalMap&);
    void applySdkSelection(bool center);
    void sdkSelectionChanged(const odbdesign::PlacementId&);
    void clearSelection();
    void applyComponentFilter();
    domain::BoardLayerPosition layerPosition(int index) const;
    void showAssociationMenu(const QString&, const QPoint& globalPosition);

    void showBoardMessage(const QString& message);

    QStackedWidget* boardViews_{};
    QLabel* boardMessage_{};
    odbdesign::BoardColors boardColors_;
    QAction* drillsAction_{};
    QDoubleSpinBox* drillDiameter_{};
    QAction* exportAction_{};
    odbdesign::BoardWidget* sdkBoard_{};
    std::shared_ptr<const persistence::ProjectArchives> archives_;
    using SourcePlacement = std::pair<QString, quint64>;
    std::map<QString, odbdesign::PlacementId> placements_;
    std::map<SourcePlacement, QString> projectsByPlacement_;
    QString loadedArchiveHash_;
    QString sdkError_;
    struct CopperMeasurement {
        QString layer;
        double boardArea{};
        double copperArea{};
        std::optional<double> fraction;
        QString diagnostic;
        bool hasAreas{};
    };
    QFutureWatcher<CopperMeasurement>* sdkCopperWatcher_{};
    std::pair<QString, std::string> sdkCopperKey_;
    QMap<QString, CopperMeasurement> sdkMeasurements_;
    std::filesystem::path sdkCopperDirectory_;
    std::optional<domain::BlockId> displayedBlock_;
    QString displayedBoardHash_;
    bool fitOnNextRender_{};
    bool physicalCopper_{true};
    bool thermalCopper_{};
    application::ProjectService&service_;std::function<void(domain::BlockId,std::string)>beginAssociation_;std::function<void()>projectChanged_;QComboBox*blockSelector_{};QComboBox*layerSelector_{};QComboBox*analysisSelector_{};QAction*previousLayerAction_{};QAction*nextLayerAction_{};QAction*physicalViewAction_{};QAction*thermalViewAction_{};QAction*showReferencesAction_{};QAction*showCopperDensityAction_{};QLineEdit*search_{};QLabel*renderStatus_{};QTableWidget*table_{};QSplitter*splitter_{};QWidget*thermalLegend_{};bool bottom_{};bool thermalView_{};bool synchronizing_{};std::optional<domain::BlockId>activeBlock_;std::optional<domain::ModeId>thermalMode_;QString selectedReference_;std::string activeLayerName_;
};
}
