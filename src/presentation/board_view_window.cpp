// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "presentation/board_view_window.h"
#include "persistence/project_bundle.h"
#include "persistence/odb_importer.h"
#include <odbdesign/product.h>
#include <odbdesign/copper_cache.h>
#include <odbdesign/widgets/board_widget.h>
#include <odbdesign/widgets/stackup_widget.h>
#include <QActionGroup>
#include <QFileDialog>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QCheckBox>
#include <QCloseEvent>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QFutureWatcher>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QSettings>
#include <QSplitter>
#include <QSpinBox>
#include <QStatusBar>
#include <QTableWidget>
#include <QToolBar>
#include <QToolButton>
#include <QWidgetAction>
#include <QVBoxLayout>
#include <QtConcurrent>
#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <type_traits>
#include <utility>

namespace pbt::presentation {namespace {using namespace domain;
QString categoryName(PhysicalComponentCategory value){switch(value){case PhysicalComponentCategory::Electrical:return"Électrique";case PhysicalComponentCategory::Mechanical:return"Mécanique";case PhysicalComponentCategory::Fiducial:return"Mire";case PhysicalComponentCategory::Marking:return"Marquage";case PhysicalComponentCategory::Drawing:return"Dessin";case PhysicalComponentCategory::Other:return"Autre";}return"Autre";}
QString layerTypeName(BoardLayerType value){switch(value){case BoardLayerType::Signal:return"Signal";case BoardLayerType::PowerGround:return"Plan alimentation/masse";case BoardLayerType::Mixed:return"Mixte";case BoardLayerType::Dielectric:return"Diélectrique";case BoardLayerType::Other:return"Autre";}return"Autre";}
QString layerPositionName(BoardLayerPosition value){switch(value){case BoardLayerPosition::Top:return"TOP";case BoardLayerPosition::Internal:return"INTERNE";case BoardLayerPosition::Bottom:return"BOTTOM";case BoardLayerPosition::NotApplicable:return"—";}return"—";}
QString layerLabel(const BoardLayer&layer){return layer.copperIndex>0?QString("Couche %1 — %2").arg(layer.copperIndex).arg(QString::fromStdString(layer.name)):QString::fromStdString(layer.name);}
QString sideName(const std::string&side){return QString::fromStdString(side).startsWith("BOT",Qt::CaseInsensitive)?"Bottom":"Top";}
const PhysicalComponent* physical(const BoardAttachment&board,const QString&reference){const auto found=std::ranges::find_if(board.components,[&](const auto&c){return QString::fromStdString(c.reference).compare(reference,Qt::CaseInsensitive)==0;});return found==board.components.end()?nullptr:&*found;}
const BoardDissipationAssociation* associationForReference(const BoardAttachment&board,const QString&reference){const auto found=std::ranges::find_if(board.associations,[&](const auto&association){return QString::fromStdString(association.reference).compare(reference,Qt::CaseInsensitive)==0;});return found==board.associations.end()?nullptr:&*found;}
QString blockPath(const Project&project,BlockId id){QStringList parts;while(project.blocks.contains(id)){const auto&block=project.blocks.at(id);parts.prepend(QString::fromStdString(block.name));if(!block.parent)break;id=*block.parent;}return parts.join(" / ");}
QString containerPath(const Project&project,ContainerId id){if(!project.schematic.containers().contains(id))return QString::fromStdString(id.value());QStringList parts;auto current=id;while(project.schematic.containers().contains(current)){const auto&container=project.schematic.containers().at(current);parts.prepend(QString::fromStdString(container.name));if(!container.parent)break;current=*container.parent;}for(const auto&[blockId,block]:project.blocks)if(std::ranges::find(block.containers,current)!=block.containers.end()){parts.prepend(blockPath(project,blockId));break;}return parts.join(" / ");}
QString mappingName(const Project&project,const BoardAttachment&board,const QString&reference){const auto*association=associationForReference(board,reference);if(!association)return{};return std::visit([&](const auto&id){using T=std::decay_t<decltype(id)>;QString type,name,path;if constexpr(std::is_same_v<T,ComponentId>){type="Composant";const auto found=project.schematic.components().find(id);name=found==project.schematic.components().end()?QString::fromStdString(id.value()):QString::fromStdString(found->second.name);path=name;for(const auto&[containerId,container]:project.schematic.containers())if(std::ranges::find(container.components,id)!=container.components.end()){path=containerPath(project,containerId)+" / "+name;break;}if(path==name)for(const auto&[blockId,block]:project.blocks)if(std::ranges::find(block.components,id)!=block.components.end()){path=blockPath(project,blockId)+" / "+name;break;}}else if constexpr(std::is_same_v<T,ContainerId>){type="Conteneur";const auto found=project.schematic.containers().find(id);name=found==project.schematic.containers().end()?QString::fromStdString(id.value()):QString::fromStdString(found->second.name);path=containerPath(project,id);}else{type="Bloc";const auto found=project.blocks.find(id);name=found==project.blocks.end()?QString::fromStdString(id.value()):QString::fromStdString(found->second.name);path=blockPath(project,id);}return QString("%1 · %2 — %3").arg(type,name,path);},association->target);}
const std::array thermalStops{
    QColor("#3565f2"), QColor("#22b8e6"), QColor("#31c96b"), QColor("#ffd43b"), QColor("#ef2b2d"),
};
const QColor physicalComponentColor = QColor::fromRgbF(0.5, 0.5, 0.5, 0.7);

QColor thermalColor(double density, double maximum)
{
    const double ratio = maximum > 0 && std::isfinite(density)
        ? std::clamp(density / maximum, 0.0, 1.0) : 0.0;
    const double scaled = ratio * (thermalStops.size() - 1);
    const auto index = std::min(static_cast<std::size_t>(scaled), thermalStops.size() - 2);
    const auto& low = thermalStops[index];
    const auto& high = thermalStops[index + 1];
    const double fraction = scaled - index;
    return QColor::fromRgbF(std::lerp(low.redF(), high.redF(), fraction),
                            std::lerp(low.greenF(), high.greenF(), fraction),
                            std::lerp(low.blueF(), high.blueF(), fraction));
}
struct PaletteField {
    const char* label;
    const char* key;
    QColor odbdesign::BoardColors::* value;
};

constexpr std::array paletteFields{
    PaletteField{"Fond et perçages", "background", &odbdesign::BoardColors::background},
    PaletteField{"Substrat physique", "substrate", &odbdesign::BoardColors::substrate},
    PaletteField{"Cuivre", "copper", &odbdesign::BoardColors::copper},
    PaletteField{"Sélection", "selection", &odbdesign::BoardColors::componentSelection},
};

odbdesign::BoardColors defaultPalette()
{
    odbdesign::BoardColors colors;
    colors.copper = QColor("#d99b00");
    colors.componentSelection = QColor("#00c878");
    return colors;
}

void exportOdbView(QWidget& parent, const QString& title, const QString& baseName, auto& widget)
{
    const QString png = "PNG (*.png)";
    const QString jpg = "JPEG (*.jpg *.jpeg)";
    const QString svg = "SVG (*.svg)";
    QFileDialog dialog(&parent, title);
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setNameFilters({png, jpg, svg});
    dialog.setDefaultSuffix("png");
    dialog.selectFile(baseName);
    QObject::connect(&dialog, &QFileDialog::filterSelected, &dialog, [&](const QString& filter) {
        dialog.setDefaultSuffix(filter == svg ? "svg" : filter == jpg ? "jpg" : "png");
    });
    if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty()) return;
    const auto path = dialog.selectedFiles().front();
    QString error;
    if (!widget.exportView(path, &error))
        QMessageBox::warning(&parent, title, error);
}

QString thermalNumber(double value){return QString::number(value,'g',5);}

QString thermalComponentDetails(const application::ProjectService& service,
                                const application::BoardThermalReference* reference)
{
    if (!reference)
        return QStringLiteral("Non associé\nLa dissipation logique éventuelle est incluse dans le résiduel homogène de la carte.");
    const auto target = service.describeBoardAssociationTarget(reference->target);
    return QString("Cible : %1\nPuissance : %2 W\nSurface : %3 mm²%4\nDensité : %5 mW/mm²")
        .arg(target ? QString::fromStdString(target->type + " · " + target->path) : QStringLiteral("?"),
             thermalNumber(reference->dissipation.value), thermalNumber(reference->areaMm2),
             reference->fallbackArea ? QStringLiteral(" (secours)") : QString{},
             thermalNumber(reference->densityWPerMm2 * 1000.0));
}

class ThermalLegendWidget final : public QWidget {
public:
    explicit ThermalLegendWidget(QWidget* parent) : QWidget(parent)
    {
        setObjectName("odbThermalLegend");
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setMaximum(0);
    }

