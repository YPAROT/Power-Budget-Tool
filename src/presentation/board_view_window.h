// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once
#include "application/project_service.h"
#include <QMainWindow>
#include <functional>
#include <optional>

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
    void rebuild();void rebuildAnalysisSelector();void renderBoard(bool preserveViewport=false);void rebuildTable();void selectReference(const QString&,bool fromTable=false);void showContextMenu(const QPoint&,bool table);void dissociate(const QString&);void applySearch();void updateSelectionAppearance();void positionThermalLegend();QString logicalPath(const domain::ComponentId&)const;
    application::ProjectService&service_;std::function<void(domain::BlockId,std::string)>beginAssociation_;std::function<void()>projectChanged_;QComboBox*blockSelector_{};QComboBox*analysisSelector_{};QAction*topAction_{};QAction*bottomAction_{};QAction*physicalViewAction_{};QAction*thermalViewAction_{};QAction*showOutlinesAction_{};QAction*showPadsAction_{};QAction*showReferencesAction_{};QAction*showTracksAction_{};QLineEdit*search_{};QLabel*renderStatus_{};QGraphicsScene*scene_{};NavigableGraphicsView*view_{};QTableWidget*table_{};QSplitter*splitter_{};QWidget*thermalLegend_{};bool bottom_{};bool thermalView_{};bool synchronizing_{};std::optional<domain::BlockId>activeBlock_;std::optional<domain::ModeId>thermalMode_;QString selectedReference_;
};
}
