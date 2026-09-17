#include "presentation/main_window.h"

#include "persistence/json_project_store.h"

#include <QCheckBox>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGraphicsItem>
#include <QGraphicsRectItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsTextItem>
#include <QGraphicsView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainterPath>
#include <QPushButton>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>

#include <functional>
#include <map>
#include <type_traits>

namespace pbt::presentation {
namespace {

using namespace domain;

class ComponentItem final : public QGraphicsRectItem {
public:
    explicit ComponentItem(std::function<void(QPointF)> moved)
        : QGraphicsRectItem(0, 0, 150, 78), moved_(std::move(moved)) {
        setFlags(ItemIsMovable | ItemIsSelectable);
    }

protected:
    void mousePressEvent(QGraphicsSceneMouseEvent* event) override {
        dragStart_ = pos();
        QGraphicsRectItem::mousePressEvent(event);
    }

    void mouseReleaseEvent(QGraphicsSceneMouseEvent* event) override {
        QGraphicsRectItem::mouseReleaseEvent(event);
        if (pos() != dragStart_) {
            moved_(pos());
        }
    }

private:
    std::function<void(QPointF)> moved_;
    QPointF dragStart_;
};

QString componentTypeName(const ComponentSpec& spec) {
    return std::visit([](const auto& value) {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, SourceSpec>) return QString("SOURCE");
        if constexpr (std::is_same_v<T, ConstantPowerLoadSpec>) return QString("CHARGE");
        if constexpr (std::is_same_v<T, LinearConverterSpec>) return QString("CV LINÉAIRE");
        if constexpr (std::is_same_v<T, FixedEfficiencyConverterSpec>) return QString("CV RENDEMENT");
        return QString("CV COURBE");
    }, spec);
}

QString firstDiagnostic(const OperationResult& result) {
    return result.diagnostics.empty()
        ? QString("Modification refusée")
        : QString::fromStdString(result.diagnostics.front().message);
}

} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle("Power Budget Tool V2");
    resize(1200, 720);
    service_.bootstrapProject().name = "Nouveau projet";

    scene_ = new QGraphicsScene(this);
    view_ = new QGraphicsView(scene_, this);
    view_->setRenderHint(QPainter::Antialiasing);
    setCentralWidget(view_);
    connect(scene_, &QGraphicsScene::selectionChanged, this, [this] { updateInspectorFromSelection(); });

    status_ = new QLabel(this);
    statusBar()->addWidget(status_);

    auto* fileMenu = menuBar()->addMenu("Fichier");
    fileMenu->addAction("Ouvrir", QKeySequence::Open, this, [this] { open(); });
    fileMenu->addAction("Sauvegarder", QKeySequence::Save, this, [this] { save(); });
    auto* editMenu = menuBar()->addMenu("Édition");
    editMenu->addAction("Annuler", QKeySequence::Undo, this, [this] {
        if (service_.undo()) refreshScene();
    });
    editMenu->addAction("Rétablir", QKeySequence::Redo, this, [this] {
        if (service_.redo()) refreshScene();
    });

    auto* toolbar = addToolBar("Schéma");
    toolbar->addAction("Source", this, [this] { addSource(); });
    toolbar->addAction("Charge", this, [this] { addLoad(); });
    toolbar->addAction("CV linéaire", this, [this] { addLinear(); });
    toolbar->addAction("CV rendement", this, [this] { addFixedEfficiency(); });
    toolbar->addAction("CV courbe", this, [this] { addEfficiencyCurve(); });
    toolbar->addSeparator();
    toolbar->addAction("Connecter", this, [this] { connectSelection(); });
    toolbar->addAction("Calculer", this, [this] { calculate(); });

    auto* inspectorDock = new QDockWidget("Propriétés", this);
    auto* inspector = new QWidget(inspectorDock);
    auto* form = new QFormLayout(inspector);
    inspectorTitle_ = new QLabel("Aucun composant sélectionné", inspector);
    inspectorTitle_->setWordWrap(true);
    nameEdit_ = new QLineEdit(inspector);
    enabledEdit_ = new QCheckBox("Composant actif", inspector);
    primaryLabel_ = new QLabel(inspector);
    primaryEdit_ = new QDoubleSpinBox(inspector);
    secondaryLabel_ = new QLabel(inspector);
    secondaryEdit_ = new QDoubleSpinBox(inspector);
    inspectorHint_ = new QLabel(inspector);
    inspectorHint_->setWordWrap(true);
    applyButton_ = new QPushButton("Appliquer", inspector);
    for (auto* editor : {primaryEdit_, secondaryEdit_}) {
        editor->setDecimals(6);
        editor->setRange(-1.0e9, 1.0e9);
    }
    form->addRow(inspectorTitle_);
    form->addRow("Nom", nameEdit_);
    form->addRow(enabledEdit_);
    form->addRow(primaryLabel_, primaryEdit_);
    form->addRow(secondaryLabel_, secondaryEdit_);
    form->addRow(inspectorHint_);
    form->addRow(applyButton_);
    inspectorDock->setWidget(inspector);
    addDockWidget(Qt::RightDockWidgetArea, inspectorDock);
    connect(applyButton_, &QPushButton::clicked, this, [this] { applyInspector(); });
    clearInspector();
    refreshScene();
}