    void setMaximum(double value)
    {
        maximum_ = value;
        const QString title = "Densité de dissipation";
        const QString unit = "mW/mm²";
        const QFontMetrics metrics(font());
        int contentWidth = std::max(metrics.horizontalAdvance(title), metrics.horizontalAdvance(unit));
        contentWidth = std::max(contentWidth, 32 + metrics.horizontalAdvance("Non associé"));
        if (maximum_ > 0) {
            for (std::size_t i = 0; i < thermalStops.size(); ++i)
                contentWidth = std::max(contentWidth, 32 + metrics.horizontalAdvance(tickLabel(i)));
            setAccessibleName(QString("%1 de 0 à %2 %3. Gris : non associé.")
                .arg(title, tickLabel(thermalStops.size() - 1), unit));
        } else {
            contentWidth = std::max(contentWidth, 32 + metrics.horizontalAdvance("0 mW/mm²"));
            setAccessibleName("Densité de dissipation de 0 mW/mm². Gris : non associé.");
        }
        setFixedSize(contentWidth + 24, maximum_ > 0 ? 168 + 4 * metrics.height() : 24 + 3 * metrics.height());
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QColor(40, 45, 50, 170));
        painter.setBrush(QColor(255, 255, 255, 238));
        painter.drawRoundedRect(rect().adjusted(1, 1, -1, -1), 6, 6);
        painter.setPen(QColor(25, 30, 35));
        constexpr int margin = 12;
        const int row = painter.fontMetrics().height();
        const int contentWidth = width() - 2 * margin;
        painter.drawText(QRect(margin, margin, contentWidth, row), Qt::AlignCenter, "Densité de dissipation");
        const auto swatch = [&](int top, const QColor& color, const QString& text) {
            painter.fillRect(QRect(margin, top + 2, 20, row - 4), color);
            painter.drawText(QRect(margin + 32, top, contentWidth - 32, row), Qt::AlignVCenter, text);
        };
        if (maximum_ > 0) {
            painter.drawText(QRect(margin, margin + row, contentWidth, row), Qt::AlignCenter, "mW/mm²");
            const QRectF bar(margin, margin + 2.5 * row, 20, 144);
            QLinearGradient gradient(bar.bottomLeft(), bar.topLeft());
            for (std::size_t i = 0; i < thermalStops.size(); ++i) {
                const double ratio = double(i) / (thermalStops.size() - 1);
                gradient.setColorAt(ratio, thermalStops[i]);
                const double y = bar.bottom() - ratio * bar.height();
                painter.drawLine(QPointF(bar.right(), y), QPointF(bar.right() + 5, y));
                painter.drawText(QRectF(margin + 32, y - row / 2.0, contentWidth - 32, row),
                                 Qt::AlignVCenter, tickLabel(i));
            }
            painter.fillRect(bar, gradient);
            swatch(height() - margin - row, physicalComponentColor, "Non associé");
        } else {
            swatch(margin + row, thermalStops.front(), "0 mW/mm²");
            swatch(margin + 2 * row, physicalComponentColor, "Non associé");
        }
    }

private:
    QString tickLabel(std::size_t index) const
    {
        return thermalNumber(maximum_ * 1000.0 * index / (thermalStops.size() - 1));
    }

    double maximum_{};
};
}

