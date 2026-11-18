// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once
#include "application/project_service.h"
#include <QColor>
#include <QMainWindow>
#include <QPainterPath>
#include <functional>
#include <map>
#include <optional>
#include <set>

class QAction;class QComboBox;class QGraphicsScene;class QLabel;class QLineEdit;class QResizeEvent;class QSplitter;class QTableWidget;class QWidget;
namespace pbt::presentation {
class NavigableGraphicsView;
class BoardViewWindow final : public QMainWindow {
public:
    BoardViewWindow(application::ProjectService&,std::function<void(domain::BlockId,std::string)> beginAssociation,std::function<void()> projectChanged,QWidget*parent=nullptr);
    void refresh(std::optional<domain::BlockId> preferred=std::nullopt,const QString&reference={});
    void openConfiguration();
    std::optional<domain::BlockId> activeBlock()const{return activeBlock_;}
protected:void closeEvent(QCloseEvent*)override;void resizeEvent(QResizeEvent*)override;
private:
    struct LayerVisual{bool visible{true};QColor color;int opacity{45};};
    struct CopperCacheEntry{QPainterPath path;std::size_t bytes{};std::uint64_t access{};};
    struct CopperBuildResult{std::string key;QPainterPath path;std::size_t bytes{};QString error;};
    void rebuild();void rebuildAnalysisSelector();void rebuildLayerSelector();void rebuildLayerVisuals();void activateLayer(int);const domain::BoardLayer* activeLayer()const;QPainterPath copperPath(const domain::BoardLayer&);void trimCopperCache();void renderBoard(bool preserveViewport=false);void rebuildTable();void selectReference(const QString&,bool fromTable=false);void showContextMenu(const QPoint&,bool table);void dissociate(const QString&);void openLayers();void applySearch();void updateSelectionAppearance();void positionThermalLegend();QString logicalPath(const domain::ComponentId&)const;
    application::ProjectService&service_;std::function<void(domain::BlockId,std::string)>beginAssociation_;std::function<void()>projectChanged_;QComboBox*blockSelector_{};QComboBox*layerSelector_{};QComboBox*analysisSelector_{};QAction*previousLayerAction_{};QAction*nextLayerAction_{};QAction*topAction_{};QAction*bottomAction_{};QAction*physicalViewAction_{};QAction*thermalViewAction_{};QAction*showOutlinesAction_{};QAction*showReferencesAction_{};QAction*showTracksAction_{};QAction*showCopperDensityAction_{};QLineEdit*search_{};QLabel*renderStatus_{};QGraphicsScene*scene_{};NavigableGraphicsView*view_{};QTableWidget*table_{};QSplitter*splitter_{};QWidget*thermalLegend_{};bool bottom_{};bool thermalView_{};bool synchronizing_{};std::optional<domain::BlockId>activeBlock_;std::optional<domain::ModeId>thermalMode_;QString selectedReference_;std::string activeLayerName_;std::map<std::string,LayerVisual>layerVisuals_;std::map<std::string,CopperCacheEntry>copperCache_;std::set<std::string>pendingCopper_;std::size_t copperCacheBytes_{};std::uint64_t copperCacheClock_{};
};
}