void MainWindow::addSource() {
    bool ok;
    const auto name = QInputDialog::getText(this, "Source", "Nom", QLineEdit::Normal, "Source", &ok);
    if (!ok) return;
    const auto voltage = QInputDialog::getDouble(this, "Source", "Tension (V)", 28, -10000, 10000, 3, &ok);
    if (!ok || voltage == 0) return;
    auto component = makeSource(name.toStdString(), {voltage});
    const auto id = component.id;
    service_.mutate([&](Project& project) {
        auto result = project.schematic.addComponent(component);
        if (result.accepted) project.presentation.components[id] = {{40.0 + placementIndex_ * 20.0, 80.0}};
        return result;
    });
    ++placementIndex_;
    refreshScene();
}

void MainWindow::addLoad() {
    bool ok;
    const auto name = QInputDialog::getText(this, "Charge", "Nom", QLineEdit::Normal, "Charge", &ok);
    if (!ok) return;
    const auto power = QInputDialog::getDouble(this, "Charge", "Puissance (W)", 1, 0, 1e9, 3, &ok);
    if (!ok) return;
    auto component = makeLoad(name.toStdString(), {power});
    const auto id = component.id;
    service_.mutate([&](Project& project) {
        auto result = project.schematic.addComponent(component);
        if (result.accepted) project.presentation.components[id] = {{400.0 + placementIndex_ * 20.0, 80.0}};
        return result;
    });
    ++placementIndex_;
    refreshScene();
}

void MainWindow::addLinear() {
    bool ok;
    const auto name = QInputDialog::getText(this, "Convertisseur linéaire", "Nom", QLineEdit::Normal, "Linear CV", &ok);
    if (!ok) return;
    const auto voltage = QInputDialog::getDouble(this, "Convertisseur linéaire", "Tension de sortie (V)", 5, -10000, 10000, 3, &ok);
    if (!ok || voltage == 0) return;
    auto component = makeLinearConverter(name.toStdString(), {voltage});
    const auto id = component.id;
    service_.mutate([&](Project& project) {
        auto result = project.schematic.addComponent(component);
        if (result.accepted) project.presentation.components[id] = {{220.0 + placementIndex_ * 20.0, 180.0}};
        return result;
    });
    ++placementIndex_;
    refreshScene();
}

void MainWindow::addFixedEfficiency() {
    bool ok;
    const auto name = QInputDialog::getText(this, "Convertisseur à rendement", "Nom", QLineEdit::Normal, "DC/DC", &ok);
    if (!ok) return;
    const auto voltage = QInputDialog::getDouble(this, "Convertisseur à rendement", "Tension de sortie (V)", 5, -10000, 10000, 3, &ok);
    if (!ok || voltage == 0) return;
    const auto efficiency = QInputDialog::getDouble(this, "Convertisseur à rendement", "Rendement (%)", 90, 0.01, 100, 2, &ok);
    if (!ok) return;
    auto component = makeFixedEfficiencyConverter(name.toStdString(), {voltage}, {efficiency / 100.0});
    const auto id = component.id;
    service_.mutate([&](Project& project) {
        auto result = project.schematic.addComponent(component);
        if (result.accepted) project.presentation.components[id] = {{220.0 + placementIndex_ * 20.0, 280.0}};
        return result;
    });
    ++placementIndex_;
    refreshScene();
}