BoardViewWindow::BoardViewWindow(application::ProjectService&service,std::function<void(BlockId,std::string)>beginAssociation,std::function<void()>projectChanged,QWidget*parent,std::shared_ptr<const persistence::ProjectArchives> archives):QMainWindow(parent),archives_(std::move(archives)),service_(service),beginAssociation_(std::move(beginAssociation)),projectChanged_(std::move(projectChanged)){
 setWindowTitle("Vue de carte ODB++");setAttribute(Qt::WA_DeleteOnClose,false);resize(1100,700);auto*toolbar=addToolBar("Carte");blockSelector_=new QComboBox(this);blockSelector_->setMinimumWidth(220);toolbar->addWidget(blockSelector_);previousLayerAction_=toolbar->addAction("‹");previousLayerAction_->setObjectName("odbPreviousLayerAction");layerSelector_=new QComboBox(this);layerSelector_->setObjectName("odbLayerSelector");layerSelector_->setMinimumWidth(190);toolbar->addWidget(layerSelector_);nextLayerAction_=toolbar->addAction("›");nextLayerAction_->setObjectName("odbNextLayerAction");auto*fit=toolbar->addAction("Ajuster");toolbar->addSeparator();auto*viewGroup=new QActionGroup(this);viewGroup->setExclusive(true);physicalViewAction_=toolbar->addAction("Vue physique");thermalViewAction_=toolbar->addAction("Vue dissipative");for(auto*action:{physicalViewAction_,thermalViewAction_}){action->setCheckable(true);viewGroup->addAction(action);}physicalViewAction_->setChecked(true);toolbar->addWidget(new QLabel("Analyse :",this));analysisSelector_=new QComboBox(this);analysisSelector_->setObjectName("odbThermalAnalysisSelector");analysisSelector_->setMinimumWidth(150);toolbar->addWidget(analysisSelector_);toolbar->addSeparator();showReferencesAction_=toolbar->addAction("Repères");showReferencesAction_->setObjectName("odbReferencesAction");showCopperDensityAction_=toolbar->addAction("Cuivre");showCopperDensityAction_->setObjectName("odbCopperAction");for(auto*action:{showReferencesAction_,showCopperDensityAction_})action->setCheckable(true);showReferencesAction_->setChecked(true);showCopperDensityAction_->setChecked(true);auto*layers=toolbar->addAction("Couches…");layers->setObjectName("odbLayersAction");auto*configure=toolbar->addAction("Configuration de la carte…");table_=new QTableWidget(this);table_->setObjectName("odbComponentsTable");table_->setColumnCount(6);table_->setHorizontalHeaderLabels({"Référence","Face","Package","Catégorie","Composant power budget associé","Chemin hiérarchique"});table_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);table_->horizontalHeader()->setStretchLastSection(true);table_->setSelectionBehavior(QAbstractItemView::SelectRows);table_->setSelectionMode(QAbstractItemView::SingleSelection);table_->setEditTriggers(QAbstractItemView::NoEditTriggers);table_->setContextMenuPolicy(Qt::CustomContextMenu);splitter_=new QSplitter(this);boardViews_=new QStackedWidget(splitter_);
    boardColors_ = defaultPalette();
    QSettings paletteSettings;
    paletteSettings.beginGroup("odbBoardView/palette");
    for (const auto& field : paletteFields) {
        const auto color = paletteSettings.value(field.key).value<QColor>();
        if (color.isValid()) boardColors_.*(field.value) = color;
    }
    auto* displayButton = new QToolButton(toolbar);
    displayButton->setText("Affichage");
    displayButton->setPopupMode(QToolButton::InstantPopup);
    auto* displayMenu = new QMenu(displayButton);
    displayButton->setMenu(displayMenu);
    toolbar->addWidget(displayButton);
    drillsAction_ = displayMenu->addAction("Perçages et vias");
    drillsAction_->setObjectName("odbDrillsAction");
    drillsAction_->setCheckable(true);
    drillsAction_->setChecked(true);
    auto* drillThreshold = new QWidgetAction(displayMenu);
    auto* thresholdWidget = new QWidget(displayMenu);
    auto* thresholdLayout = new QFormLayout(thresholdWidget);
    drillDiameter_ = new QDoubleSpinBox(thresholdWidget);
    drillDiameter_->setObjectName("odbDrillDiameter");
    drillDiameter_->setDecimals(3);
    drillDiameter_->setRange(0.0, 1000.0);
    drillDiameter_->setSingleStep(0.1);
    drillDiameter_->setSuffix(" mm");
    thresholdLayout->addRow("Diamètre minimal", drillDiameter_);
    drillThreshold->setDefaultWidget(thresholdWidget);
    displayMenu->addAction(drillThreshold);
    connect(drillsAction_, &QAction::toggled, this, [this](bool visible) {
        drillDiameter_->setEnabled(visible);
        sdkBoard_->setDrillsVisible(visible);
    });
    connect(drillDiameter_, &QDoubleSpinBox::valueChanged, this, [this](double diameter) {
        sdkBoard_->setMinimumDrillDiameterMm(diameter);
    });
    auto* colors = displayMenu->addAction("Couleurs de la carte…", this, &BoardViewWindow::openColors);
    colors->setObjectName("odbBoardColorsAction");
    exportAction_ = displayMenu->addAction("Exporter la carte…", this, [this] {
        exportOdbView(*this, "Exporter la carte", "Carte", *sdkBoard_);
    });
    exportAction_->setObjectName("odbExportBoardAction");
    drillsAction_->setEnabled(false);
    drillDiameter_->setEnabled(false);
    exportAction_->setEnabled(false);
    boardMessage_ = new QLabel(boardViews_);
    boardMessage_->setObjectName("odbBoardMessage");
    boardMessage_->setAlignment(Qt::AlignCenter);
    boardMessage_->setWordWrap(true);
    boardViews_->addWidget(boardMessage_);
    thermalLegend_ = new ThermalLegendWidget(boardViews_);
    thermalLegend_->hide();
    sdkBoard_=new odbdesign::BoardWidget(boardViews_);
    sdkBoard_->setObjectName("odbDesignBoard");
    sdkBoard_->setComponentPinsVisible(false);
    sdkBoard_->setComponentOutlineMode(odbdesign::BoardWidget::ComponentOutlineMode::Detailed);
    sdkBoard_->setInteractions(odbdesign::BoardWidget::SelectComponent
        | odbdesign::BoardWidget::MenuFitBoard
        | odbdesign::BoardWidget::MenuCenterComponent
        | odbdesign::BoardWidget::MenuZoomComponent);
    const auto cacheLocation = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (!cacheLocation.isEmpty()) {
        sdkCopperDirectory_ = std::filesystem::path((cacheLocation + "/odbdesign-copper").toStdU16String());
        sdkBoard_->setCopperCacheDirectory(sdkCopperDirectory_);
    }
    boardViews_->addWidget(sdkBoard_);
    splitter_->addWidget(boardViews_);
    connect(sdkBoard_,&odbdesign::BoardWidget::placementSelectionChanged,this,&BoardViewWindow::sdkSelectionChanged);
    auto *tablePanel = new QWidget(splitter_);
    auto *tableLayout = new QVBoxLayout(tablePanel);
    tableLayout->setContentsMargins(0, 0, 0, 0);
    search_ = new QLineEdit(tablePanel);
    search_->setObjectName("odbComponentsFilter");
    search_->setAccessibleName("Filtrer les composants");
    search_->setPlaceholderText("Filtrer le tableau…");
    search_->setClearButtonEnabled(true);
    tableLayout->addWidget(search_);
    tableLayout->addWidget(table_, 1);
    table_->horizontalHeader()->setSortIndicator(-1, Qt::AscendingOrder);
    table_->setSortingEnabled(true);
    connect(table_->model(), &QAbstractItemModel::layoutChanged, this, [this] {
        if (!synchronizing_)
            applyComponentFilter();
    });
    splitter_->addWidget(tablePanel);splitter_->setStretchFactor(0,3);splitter_->setStretchFactor(1,2);setCentralWidget(splitter_);renderStatus_=new QLabel(this);statusBar()->addWidget(renderStatus_,1);
 connect(blockSelector_,&QComboBox::currentIndexChanged,this,[this](int index){if(index<0)return;activeBlock_=BlockId{blockSelector_->itemData(index).toString().toStdString()};selectedReference_.clear();rebuild();});connect(layerSelector_,&QComboBox::currentIndexChanged,this,[this](int index){activateLayer(index);});connect(previousLayerAction_,&QAction::triggered,this,[this]{activateLayer(layerSelector_->currentIndex()-1);});connect(nextLayerAction_,&QAction::triggered,this,[this]{activateLayer(layerSelector_->currentIndex()+1);});connect(physicalViewAction_,&QAction::triggered,this,[this]{thermalView_=false;{const QSignalBlocker blocker(showCopperDensityAction_);showCopperDensityAction_->setChecked(physicalCopper_);}analysisSelector_->setEnabled(false);renderBoard();});connect(thermalViewAction_,&QAction::triggered,this,[this]{thermalView_=true;{const QSignalBlocker blocker(showCopperDensityAction_);showCopperDensityAction_->setChecked(thermalCopper_);}analysisSelector_->setEnabled(true);renderBoard();});connect(analysisSelector_,&QComboBox::currentIndexChanged,this,[this](int index){if(index<0)return;const auto value=analysisSelector_->itemData(index).toString();thermalMode_=value.isEmpty()?std::nullopt:std::optional<ModeId>{ModeId{value.toStdString()}};if(thermalView_)renderBoard();});connect(fit,&QAction::triggered,this,[this]{if(boardViews_->currentWidget()==sdkBoard_)sdkBoard_->fitBoard();});for(auto*action:{showReferencesAction_,showCopperDensityAction_})connect(action,&QAction::toggled,this,[this]{renderBoard();});connect(showCopperDensityAction_, &QAction::toggled, this, [this](bool visible) {
        (thermalView_ ? thermalCopper_ : physicalCopper_) = visible;
    });
    connect(layers,&QAction::triggered,this,[this]{openLayers();});
    connect(search_, &QLineEdit::textChanged, this, [this] {
        applyComponentFilter();
        if (!selectedReference_.isEmpty())
            selectReference(selectedReference_);
    });
    connect(search_, &QLineEdit::returnPressed, this, [this] {
        if (search_->text().trimmed().isEmpty())
            return;
        for (int row = 0; row < table_->rowCount(); ++row) {
            if (!table_->isRowHidden(row)) {
                selectReference(table_->item(row, 0)->text(), true);
                break;
            }
        }
    });connect(configure,&QAction::triggered,this,[this]{openConfiguration();});connect(table_, &QTableWidget::itemSelectionChanged, this, [this] {
        if (synchronizing_) return;
        const auto rows = table_->selectionModel()->selectedRows();
        if (rows.isEmpty()) clearSelection();
        else selectReference(table_->item(rows.front().row(), 0)->text(), true);
    });
    connect(table_, &QTableWidget::itemClicked, this, [this](const QTableWidgetItem *item) {
        const auto side = table_->item(item->row(), 1)->text() == "Bottom"
            ? BoardLayerPosition::Bottom : BoardLayerPosition::Top;
        if (layerPosition(layerSelector_->currentIndex()) != side)
            selectReference(table_->item(item->row(), 0)->text(), true);
    });
    connect(table_, &QWidget::customContextMenuRequested, this, [this](const QPoint& position) {
        if (const auto* item = table_->itemAt(position))
            showAssociationMenu(table_->item(item->row(), 0)->text(), table_->viewport()->mapToGlobal(position));
    });
    connect(splitter_,&QSplitter::splitterMoved,this,[this]{positionThermalLegend();});QSettings settings;restoreGeometry(settings.value("odbBoardView/geometry").toByteArray());splitter_->restoreState(settings.value("odbBoardView/splitter").toByteArray());analysisSelector_->setEnabled(false);
}
void BoardViewWindow::closeEvent(QCloseEvent*event){
    displayedBlock_.reset();
    thermalMode_.reset();
    const QSignalBlocker referencesBlocker(showReferencesAction_);
    const QSignalBlocker drillsBlocker(drillsAction_);
    const QSignalBlocker diameterBlocker(drillDiameter_);
    showReferencesAction_->setChecked(true);
    drillsAction_->setChecked(true);
    drillDiameter_->setValue(0.0);
    QSettings settings;settings.setValue("odbBoardView/geometry",saveGeometry());settings.setValue("odbBoardView/splitter",splitter_->saveState());QMainWindow::closeEvent(event);}
void BoardViewWindow::resizeEvent(QResizeEvent*event){QMainWindow::resizeEvent(event);positionThermalLegend();}

void BoardViewWindow::fitBoard() {
    if (sdkBoard_->isVisible() && boardViews_->currentWidget() == sdkBoard_)
        sdkBoard_->fitBoard();
}
void BoardViewWindow::positionThermalLegend(){if(!thermalLegend_)return;thermalLegend_->move(std::max(8,boardViews_->width()-thermalLegend_->width()-12),12);thermalLegend_->raise();}
void BoardViewWindow::rebuildAnalysisSelector(){const auto previous=thermalMode_?QString::fromStdString(thermalMode_->value()):QString{};analysisSelector_->blockSignals(true);analysisSelector_->clear();analysisSelector_->addItem("État courant",QString{});for(const auto&[id,mode]:service_.project().modes)analysisSelector_->addItem(QString::fromStdString(mode.name),QString::fromStdString(id.value()));int index=analysisSelector_->findData(previous);if(index<0)index=0;analysisSelector_->setCurrentIndex(index);analysisSelector_->blockSignals(false);const auto value=analysisSelector_->currentData().toString();thermalMode_=value.isEmpty()?std::nullopt:std::optional<ModeId>{ModeId{value.toStdString()}};}
const BoardLayer* BoardViewWindow::activeLayer()const{if(!activeBlock_||!service_.project().blocks.contains(*activeBlock_)||!service_.project().blocks.at(*activeBlock_).board)return nullptr;const auto&layers=service_.project().blocks.at(*activeBlock_).board->layers;const auto found=std::ranges::find_if(layers,[this](const auto&layer){return layer.name==activeLayerName_;});return found==layers.end()?nullptr:&*found;}

