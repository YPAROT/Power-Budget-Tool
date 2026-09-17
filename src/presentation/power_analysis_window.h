#pragma once

#include "application/project_service.h"

#include <QDialog>
#include <map>
#include <optional>

class QComboBox;
class QGraphicsScene;
class QGraphicsView;
class QLabel;
class QTreeWidget;
class QTreeWidgetItem;

namespace pbt::presentation {

class PowerAnalysisWindow final : public QDialog {
public:
    explicit PowerAnalysisWindow(application::ProjectService&, QWidget* parent = nullptr);
    void refresh(std::optional<domain::ScenarioId> initialScenario = std::nullopt,
                 std::optional<domain::ProfileId> initialProfile = std::nullopt);

private:
    void rebuildSelectors();
    void rebuildSeries();
    void rebuildChart();
    void changeSeries(QTreeWidgetItem*, int column);
    void exportXlsx();
    domain::PowerSeriesStyle styleFor(const domain::PowerSeriesKey&) const;
    QString seriesName(const domain::PowerSeriesKey&) const;
    double seriesValue(const domain::PowerSeriesKey&, const domain::AnalysisResult&) const;
    std::optional<double> seriesLimit(const domain::PowerSeriesKey&) const;

    application::ProjectService& service_;
    QComboBox* scenarioSelector_{};
    QComboBox* profileSelector_{};
    QTreeWidget* seriesTree_{};
    QGraphicsScene* chartScene_{};
    QGraphicsView* chartView_{};
    QLabel* violations_{};
    std::map<QTreeWidgetItem*,domain::PowerSeriesKey> itemKeys_;
    std::optional<domain::ScenarioId> scenario_;
    std::optional<domain::ProfileId> profile_;
    bool rebuilding_{};
};

} // namespace pbt::presentation