void MainWindow::addEfficiencyCurve() {
    bool ok;
    const auto name = QInputDialog::getText(this, "Convertisseur à courbe", "Nom", QLineEdit::Normal, "DC/DC curve", &ok);
    if (!ok) return;
    const auto voltage = QInputDialog::getDouble(this, "Convertisseur à courbe", "Tension de sortie (V)", 5, -10000, 10000, 3, &ok);
    if (!ok || voltage == 0) return;
    const auto efficiency = QInputDialog::getDouble(this, "Convertisseur à courbe", "Rendement nominal (%)", 90, 0.01, 100, 2, &ok);
    if (!ok) return;
    std::vector<EfficiencyPoint> curve{{{0}, {efficiency / 100.0}}, {{100}, {efficiency / 100.0}}};
    auto component = makeEfficiencyCurveConverter(name.toStdString(), {voltage}, std::move(curve));
    const auto id = component.id;
    service_.mutate([&](Project& project) {
        auto result = project.schematic.addComponent(component);
        if (result.accepted) project.presentation.components[id] = {{220.0 + placementIndex_ * 20.0, 380.0}};
        return result;
    });
    ++placementIndex_;
    refreshScene();
}

void MainWindow::connectSelection() {
    const auto selected = scene_->selectedItems();
    if (selected.size() != 2) {
        QMessageBox::information(this, "Connexion", "Sélectionne exactement deux composants.");
        return;
    }
    ComponentId first{selected[0]->data(0).toString().toStdString()};
    ComponentId second{selected[1]->data(0).toString().toStdString()};
    const auto& components = service_.project().schematic.components();
    const auto validDirection = [&](const auto& from, const auto& to) {
        return components.at(from).output && components.at(to).input;
    };
    ComponentId from = first;
    ComponentId to = second;
    if (!validDirection(from, to)) {
        from = second;
        to = first;
    }
    if (!validDirection(from, to)) {
        QMessageBox::warning(this, "Connexion", "Il faut sélectionner un producteur et un consommateur.");
        return;
    }
    auto net = makeNet(components.at(from).name + " rail");
    const auto producer = *components.at(from).output;
    const auto consumer = *components.at(to).input;
    const auto result = service_.mutate([&](Project& project) {
        auto operation = project.schematic.addNet(net);
        if (operation.accepted) operation = project.schematic.connectProducer(net.id, producer);
        if (operation.accepted) operation = project.schematic.connectConsumer(net.id, consumer);
        return operation;
    });
    if (!result.accepted) QMessageBox::warning(this, "Connexion", firstDiagnostic(result));
    refreshScene();
}

void MainWindow::updatePosition(const ComponentId& id, double x, double y) {
    service_.mutate([&](Project& project) {
        project.presentation.components[id] = {{x, y}};
        return OperationResult{};
    });
    QTimer::singleShot(0, this, [this] { refreshScene(); });
}