void BoardViewWindow::rebuildLayerSelector(){const auto previous=activeLayerName_;layerSelector_->blockSignals(true);layerSelector_->clear();if(activeBlock_&&service_.project().blocks.contains(*activeBlock_)&&service_.project().blocks.at(*activeBlock_).board){int fallbackIndex=0;for(const auto&layer:service_.project().blocks.at(*activeBlock_).board->layers)if(layer.type!=BoardLayerType::Dielectric){++fallbackIndex;const auto label=layer.copperIndex>0?layerLabel(layer):QString("Couche %1 — %2").arg(fallbackIndex).arg(QString::fromStdString(layer.name));layerSelector_->addItem(label,QString::fromStdString(layer.name));}}int index=layerSelector_->findData(QString::fromStdString(previous));if(index<0&&layerSelector_->count())index=0;layerSelector_->setCurrentIndex(index);layerSelector_->blockSignals(false);activateLayer(index);}
BoardLayerPosition BoardViewWindow::layerPosition(int index) const
{
    if (activeBlock_ && index >= 0 && index < layerSelector_->count()) {
        const auto& board = *service_.project().blocks.at(*activeBlock_).board;
        const auto name = layerSelector_->itemData(index).toString().toStdString();
        const auto layer = std::ranges::find(board.layers, name, &BoardLayer::name);
        if (layer != board.layers.end() && layer->position != BoardLayerPosition::NotApplicable)
            return layer->position;
    }
    if (index <= 0)
        return BoardLayerPosition::Top;
    return index == layerSelector_->count() - 1
        ? BoardLayerPosition::Bottom : BoardLayerPosition::Internal;
}

void BoardViewWindow::activateLayer(int index){if(index<0||index>=layerSelector_->count()){previousLayerAction_->setEnabled(false);nextLayerAction_->setEnabled(false);activeLayerName_.clear();return;}layerSelector_->blockSignals(true);layerSelector_->setCurrentIndex(index);layerSelector_->blockSignals(false);activeLayerName_=layerSelector_->itemData(index).toString().toStdString();previousLayerAction_->setEnabled(index>0);nextLayerAction_->setEnabled(index+1<layerSelector_->count());const auto position=layerPosition(index);const bool internal=position==BoardLayerPosition::Internal;bottom_=position==BoardLayerPosition::Bottom;thermalViewAction_->setEnabled(!internal);if(internal&&thermalView_){thermalView_=false;physicalViewAction_->setChecked(true);thermalViewAction_->setChecked(false);analysisSelector_->setEnabled(false);const QSignalBlocker blocker(showCopperDensityAction_);showCopperDensityAction_->setChecked(physicalCopper_);}renderBoard();}
void BoardViewWindow::refresh(std::optional<BlockId>preferred,const QString&reference){const auto previous=preferred?QString::fromStdString(preferred->value()):(activeBlock_?QString::fromStdString(activeBlock_->value()):QString{});blockSelector_->blockSignals(true);blockSelector_->clear();for(const auto&[id,block]:service_.project().blocks)if(block.board)blockSelector_->addItem(QString::fromStdString(block.name),QString::fromStdString(id.value()));int index=blockSelector_->findData(previous);if(index<0&&blockSelector_->count())index=0;blockSelector_->setCurrentIndex(index);blockSelector_->blockSignals(false);activeBlock_=index>=0?std::optional<BlockId>{BlockId{blockSelector_->itemData(index).toString().toStdString()}}:std::nullopt;rebuildAnalysisSelector();selectedReference_=reference;rebuild();}
void BoardViewWindow::rebuild(){
    QString boardHash;
    if (activeBlock_)
        boardHash = QString::fromStdString(service_.project().blocks.at(*activeBlock_).board->sourceSha256);
    if (displayedBlock_ != activeBlock_ || displayedBoardHash_ != boardHash) {
        displayedBlock_ = activeBlock_;
        displayedBoardHash_ = boardHash;
        activeLayerName_.clear();
        fitOnNextRender_ = true;
        thermalView_ = false;
        physicalCopper_ = true;
        thermalCopper_ = false;
        physicalViewAction_->setChecked(true);
        thermalViewAction_->setChecked(false);
        analysisSelector_->setEnabled(false);
        const QSignalBlocker blocker(showCopperDensityAction_);
        showCopperDensityAction_->setChecked(physicalCopper_);
    }
    if(table_->horizontalHeaderItem(4))table_->horizontalHeaderItem(4)->setText("Cible power budget associée");rebuildTable();rebuildLayerSelector();if(!activeLayer())renderBoard();}
void BoardViewWindow::rebuildTable(){const QScopedValueRollback guard(synchronizing_,true);table_->setRowCount(0);if(!activeBlock_||!service_.project().blocks.contains(*activeBlock_))return;const auto&board=*service_.project().blocks.at(*activeBlock_).board;table_->setSortingEnabled(false);for(const auto&component:board.components){if(!component.included)continue;const int row=table_->rowCount();table_->insertRow(row);table_->setItem(row,0,new QTableWidgetItem(QString::fromStdString(component.reference)));table_->setItem(row,1,new QTableWidgetItem(sideName(component.side)));table_->setItem(row,2,new QTableWidgetItem(QString::fromStdString(component.packageName)));table_->setItem(row,3,new QTableWidgetItem(categoryName(component.category)));QString associated,path;if(const auto*association=associationForReference(board,QString::fromStdString(component.reference))){if(const auto info=service_.describeBoardAssociationTarget(association->target)){associated=QString::fromStdString(info->type+" · "+info->name);path=QString::fromStdString(info->path);}}table_->setItem(row,4,new QTableWidgetItem(associated));table_->setItem(row,5,new QTableWidgetItem(path));}
    table_->setSortingEnabled(true);
    applyComponentFilter();
}

void BoardViewWindow::applyComponentFilter()
{
    const QScopedValueRollback guard(synchronizing_, true);
    const auto query = search_->text().trimmed();
    for (int row = 0; row < table_->rowCount(); ++row) {
        bool matches = query.isEmpty();
        for (int column = 0; !matches && column < table_->columnCount(); ++column)
            matches = table_->item(row, column)->text().contains(query, Qt::CaseInsensitive);
        table_->setRowHidden(row, !matches);
    }
}
void BoardViewWindow::renderBoard(){
  const QScopedValueRollback guard(synchronizing_, true);
  sdkBoard_->setPlacementToolTipProvider({});
  drillsAction_->setEnabled(false);
  drillDiameter_->setEnabled(false);
  exportAction_->setEnabled(false);
  const bool fit = std::exchange(fitOnNextRender_, false);
  if (!activeBlock_ || !service_.project().blocks.contains(*activeBlock_)
      || !service_.project().blocks.at(*activeBlock_).board) {
      showBoardMessage("Aucune géométrie de carte.");
      return;
  }
  const auto& board = *service_.project().blocks.at(*activeBlock_).board;
  const auto* selectedLayer = activeLayer();
  const auto position = layerPosition(layerSelector_->currentIndex());
  const bool externalLayer = position == BoardLayerPosition::Top ||
                             position == BoardLayerPosition::Bottom;
  std::optional<application::BoardThermalMap> thermal;
  std::map<QString, const application::BoardThermalReference*> thermalReferences;
  if (thermalView_) {
      thermal = service_.computeBoardThermalMap(*activeBlock_, thermalMode_);
      if (!thermal->operation.accepted) {
          showBoardMessage(QString::fromStdString(thermal->operation.diagnostics.empty()
              ? std::string("Données thermiques indisponibles") : thermal->operation.diagnostics.front().message));
          return;
      }
      for (const auto& value : thermal->references)
          thermalReferences[QString::fromStdString(value.reference).toUpper()] = &value;
  }
  for (int row = 0; row < table_->rowCount(); ++row) {
      auto* reference = table_->item(row, 0);
      if (!thermal) {
          reference->setToolTip(QString{});
          continue;
      }
      const auto result = thermalReferences.find(reference->text().toUpper());
      reference->setToolTip(thermalComponentDetails(service_,
          result == thermalReferences.end() ? nullptr : result->second));
  }
  if (!renderSdkBoard(board, selectedLayer, externalLayer, thermal ? &*thermal : nullptr, fit))
      showBoardMessage(sdkError_);
}

void BoardViewWindow::showBoardMessage(const QString& message)
{
    thermalLegend_->hide();
    boardMessage_->setText(message);
    boardViews_->setCurrentWidget(boardMessage_);
    renderStatus_->setText(message);
    renderStatus_->setToolTip(QString{});
}

void BoardViewWindow::showThermalStatus(const application::BoardThermalMap& thermal)
{
    static_cast<ThermalLegendWidget*>(thermalLegend_)->setMaximum(thermal.maximumDensityWPerMm2);
    thermalLegend_->show();
    positionThermalLegend();
    const auto analysis = thermalMode_ && service_.project().modes.contains(*thermalMode_)
        ? QString::fromStdString(service_.project().modes.at(*thermalMode_).name) : QStringLiteral("État courant");
    const auto incomplete = thermal.analysisStatus == AnalysisStatus::Incomplete
        ? QStringLiteral(" — analyse incomplète") : QString{};
    const auto warning = thermal.operation.diagnostics.empty() ? QString{} : QStringLiteral(" — avertissement thermique");
    renderStatus_->setText(QString("Vue dissipative · %1 · résiduel %2 W · échelle 0 → %3 mW/mm²%4%5")
        .arg(analysis, thermalNumber(thermal.residualLoss.value),
             thermalNumber(thermal.maximumDensityWPerMm2 * 1000.0), incomplete, warning));
    QStringList details;
    for (const auto& diagnostic : thermal.operation.diagnostics)
        details << QString::fromStdString(diagnostic.message);
    for (const auto& diagnostic : thermal.analysisDiagnostics)
        details << QString::fromStdString(diagnostic.message);
    renderStatus_->setToolTip(details.join("\n"));
}

bool BoardViewWindow::renderSdkBoard(const BoardAttachment& board, const BoardLayer* layer, bool external,
                                    const application::BoardThermalMap* thermal, bool fit)
{
    sdkError_.clear();
    const auto hash = QString::fromStdString(board.sourceSha256);
    const auto archive = archives_ ? archives_->path(hash) : QString{};
    if (archive.isEmpty()) {
        sdkError_ = "L’archive ODB++ du projet est indisponible.";
        return false;
    }
    const bool newProduct = loadedArchiveHash_ != hash;
    if (newProduct) {
        if (!sdkBoard_->openProduct(std::filesystem::path(archive.toStdU16String()), &sdkError_))
            return false;
        loadedArchiveHash_ = hash;
    }

    const auto stepName = QString::fromStdString(board.stepName);
    sdkBoard_->setStep(stepName);
    const auto* step = sdkBoard_->currentStep();
    if (!step || QString::fromStdString(step->name).compare(stepName, Qt::CaseInsensitive) != 0) {
        sdkError_ = "Le step importé est introuvable dans l’archive.";
        return false;
    }

    prepareCopperMeasurements(hash, *sdkBoard_->currentProduct(), step->name);
    sdkBoard_->setMinimumDrillDiameterMm(drillDiameter_->value());
    sdkBoard_->setDrillsVisible(drillsAction_->isChecked());
    drillsAction_->setEnabled(true);
    drillDiameter_->setEnabled(drillsAction_->isChecked());
    exportAction_->setEnabled(true);

    placements_.clear();
    projectsByPlacement_.clear();
    QMap<QString, int> placeholderCounters;
    std::set<QString> ambiguous;
    // Match the importer's Top-then-Bottom order even when the SDK indexes Bottom first.
    for (const auto* componentLayer : {"comp_+_top", "comp_+_bot"}) {
        const bool bottom = std::string_view(componentLayer) == "comp_+_bot";
        for (const auto& placement : step->placements) {
            if (placement.layer != componentLayer) continue;
            const auto raw = QString::fromStdString(placement.reference);
            const auto key = persistence::odbProjectReference(raw, placeholderCounters).toCaseFolded();
            if (!external || bottom != bottom_) continue;
            if (!placements_.emplace(key, odbdesign::PlacementId{QString::fromStdString(step->name),
                    QString::fromStdString(placement.layer), raw, placement.source.line}).second)
                ambiguous.insert(key);
        }
    }
    for (const auto& key : ambiguous) placements_.erase(key);

    std::map<QString, double> densities;
    if (thermal)
        for (const auto& value : thermal->references)
            densities.emplace(QString::fromStdString(value.reference).toCaseFolded(), value.densityWPerMm2);

    QList<odbdesign::PlacementId> visible;
    QList<odbdesign::PlacementColor> overlay;
    std::map<SourcePlacement, std::pair<odbdesign::PlacementId, QString>> tooltips;
    for (int row = 0; row < table_->rowCount(); ++row) {
        const auto* reference = table_->item(row, 0);
        const auto key = reference->text().toCaseFolded();
        const auto placement = placements_.find(key);
        if (placement == placements_.end()) continue;
        const auto& id = placement->second;
        const SourcePlacement source{id.layer, id.sourceLine};
        visible.append(id);
        projectsByPlacement_.emplace(source, key);
        auto color = physicalComponentColor;
        if (thermal) {
            const auto density = densities.find(key);
            if (density != densities.end())
                color = thermalColor(density->second, thermal->maximumDensityWPerMm2);
            tooltips.emplace(source, std::pair{id, reference->text() + "\n" + reference->toolTip()});
        }
        overlay.append({id, color});
    }
    sdkBoard_->setBottomView(bottom_);
    sdkBoard_->setComponentFaces(bottom_ ? odbdesign::BoardWidget::ComponentFaces::Bottom
                                         : odbdesign::BoardWidget::ComponentFaces::Top);
    sdkBoard_->setComponentFilter(visible);
    sdkBoard_->setComponentReferencesVisible(showReferencesAction_->isChecked());
    const auto copper = layer && showCopperDensityAction_->isChecked()
        ? QString::fromStdString(layer->name).toLower() : QString{};
    auto colors = boardColors_;
    if (thermal)
        colors.substrate = thermalColor(thermal->residualDensityWPerMm2, thermal->maximumDensityWPerMm2);
    sdkBoard_->setCommonCopperOpacity(1.0);
    sdkBoard_->setCopperOpacityLinked(true);
    sdkBoard_->setBoardColors(colors);
    sdkBoard_->setCopperLayer(copper);
    sdkBoard_->setPlacementColors(overlay, thermal ? QColor(Qt::black) : QColor{});
    if (!tooltips.empty()) {
        sdkBoard_->setPlacementToolTipProvider([tooltips = std::move(tooltips)](const odbdesign::PlacementId& identity) {
            const auto tooltip = tooltips.find(SourcePlacement{identity.layer, identity.sourceLine});
            if (tooltip == tooltips.end() || tooltip->second.first != identity) return QString{};
            return tooltip->second.second;
        });
    }
    boardViews_->setCurrentWidget(sdkBoard_);
    if (newProduct || fit) sdkBoard_->fitBoard();
    if (thermal) {
        showThermalStatus(*thermal);
    } else {
        thermalLegend_->hide();
        renderStatus_->setToolTip(QString{});
        renderStatus_->setText(layer ? layerLabel(*layer) + " · ODBDesign" : QStringLiteral("ODBDesign"));
    }
    selectReference(selectedReference_);
    return true;
}