void MainWindow::refreshScene() {
    const auto selectedId = inspectedComponent_;
    scene_->clear();
    const auto result = service_.analyze();
    std::map<ComponentId, QGraphicsItem*> items;
    for (const auto& [id, component] : service_.project().schematic.components()) {
        const auto componentResult = result.components.at(id);
        const auto state = componentResult.state;
        const QColor color = state == EntityState::Off ? QColor("#dddddd")
            : state == EntityState::Unpowered ? QColor("#ffd6d6")
            : state == EntityState::Error ? QColor("#ffaaaa") : QColor("#dceeff");
        auto* item = new ComponentItem([this, id](QPointF position) {
            updatePosition(id, position.x(), position.y());
        });
        item->setPen(QPen(state == EntityState::Error ? Qt::red : Qt::black, 2));
        item->setBrush(color);
        item->setData(0, QString::fromStdString(id.value()));
        if (const auto layout = service_.project().presentation.components.find(id);
            layout != service_.project().presentation.components.end()) {
            item->setPos(layout->second.position.x, layout->second.position.y);
        }
        scene_->addItem(item);
        auto* text = scene_->addText(QString("%1\n%2\nPin %3 W  Pout %4 W\nPertes %5 W")
            .arg(componentTypeName(component.spec), QString::fromStdString(component.name))
            .arg(componentResult.input.value, 0, 'g', 4)
            .arg(componentResult.output.value, 0, 'g', 4)
            .arg(componentResult.loss.value, 0, 'g', 4));
        text->setParentItem(item);
        text->setPos(8, 4);
        if (component.input) {
            auto* port = scene_->addEllipse(-5, 34, 10, 10, QPen(Qt::black), QBrush(Qt::white));
            port->setParentItem(item);
        }
        if (component.output) {
            auto* port = scene_->addEllipse(145, 34, 10, 10, QPen(Qt::black), QBrush(Qt::white));
            port->setParentItem(item);
        }
        items[id] = item;
    }

    for (const auto& [netId, net] : service_.project().schematic.nets()) {
        Q_UNUSED(netId);
        if (!net.producer) continue;
        const auto producer = service_.project().schematic.ports().find(*net.producer);
        if (producer == service_.project().schematic.ports().end() || !items.contains(producer->second.owner)) continue;
        auto start = items[producer->second.owner]->sceneBoundingRect().center();
        start.setX(items[producer->second.owner]->sceneBoundingRect().right());
        for (const auto& consumerId : net.consumers) {
            const auto consumer = service_.project().schematic.ports().find(consumerId);
            if (consumer == service_.project().schematic.ports().end() || !items.contains(consumer->second.owner)) continue;
            auto end = items[consumer->second.owner]->sceneBoundingRect().center();
            end.setX(items[consumer->second.owner]->sceneBoundingRect().left());
            QPainterPath path(start);
            const auto middle = (start.x() + end.x()) / 2;
            path.lineTo(middle, start.y());
            path.lineTo(middle, end.y());
            path.lineTo(end);
            auto* connection = scene_->addPath(path, QPen(Qt::darkBlue, 2));
            connection->setZValue(-1);
        }
    }

    if (selectedId && items.contains(*selectedId)) {
        items[*selectedId]->setSelected(true);
        showComponentInInspector(*selectedId);
    } else {
        clearInspector();
    }
    const auto status = result.status == AnalysisStatus::Incomplete ? "Incomplet"
        : result.status == AnalysisStatus::Warning ? "Warning" : "Valide";
    status_->setText(QString("%1 — %2 W — pertes %3 W")
                         .arg(status)
                         .arg(result.totalSourcePower.value)
                         .arg(result.globalLoss.value));
}

void MainWindow::updateInspectorFromSelection() {
    const auto selected = scene_->selectedItems();
    if (selected.size() != 1 || selected.front()->data(0).toString().isEmpty()) {
        clearInspector();
        return;
    }
    showComponentInInspector(ComponentId{selected.front()->data(0).toString().toStdString()});
}