void BoardViewWindow::prepareCopperMeasurements(const QString& hash, const odbdesign::Product& product,
                                            const std::string& step)
{
    const auto key = std::pair{hash, step};
    if (sdkCopperKey_ == key) return;
    sdkCopperKey_ = key;
    sdkMeasurements_.clear();
    if (sdkCopperWatcher_) {
        sdkCopperWatcher_->cancel();
        sdkCopperWatcher_->deleteLater();
    }
    auto* watcher = new QFutureWatcher<CopperMeasurement>(this);
    sdkCopperWatcher_ = watcher;
    connect(watcher, &QFutureWatcher<CopperMeasurement>::resultReadyAt, this, [this, watcher](int index) {
        if (sdkCopperWatcher_ != watcher) return;
        const auto result = watcher->resultAt(index);
        sdkMeasurements_.insert(result.layer.toCaseFolded(), result);
    });
    watcher->setFuture(QtConcurrent::run([archives = archives_, product, step, directory = sdkCopperDirectory_]
                                       (QPromise<CopperMeasurement>& promise) {
        if (!archives) return;
        const odbdesign::CopperCache cache(directory);
        for (const auto& layer : product.layers()) {
            if (promise.isCanceled()) return;
            if (!layer.isCopper()) continue;
            try {
                std::optional<odbdesign::CopperGeometry> geometry;
                if (!directory.empty())
                    geometry = cache.lookup(product.copperCacheKey(step, layer.name));
                if (!geometry) {
                    geometry = product.buildCopper(step, layer.name);
                    if (!directory.empty()) cache.store(*geometry);
                }
                QStringList diagnostics;
                for (const auto& diagnostic : geometry->diagnostics)
                    diagnostics.append(QString::fromStdString(diagnostic));
                promise.addResult(CopperMeasurement{QString::fromStdString(layer.name),
                    geometry->boardAreaMm2, geometry->copperAreaMm2, geometry->copperFraction(),
                    diagnostics.join("\n"), true});
            } catch (const std::exception& error) {
                CopperMeasurement failure;
                failure.layer = QString::fromStdString(layer.name);
                failure.diagnostic = QString::fromUtf8(error.what());
                promise.addResult(std::move(failure));
            }
        }
    }));
}

void BoardViewWindow::applySdkSelection(bool center)
{
    const auto placement = placements_.find(selectedReference_.toCaseFolded());
    if (placement == placements_.end()) {
        sdkBoard_->clearPlacementSelection();
        return;
    }
    sdkBoard_->selectPlacement(placement->second);
    if (center) sdkBoard_->centerOnSelectedComponent();
}

void BoardViewWindow::sdkSelectionChanged(const odbdesign::PlacementId& identity)
{
    if (synchronizing_ || boardViews_->currentWidget() != sdkBoard_) return;
    const auto project = projectsByPlacement_.find({identity.layer, identity.sourceLine});
    if (project != projectsByPlacement_.end()) {
        const auto match = placements_.find(project->second);
        if (match != placements_.end() && match->second == identity) {
            selectReference(project->second);
            return;
        }
    }
    clearSelection();
}

void BoardViewWindow::clearSelection()
{
    const QScopedValueRollback guard(synchronizing_, true);
    selectedReference_.clear();
    table_->clearSelection();
    sdkBoard_->clearPlacementSelection();
}

void BoardViewWindow::selectReference(const QString& reference, bool fromTable)
{
    const QScopedValueRollback guard(synchronizing_, true);
    int matchedRow = -1;
    for (int row = 0; !reference.isEmpty() && row < table_->rowCount(); ++row) {
        if (table_->item(row, 0)->text().compare(reference, Qt::CaseInsensitive) == 0) {
            matchedRow = row;
            break;
        }
    }
    if (matchedRow < 0) {
        clearSelection();
        return;
    }
    selectedReference_ = table_->item(matchedRow, 0)->text();
    if (table_->isRowHidden(matchedRow)) {
        table_->clearSelection();
    } else {
        table_->selectRow(matchedRow);
        table_->scrollToItem(table_->item(matchedRow, 0));
    }
    if (fromTable) {
        const auto side = table_->item(matchedRow, 1)->text() == "Bottom"
            ? BoardLayerPosition::Bottom : BoardLayerPosition::Top;
        if (layerPosition(layerSelector_->currentIndex()) != side) {
            for (int index = 0; index < layerSelector_->count(); ++index) {
                if (layerPosition(index) == side) {
                    activateLayer(index);
                    break;
                }
            }
        }
    }
    if (boardViews_->currentWidget() == sdkBoard_)
        applySdkSelection(fromTable);
}

void BoardViewWindow::showAssociationMenu(const QString& reference, const QPoint& globalPosition)
{
    if (reference.isEmpty() || !activeBlock_) return;
    const auto& board = *service_.project().blocks.at(*activeBlock_).board;
    const auto* component = physical(board, reference);
    QMenu menu(this);
    auto* associate = menu.addAction("Associer à un élément du power budget…");
    associate->setEnabled(component && component->included && component->category == PhysicalComponentCategory::Electrical);
    connect(associate, &QAction::triggered, this, [this, reference] {
        hide();
        beginAssociation_(*activeBlock_, reference.toStdString());
    });
    auto* dissociateAction = menu.addAction("Dissocier");
    dissociateAction->setEnabled(associationForReference(board, reference) != nullptr);
    connect(dissociateAction, &QAction::triggered, this, [this, reference] { dissociate(reference); });
    menu.exec(globalPosition);
}

void BoardViewWindow::dissociate(const QString&reference){const auto result=service_.dissociateBoardComponent(*activeBlock_,reference.toStdString());if(!result.operation.accepted)QMessageBox::warning(this,"Association",QString::fromStdString(result.operation.diagnostics.front().message));else{projectChanged_();refresh(activeBlock_,reference);}}
void BoardViewWindow::openColors()
{
    QDialog dialog(this);
    dialog.setWindowTitle("Couleurs de la carte");
    dialog.setObjectName("odbBoardColorsDialog");
    auto* layout = new QFormLayout(&dialog);
    auto draft = boardColors_;
    std::array<QPushButton*, paletteFields.size()> swatches{};
    for (std::size_t i = 0; i < paletteFields.size(); ++i) {
        const auto field = paletteFields[i];
        auto* button = new QPushButton((draft.*(field.value)).name().toUpper(), &dialog);
        button->setObjectName(QString::fromLatin1(field.key));
        swatches[i] = button;
        layout->addRow(QString::fromUtf8(field.label), button);
        connect(button, &QPushButton::clicked, &dialog, [&, field, button] {
            const auto color = QColorDialog::getColor(draft.*(field.value), &dialog, QString::fromUtf8(field.label));
            if (!color.isValid()) return;
            draft.*(field.value) = color;
            button->setText(color.name().toUpper());
        });
    }
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto* reset = buttons->addButton("Rétablir les valeurs par défaut", QDialogButtonBox::ResetRole);
    connect(reset, &QPushButton::clicked, &dialog, [&] {
        draft = defaultPalette();
        for (std::size_t i = 0; i < paletteFields.size(); ++i)
            swatches[i]->setText((draft.*(paletteFields[i].value)).name().toUpper());
    });
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted) return;
    boardColors_ = draft;
    QSettings settings;
    settings.beginGroup("odbBoardView/palette");
    for (const auto& field : paletteFields)
        settings.setValue(field.key, boardColors_.*(field.value));
    renderBoard();
}

void BoardViewWindow::openLayers(){
 if(!activeBlock_||!service_.project().blocks.contains(*activeBlock_)||!service_.project().blocks.at(*activeBlock_).board)return;const auto&board=*service_.project().blocks.at(*activeBlock_).board;
 QDialog dialog(this);dialog.setObjectName("odbLayersDialog");dialog.setWindowTitle("Couches et stackup ODB++");dialog.resize(1250,600);auto*layout=new QVBoxLayout(&dialog);
 auto*header=new QHBoxLayout;header->addWidget(new QLabel("Variante :",&dialog));auto*variant=new QComboBox(&dialog);variant->setObjectName("odbStackupVariant");variant->addItem("Aucun stackup ODB++",QString{});for(const auto&value:board.stackupVariants)variant->addItem(QString::fromStdString(value.name),QString::fromStdString(value.id));variant->setCurrentIndex(std::max(0,variant->findData(QString::fromStdString(board.selectedStackupVariant))));header->addWidget(variant,1);auto*lock=new QPushButton(QStringLiteral("🔒 Verrouillé"),&dialog);lock->setObjectName("odbStackupLock");lock->setCheckable(true);header->addWidget(lock);layout->addLayout(header);
 auto*hint=new QLabel("Le taux cuivre est l'aire de l'union vectorielle du cuivre divisée par l'aire réelle du profil. Matériaux et épaisseurs proviennent uniquement du stackup ODB++ ou de corrections manuelles.",&dialog);hint->setWordWrap(true);layout->addWidget(hint);
 auto*table=new QTableWidget(int(board.layers.size()),11,&dialog);table->setObjectName("odbLayersTable");table->setHorizontalHeaderLabels({"N°","Nom ODB++","Position","Type","Matériau","Épaisseur (µm)","Poids (oz/ft²)","Carte (mm²)","Cuivre (mm²)","Taux","Origine"});table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);table->horizontalHeader()->setStretchLastSection(true);table->setSelectionBehavior(QAbstractItemView::SelectRows);table->setEditTriggers(QAbstractItemView::DoubleClicked|QAbstractItemView::EditKeyPressed);
 auto originName=[](BoardStackupOrigin origin){switch(origin){case BoardStackupOrigin::EdaData:return QStringLiteral("Valeur ODB++ CAO");case BoardStackupOrigin::SupplierData:return QStringLiteral("Valeur ODB++ fournisseur");case BoardStackupOrigin::Manual:return QStringLiteral("Valeur manuelle");case BoardStackupOrigin::Missing:return QStringLiteral("Information absente");}return QStringLiteral("Information absente");};
 auto baseline=[&](const BoardLayer&layer,const QString&id)->std::optional<BoardStackupLayerValue>{const auto selected=std::ranges::find_if(board.stackupVariants,[&](const auto&value){return QString::fromStdString(value.id)==id;});if(selected==board.stackupVariants.end())return std::nullopt;const auto found=std::ranges::find_if(selected->layers,[&](const auto&value){return QString::fromStdString(value.layerName).compare(QString::fromStdString(layer.name),Qt::CaseInsensitive)==0;});return found==selected->layers.end()?std::nullopt:std::optional<BoardStackupLayerValue>{*found};};
 auto setEditable=[&](bool unlocked){lock->setText(unlocked?QStringLiteral("🔓 Déverrouillé"):QStringLiteral("🔒 Verrouillé"));variant->setEnabled(unlocked);for(int row=0;row<table->rowCount();++row)for(int column:{4,5}){auto*item=table->item(row,column);item->setFlags(unlocked?item->flags()|Qt::ItemIsEditable:item->flags()&~Qt::ItemIsEditable);}};
 auto populate=[&](bool preserveManual){for(int row=0;row<table->rowCount();++row){const auto&layer=board.layers[std::size_t(row)];const auto imported=baseline(layer,variant->currentData().toString());QString material=imported?QString::fromStdString(imported->material):QString{};std::optional<double>thickness=imported?imported->thicknessMm:std::nullopt;std::optional<double>weight=imported?imported->copperWeightOzFt2:std::nullopt;BoardStackupOrigin origin=imported?(std::ranges::find_if(board.stackupVariants,[&](const auto&v){return QString::fromStdString(v.id)==variant->currentData().toString();})->edaData?BoardStackupOrigin::EdaData:BoardStackupOrigin::SupplierData):BoardStackupOrigin::Missing;if(preserveManual&&layer.manualOverride.material){material=QString::fromStdString(*layer.manualOverride.material);origin=BoardStackupOrigin::Manual;}if(preserveManual&&layer.manualOverride.thicknessMm){thickness=layer.manualOverride.thicknessMm;origin=BoardStackupOrigin::Manual;}const QString thicknessText=thickness?QString::number(*thickness*1000.0,'g',8):QString{};for(const auto[col,text]:{std::pair{0,layer.copperIndex?QString("C%1").arg(layer.copperIndex):QStringLiteral("D")},{1,QString::fromStdString(layer.name)},{2,layerPositionName(layer.position)},{3,layerTypeName(layer.type)},{4,material},{5,thicknessText},{6,weight?QString::number(*weight,'g',5):QStringLiteral("—")},{10,originName(origin)}}){auto*item=table->item(row,col);if(!item){item=new QTableWidgetItem;table->setItem(row,col,item);}item->setText(text);if(col!=4&&col!=5)item->setFlags(item->flags()&~Qt::ItemIsEditable);item->setBackground(layer.type==BoardLayerType::Dielectric?QColor("#f4ead7"):QColor(Qt::transparent));}}};
 populate(true);setEditable(false);
 auto* stackup = new odbdesign::StackupWidget(&dialog);
 stackup->setObjectName("odbStackupPreview");
 auto* scroll = new QScrollArea(&dialog);
 scroll->setWidgetResizable(true);
 scroll->setWidget(stackup);
 auto* panes = new QSplitter(&dialog);
 panes->addWidget(table);
 panes->addWidget(scroll);
 panes->setStretchFactor(0, 3);
 panes->setStretchFactor(1, 2);
 layout->addWidget(panes, 1);
 if (loadedArchiveHash_ == QString::fromStdString(board.sourceSha256) && sdkBoard_->currentProduct()) {
     try {
         stackup->setDrillSpans(sdkBoard_->currentProduct()->readDrillSpans(board.stepName));
     } catch (const std::exception& error) {
         stackup->setToolTip(QString::fromUtf8(error.what()));
     }
 }
 auto updatePreview = [&] {
     odbdesign::Stackup snapshot;
     for (int row = 0; row < table->rowCount(); ++row) {
         const auto& layer = board.layers[std::size_t(row)];
         const bool dielectric = layer.type == BoardLayerType::Dielectric;
         bool ok = false;
         const double microns = table->item(row, 5)->text().toDouble(&ok);
         const auto thickness = ok && std::isfinite(microns) && microns > 0
             ? std::optional<double>{microns / 1000.0} : std::nullopt;
         const auto index = snapshot.layers().size();
         snapshot.insertLayer(index, layer.name, dielectric ? odbdesign::StackupLayerKind::Dielectric
                                                           : odbdesign::StackupLayerKind::Copper, thickness);
         snapshot.setLayerMaterial(index, table->item(row, 4)->text().toStdString());
     }
     stackup->setStackup(snapshot);
 };
 const auto copperKey = std::pair{QString::fromStdString(board.sourceSha256), board.stepName};
 auto updateCopper = [&] {
     QMap<QString, double> fractions;
     const QSignalBlocker blocker(table);
     const bool hasSource = sdkCopperKey_ == copperKey && sdkCopperWatcher_;
     for (int row = 0; row < table->rowCount(); ++row) {
         const auto& layer = board.layers[std::size_t(row)];
         const auto name = QString::fromStdString(layer.name);
         const auto result = hasSource ? sdkMeasurements_.constFind(name.toCaseFolded()) : sdkMeasurements_.cend();
         QString boardArea = "—", copperArea = "—", rate = "—", diagnostic;
         if (layer.type != BoardLayerType::Dielectric && hasSource) {
             if (result != sdkMeasurements_.cend()) {
                 diagnostic = result->diagnostic;
                 if (result->hasAreas) {
                     if (result->boardArea > 0) boardArea = QString::number(result->boardArea, 'f', 2);
                     copperArea = QString::number(result->copperArea, 'f', 2);
                     if (result->fraction) {
                         fractions.insert(name, *result->fraction);
                         rate = QString::number(*result->fraction * 100.0, 'f', 1) + " %";
                     } else {
                         rate = "Incomplet";
                     }
                 } else {
                     rate = "Indisponible";
                 }
             } else {
                 rate = sdkCopperWatcher_->isFinished() ? "Indisponible" : "Calcul…";
             }
         }
         const std::array values{boardArea, copperArea, rate};
         for (int column = 7; column <= 9; ++column) {
             auto* item = table->item(row, column);
             if (!item) {
                 item = new QTableWidgetItem;
                 item->setFlags(item->flags() & ~Qt::ItemIsEditable);
                 table->setItem(row, column, item);
             }
             item->setText(values[std::size_t(column - 7)]);
             item->setToolTip(diagnostic);
         }
     }
     stackup->setCopperFractions(fractions);
 };
 if (sdkCopperWatcher_) {
     connect(sdkCopperWatcher_, &QFutureWatcher<CopperMeasurement>::resultReadyAt, &dialog,
             [updateCopper](int) { updateCopper(); });
     connect(sdkCopperWatcher_, &QFutureWatcher<CopperMeasurement>::finished, &dialog, updateCopper);
 }
 updateCopper();
 auto*summary=new QLabel(&dialog);auto updateSummary=[&]{double total=0;int missing=0;for(int row=0;row<table->rowCount();++row){bool ok=false;const double microns=table->item(row,5)->text().toDouble(&ok);if(ok&&microns>0)total+=microns/1000.0;else ++missing;}summary->setText(QString("Épaisseur totale connue : %1 mm · %2 couche(s) incomplète(s)").arg(total,0,'f',3).arg(missing));updatePreview();};updateSummary();layout->addWidget(summary);
 auto*tools=new QHBoxLayout;auto*resetRow=new QPushButton("Réinitialiser la ligne depuis l'ODB++",&dialog);auto*resetAll=new QPushButton("Réinitialiser toutes les corrections",&dialog);tools->addWidget(resetRow);tools->addWidget(resetAll);
 auto* exportStackup = new QPushButton("Exporter la coupe…", &dialog);
 exportStackup->setObjectName("odbExportStackupButton");
 tools->addWidget(exportStackup);
 connect(exportStackup, &QPushButton::clicked, &dialog, [&dialog, stackup] {
     exportOdbView(dialog, "Exporter la coupe du stackup", "Stackup", *stackup);
 });
 tools->addStretch();layout->addLayout(tools);connect(lock,&QPushButton::toggled,&dialog,[&](bool checked){setEditable(checked);});connect(variant,&QComboBox::currentIndexChanged,&dialog,[&]{table->blockSignals(true);populate(true);table->blockSignals(false);setEditable(lock->isChecked());updateSummary();});connect(resetRow,&QPushButton::clicked,&dialog,[&]{const int row=table->currentRow();if(row<0)return;const auto imported=baseline(board.layers[std::size_t(row)],variant->currentData().toString());table->item(row,4)->setText(imported?QString::fromStdString(imported->material):QString{});table->item(row,5)->setText(imported&&imported->thicknessMm?QString::number(*imported->thicknessMm*1000.0,'g',8):QString{});table->item(row,10)->setText(imported?QStringLiteral("Valeur ODB++"):QStringLiteral("Information absente"));updateSummary();});connect(resetAll,&QPushButton::clicked,&dialog,[&]{table->blockSignals(true);populate(false);table->blockSignals(false);setEditable(lock->isChecked());updateSummary();});connect(table,&QTableWidget::itemChanged,&dialog,[&](QTableWidgetItem*item){if(item&&(item->column()==4||item->column()==5)){table->item(item->row(),10)->setText("Valeur manuelle");updateSummary();}});
 auto*buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);layout->addWidget(buttons);connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);if(dialog.exec()!=QDialog::Accepted)return;
 std::vector<application::BoardLayerStackupEdit>edits;for(int row=0;row<table->rowCount();++row){const auto&layer=board.layers[std::size_t(row)];const auto imported=baseline(layer,variant->currentData().toString());const auto material=table->item(row,4)->text().toStdString();bool ok=false;const double thicknessMicrons=table->item(row,5)->text().toDouble(&ok);std::optional<std::string>manualMaterial;if((imported&&material!=imported->material)||(!imported&&!material.empty()))manualMaterial=material;std::optional<double>manualThickness;if(ok&&thicknessMicrons>0&&(!imported||!imported->thicknessMm||std::abs(thicknessMicrons/1000.0-*imported->thicknessMm)>1e-12))manualThickness=thicknessMicrons/1000.0;if(manualMaterial||manualThickness)edits.push_back({layer.name,manualMaterial,manualThickness});}
 const auto result=service_.updateBoardStackup(*activeBlock_,variant->currentData().toString().toStdString(),edits);if(!result.accepted){QMessageBox::warning(this,"Stackup",QString::fromStdString(result.diagnostics.front().message));return;}projectChanged_();refresh(activeBlock_);if(table->currentRow()>=0){const int index=layerSelector_->findData(table->item(table->currentRow(),1)->text());if(index>=0)activateLayer(index);}
}
void BoardViewWindow::openConfiguration(){if(!activeBlock_||!service_.project().blocks.contains(*activeBlock_))return;const auto&board=*service_.project().blocks.at(*activeBlock_).board;QDialog dialog(this);dialog.setWindowTitle("Configuration de la carte");dialog.resize(1050,600);auto*layout=new QVBoxLayout(&dialog);auto*filters=new QHBoxLayout;auto*search=new QLineEdit(&dialog);search->setPlaceholderText("Rechercher une référence…");auto*faceFilter=new QComboBox(&dialog);faceFilter->addItems({"Toutes les faces","Top","Bottom"});auto*categoryFilter=new QComboBox(&dialog);categoryFilter->addItem("Toutes les catégories",-1);for(const auto value:{PhysicalComponentCategory::Electrical,PhysicalComponentCategory::Mechanical,PhysicalComponentCategory::Fiducial,PhysicalComponentCategory::Marking,PhysicalComponentCategory::Drawing,PhysicalComponentCategory::Other})categoryFilter->addItem(categoryName(value),int(value));filters->addWidget(search,1);filters->addWidget(faceFilter);filters->addWidget(categoryFilter);layout->addLayout(filters);auto*actions=new QHBoxLayout;auto*all=new QPushButton("Tout afficher",&dialog);auto*none=new QPushButton("Tout masquer",&dialog);auto*electrical=new QPushButton("Afficher les composants électriques",&dialog);actions->addWidget(all);actions->addWidget(none);actions->addWidget(electrical);actions->addStretch();layout->addLayout(actions);auto*table=new QTableWidget(int(board.components.size()),8,&dialog);table->setHorizontalHeaderLabels({"Afficher","Référence","Face","Package","Catégorie proposée","Catégorie retenue","Association actuelle","Avertissements"});table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);table->horizontalHeader()->setStretchLastSection(true);for(int row=0;row<table->rowCount();++row){const auto&component=board.components[std::size_t(row)];auto*shown=new QTableWidgetItem;shown->setFlags((shown->flags()|Qt::ItemIsUserCheckable)&~Qt::ItemIsEditable);shown->setCheckState(component.included?Qt::Checked:Qt::Unchecked);table->setItem(row,0,shown);for(const auto[col,text]:{std::pair{1,QString::fromStdString(component.reference)},{2,sideName(component.side)},{3,QString::fromStdString(component.packageName)},{4,categoryName(component.suggestedCategory)},{6,mappingName(service_.project(),board,QString::fromStdString(component.reference))},{7,QString::fromStdString(component.warnings.empty()?std::string{}:component.warnings.front())}}){auto*item=new QTableWidgetItem(text);item->setFlags(item->flags()&~Qt::ItemIsEditable);table->setItem(row,col,item);}auto*category=new QComboBox(table);for(const auto value:{PhysicalComponentCategory::Electrical,PhysicalComponentCategory::Mechanical,PhysicalComponentCategory::Fiducial,PhysicalComponentCategory::Marking,PhysicalComponentCategory::Drawing,PhysicalComponentCategory::Other})category->addItem(categoryName(value),int(value));category->setCurrentIndex(category->findData(int(component.category)));table->setCellWidget(row,5,category);}layout->addWidget(table,1);auto applyFilters=[=]{for(int row=0;row<table->rowCount();++row){const bool textOk=table->item(row,1)->text().contains(search->text(),Qt::CaseInsensitive)||table->item(row,3)->text().contains(search->text(),Qt::CaseInsensitive);const bool faceOk=faceFilter->currentIndex()==0||table->item(row,2)->text()==faceFilter->currentText();const bool categoryOk=categoryFilter->currentData().toInt()<0||qobject_cast<QComboBox*>(table->cellWidget(row,5))->currentData()==categoryFilter->currentData();table->setRowHidden(row,!(textOk&&faceOk&&categoryOk));}};connect(search,&QLineEdit::textChanged,&dialog,[=]{applyFilters();});connect(faceFilter,&QComboBox::currentIndexChanged,&dialog,[=]{applyFilters();});connect(categoryFilter,&QComboBox::currentIndexChanged,&dialog,[=]{applyFilters();});auto setChecks=[=](int mode){for(int row=0;row<table->rowCount();++row){const bool checked=mode==1||(mode==2&&qobject_cast<QComboBox*>(table->cellWidget(row,5))->currentData().toInt()==int(PhysicalComponentCategory::Electrical));table->item(row,0)->setCheckState(checked?Qt::Checked:Qt::Unchecked);}};connect(all,&QPushButton::clicked,&dialog,[=]{setChecks(1);});connect(none,&QPushButton::clicked,&dialog,[=]{setChecks(0);});connect(electrical,&QPushButton::clicked,&dialog,[=]{setChecks(2);});auto*buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dialog);layout->addWidget(buttons);connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);if(dialog.exec()!=QDialog::Accepted)return;std::vector<application::BoardComponentConfiguration>configuration;for(int row=0;row<table->rowCount();++row)configuration.push_back({table->item(row,1)->text().toStdString(),table->item(row,0)->checkState()==Qt::Checked,PhysicalComponentCategory(qobject_cast<QComboBox*>(table->cellWidget(row,5))->currentData().toInt())});const auto result=service_.configureBlockBoard(*activeBlock_,configuration);if(!result.operation.accepted){QMessageBox::warning(this,"Configuration",QString::fromStdString(result.operation.diagnostics.front().message));return;}if(!result.removedAssociations.empty()){QStringList values;for(const auto&value:result.removedAssociations)values<<QString::fromStdString(value);QMessageBox::information(this,"Associations supprimées","Les associations suivantes ont été supprimées :\n• "+values.join("\n• "));}projectChanged_();refresh(activeBlock_);}
}