void MainWindow::showComponentInInspector(const ComponentId& id) {
    const auto component = service_.project().schematic.components().find(id);
    if (component == service_.project().schematic.components().end()) {
        clearInspector();
        return;
    }
    inspectedComponent_ = id;
    const auto& value = component->second;
    inspectorTitle_->setText(componentTypeName(value.spec));
    nameEdit_->setText(QString::fromStdString(value.name));
    enabledEdit_->setChecked(value.enabled);
    primaryEdit_->setRange(-1.0e9, 1.0e9);
    secondaryEdit_->setRange(-1.0e9, 1.0e9);
    secondaryLabel_->show();
    secondaryEdit_->show();
    inspectorHint_->clear();
    std::visit([&](const auto& spec) {
        using T = std::decay_t<decltype(spec)>;
        if constexpr (std::is_same_v<T, SourceSpec>) {
            primaryLabel_->setText("Tension de sortie (V)");
            primaryEdit_->setValue(spec.outputVoltage.value);
            secondaryLabel_->hide(); secondaryEdit_->hide();
        } else if constexpr (std::is_same_v<T, ConstantPowerLoadSpec>) {
            primaryLabel_->setText("Puissance demandée (W)");
            primaryEdit_->setRange(0, 1.0e9);
            primaryEdit_->setValue(spec.requestedPower.value);
            secondaryLabel_->hide(); secondaryEdit_->hide();
        } else if constexpr (std::is_same_v<T, LinearConverterSpec>) {
            primaryLabel_->setText("Tension de sortie (V)");
            primaryEdit_->setValue(spec.outputVoltage.value);
            secondaryLabel_->hide(); secondaryEdit_->hide();
        } else if constexpr (std::is_same_v<T, FixedEfficiencyConverterSpec>) {
            primaryLabel_->setText("Tension de sortie (V)");
            primaryEdit_->setValue(spec.outputVoltage.value);
            secondaryLabel_->setText("Rendement (%)");
            secondaryEdit_->setRange(0, 100);
            secondaryEdit_->setValue(spec.efficiency.value * 100.0);
        } else {
            primaryLabel_->setText("Tension de sortie (V)");
            primaryEdit_->setValue(spec.outputVoltage.value);
            secondaryLabel_->hide(); secondaryEdit_->hide();
            inspectorHint_->setText("L’édition détaillée de la courbe de rendement sera ajoutée dans une étape dédiée.");
        }
    }, value.spec);
    nameEdit_->setEnabled(true);
    enabledEdit_->setEnabled(true);
    primaryEdit_->setEnabled(true);
    secondaryEdit_->setEnabled(true);
    applyButton_->setEnabled(true);
}

void MainWindow::clearInspector() {
    inspectedComponent_.reset();
    inspectorTitle_->setText("Aucun composant sélectionné");
    nameEdit_->clear();
    enabledEdit_->setChecked(false);
    primaryLabel_->setText("Paramètre");
    primaryEdit_->setValue(0);
    secondaryLabel_->hide();
    secondaryEdit_->hide();
    inspectorHint_->clear();
    nameEdit_->setEnabled(false);
    enabledEdit_->setEnabled(false);
    primaryEdit_->setEnabled(false);
    applyButton_->setEnabled(false);
}

void MainWindow::applyInspector() {
    if (!inspectedComponent_) return;
    const auto found = service_.project().schematic.components().find(*inspectedComponent_);
    if (found == service_.project().schematic.components().end()) return;
    auto component = found->second;
    component.name = nameEdit_->text().toStdString();
    component.enabled = enabledEdit_->isChecked();
    std::visit([&](auto& spec) {
        using T = std::decay_t<decltype(spec)>;
        if constexpr (std::is_same_v<T, ConstantPowerLoadSpec>) {
            spec.requestedPower = {primaryEdit_->value()};
        } else {
            spec.outputVoltage = {primaryEdit_->value()};
            if constexpr (std::is_same_v<T, FixedEfficiencyConverterSpec>) {
                spec.efficiency = {secondaryEdit_->value() / 100.0};
            }
        }
    }, component.spec);
    const auto result = service_.updateComponent(std::move(component));
    if (!result.accepted) {
        QMessageBox::warning(this, "Propriétés", firstDiagnostic(result));
        return;
    }
    refreshScene();
}

void MainWindow::calculate() {
    refreshScene();
}

void MainWindow::save() {
    if (currentFile_.isEmpty()) {
        currentFile_ = QFileDialog::getSaveFileName(this, "Sauvegarder", {}, "Power Budget (*.pbt.json)");
    }
    if (currentFile_.isEmpty()) return;
    QString error;
    if (!persistence::JsonProjectStore::save(service_.project(), currentFile_, &error)) {
        QMessageBox::critical(this, "Sauvegarde", error);
    }
}

void MainWindow::open() {
    const auto file = QFileDialog::getOpenFileName(this, "Ouvrir", {}, "Power Budget (*.pbt.json)");
    if (file.isEmpty()) return;
    auto result = persistence::JsonProjectStore::load(file);
    if (!result.project) {
        QMessageBox::critical(this, "Ouverture", result.error);
        return;
    }
    service_.replaceProject(std::move(*result.project));
    currentFile_ = file;
    inspectedComponent_.reset();
    refreshScene();
}

} // namespace pbt::presentation
