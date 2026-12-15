// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "presentation/schematic_items.h"

#include <QApplication>
#include <QFontMetricsF>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPathStroker>
#include <QStyleOptionGraphicsItem>

namespace pbt::presentation {

HierarchicalPortItem::HierarchicalPortItem(domain::PortDirection direction, QString name, QString rail, std::function<void(QPointF)> moved,bool warning,bool error)
 :direction_(direction),name_(std::move(name)),rail_(std::move(rail)),moved_(std::move(moved)),warning_(warning),error_(error){setFlags(ItemIsMovable|ItemIsSelectable|ItemIsFocusable);setToolTip(QString("%1 — %2 — rail %3%4").arg(name_,direction_==domain::PortDirection::Input?"Entrée":"Sortie",rail_,error_?" — direction incompatible":warning_?" — port inutilisé":""));}
QRectF HierarchicalPortItem::boundingRect()const{return direction_==domain::PortDirection::Input?QRectF(-194,-16,210,32):QRectF(-16,-16,210,32);}
void HierarchicalPortItem::paint(QPainter*p,const QStyleOptionGraphicsItem*,QWidget*){p->setRenderHint(QPainter::Antialiasing);const QColor teal=error_?QColor(196,55,55):warning_?QColor(224,145,25):QColor(22,139,142);p->setPen(QPen(railHighlighted_ ? QColor("#b037b7") : teal.darker(135), (isSelected() || railHighlighted_) ? 3 : 2));p->setBrush(teal);p->drawEllipse(QPointF(0,0),13,13);QPolygonF arrow;if(direction_==domain::PortDirection::Output)arrow<<QPointF(-6,-5)<<QPointF(6,0)<<QPointF(-6,5);else arrow<<QPointF(6,-5)<<QPointF(-6,0)<<QPointF(6,5);p->setPen(Qt::NoPen);p->setBrush(Qt::white);p->drawPolygon(arrow);p->setPen(QColor(25,35,45));QRectF text=direction_==domain::PortDirection::Input?QRectF(-194,-12,174,24):QRectF(20,-12,174,24);const auto label=direction_==domain::PortDirection::Input?QFontMetricsF(p->font()).elidedText(name_,Qt::ElideRight,text.width()):name_;p->drawText(text,(direction_==domain::PortDirection::Input?Qt::AlignRight:Qt::AlignLeft)|Qt::AlignVCenter,label);}
void HierarchicalPortItem::mousePressEvent(QGraphicsSceneMouseEvent*e){start_=pos();QGraphicsItem::mousePressEvent(e);}
void HierarchicalPortItem::mouseReleaseEvent(QGraphicsSceneMouseEvent*e){QGraphicsItem::mouseReleaseEvent(e);if(pos()!=start_&&moved_)moved_(pos());}
namespace {

QPen cosmeticPen(const QColor &color, qreal width = 1,
                 Qt::PenStyle style = Qt::SolidLine) {
  QPen pen(color, width, style);
  pen.setCosmetic(true);
  pen.setCapStyle(Qt::RoundCap);
  pen.setJoinStyle(Qt::RoundJoin);
  return pen;
}

QColor connectionColor(domain::EntityState state) {
  switch (state) {
  case domain::EntityState::Powered:
    return QColor("#2454a6");
  case domain::EntityState::Off:
    return QColor("#777d83");
  case domain::EntityState::Unpowered:
    return QColor("#6c65a8");
  case domain::EntityState::Error:
    return QColor("#c9343b");
  }
  return Qt::black;
}

QPainterPath orthogonalPreview(QPointF start, QPointF end) {
  QPainterPath path(start);
  const qreal middle = (start.x() + end.x()) / 2.0;
  path.lineTo(middle, start.y());
  path.lineTo(middle, end.y());
  path.lineTo(end);
  return path;
}

} // namespace

ConnectionGraphicsItem::ConnectionGraphicsItem(
    const QPainterPath &path, domain::EntityState state,
    bool connectionSelected, bool railSelected,
    std::function<void(QPointF)> addWaypoint,
    std::function<void(bool)> selected)
    : QGraphicsPathItem(path), state_(state),
      connectionSelected_(connectionSelected), railSelected_(railSelected),
      addWaypoint_(std::move(addWaypoint)), selected_(std::move(selected)) {
  setFlag(ItemIsSelectable);
  setPen(Qt::NoPen);
}

QPainterPath ConnectionGraphicsItem::shape() const {
  QPainterPathStroker stroker;
  stroker.setWidth(12);
  return stroker.createStroke(path());
}

void ConnectionGraphicsItem::paint(QPainter *painter,
                                   const QStyleOptionGraphicsItem *, QWidget *) {
  painter->setRenderHint(QPainter::Antialiasing);
  if (railSelected_)
    painter->strokePath(path(), cosmeticPen(QColor("#b037b7"), 8));
  else if (connectionSelected_)
    painter->strokePath(path(), cosmeticPen(QColor("#16a6c9"), 7));
  painter->strokePath(path(), cosmeticPen(connectionColor(state_), 3));
}

void ConnectionGraphicsItem::mousePressEvent(QGraphicsSceneMouseEvent *event) {
  selected_(event->modifiers().testFlag(Qt::ControlModifier));
  QGraphicsPathItem::mousePressEvent(event);
}

void ConnectionGraphicsItem::mouseDoubleClickEvent(
    QGraphicsSceneMouseEvent *event) {
  addWaypoint_(event->scenePos());
  event->accept();
}

PortGraphicsItem::PortGraphicsItem(
    domain::PortDirection direction, std::function<void(QPointF)> dropped,
    std::function<void(bool)> dragStateChanged)
    : direction_(direction), dropped_(std::move(dropped)),
      dragStateChanged_(std::move(dragStateChanged)) {
  setFlag(ItemIgnoresTransformations);
  setFlag(ItemIsFocusable);
  setAcceptedMouseButtons(Qt::LeftButton);
  setZValue(3);
}

QRectF PortGraphicsItem::boundingRect() const {
  if (!noConnect_)
    return {-8, -8, 16, 16};
  return direction_ == domain::PortDirection::Output
             ? QRectF{-8, -9, 40, 18} : QRectF{-32, -9, 40, 18};
}
void PortGraphicsItem::setNoConnect(bool marked) {
  prepareGeometryChange();
  noConnect_ = marked;
  update();
}
QPainterPath PortGraphicsItem::shape() const {
  QPainterPath path;
  if (noConnect_)
    path.addRect(boundingRect());
  else
    path.addEllipse(QRectF{-8, -8, 16, 16});
  return path;
}
void PortGraphicsItem::setCompatible(bool compatible) {
  compatible_ = compatible;
  update();
}
void PortGraphicsItem::paint(QPainter *painter,
                             const QStyleOptionGraphicsItem *, QWidget *) {
  painter->setRenderHint(QPainter::Antialiasing);
  painter->setBrush(QApplication::palette().base());
  painter->setPen(cosmeticPen(compatible_ ? QColor("#249447")
                                          : QApplication::palette().text().color(),
                                compatible_ ? 3 : 2));
  painter->drawEllipse(QRectF(-6, -6, 12, 12));
  if (noConnect_) {
    painter->drawLine(QPointF(-3, -3), QPointF(3, 3));
    painter->drawLine(QPointF(-3, 3), QPointF(3, -3));
    auto font = painter->font();
    font.setPixelSize(10);
    font.setBold(true);
    painter->setFont(font);
    const auto textBounds = direction_ == domain::PortDirection::Output
        ? QRectF{8, -8, 24, 16} : QRectF{-32, -8, 24, 16};
    painter->drawText(textBounds, Qt::AlignCenter, QStringLiteral("NC"));
    return;
  }
  QPainterPath chevron;
  const qreal offset = direction_ == domain::PortDirection::Input ? -1 : 1;
  chevron.moveTo(offset - 2, -3);
  chevron.lineTo(offset + 2, 0);
  chevron.lineTo(offset - 2, 3);
  painter->strokePath(chevron, cosmeticPen(compatible_ ? QColor("#249447")
                                                       : QApplication::palette().text().color(),
                                              1.5));
}
void PortGraphicsItem::mousePressEvent(QGraphicsSceneMouseEvent *event) {
  if (noConnect_) { event->accept(); return; }
  start_ = scenePos();
  setFocus();
  preview_ = scene()->addPath(QPainterPath(start_),
                              cosmeticPen(QColor("#249447"), 2,
                                          Qt::DashLine));
  dragStateChanged_(true);
  event->accept();
}
void PortGraphicsItem::mouseMoveEvent(QGraphicsSceneMouseEvent *event) {
  if (preview_)
    preview_->setPath(orthogonalPreview(start_, event->scenePos()));
  event->accept();
}
void PortGraphicsItem::mouseReleaseEvent(QGraphicsSceneMouseEvent *event) {
  if (noConnect_) { event->accept(); return; }
  if (preview_) {
    scene()->removeItem(preview_);
    delete preview_;
    preview_ = nullptr;
  }
  dragStateChanged_(false);
  dropped_(event->scenePos());
  event->accept();
}
void PortGraphicsItem::keyPressEvent(QKeyEvent *event) {
  if (event->key() == Qt::Key_Escape && preview_) {
    scene()->removeItem(preview_);
    delete preview_;
    preview_ = nullptr;
    dragStateChanged_(false);
    event->accept();
    return;
  }
  QGraphicsItem::keyPressEvent(event);
}

EndpointGraphicsItem::EndpointGraphicsItem(
    bool dangling, std::function<void(QPointF)> dropped,
    std::function<void(bool)> dragStateChanged)
    : dangling_(dangling), dropped_(std::move(dropped)),
      dragStateChanged_(std::move(dragStateChanged)) {
  setFlags(ItemIsMovable | ItemIsSelectable | ItemIgnoresTransformations);
  setZValue(5);
}
QRectF EndpointGraphicsItem::boundingRect() const { return {-8, -8, 16, 16}; }
QPainterPath EndpointGraphicsItem::shape() const {
  QPainterPath path;
  path.addEllipse(boundingRect());
  return path;
}
void EndpointGraphicsItem::paint(QPainter *painter,
                                 const QStyleOptionGraphicsItem *, QWidget *) {
  painter->setRenderHint(QPainter::Antialiasing);
  if (dangling_) {
    painter->setPen(cosmeticPen(QColor("#c9343b"), 2.5));
    painter->drawLine(QPointF(-6, -6), QPointF(6, 6));
    painter->drawLine(QPointF(-6, 6), QPointF(6, -6));
  } else {
    painter->setBrush(QApplication::palette().base());
    painter->setPen(cosmeticPen(QColor("#16a6c9"), 2.5));
    painter->drawEllipse(QRectF(-6, -6, 12, 12));
  }
}
void EndpointGraphicsItem::mousePressEvent(QGraphicsSceneMouseEvent *event) {
  start_ = pos();
  preview_ = scene()->addPath(QPainterPath(scenePos()),
                              cosmeticPen(QColor("#249447"), 2,
                                          Qt::DashLine));
  dragStateChanged_(true);
  QGraphicsItem::mousePressEvent(event);
}
void EndpointGraphicsItem::mouseMoveEvent(QGraphicsSceneMouseEvent *event) {
  QGraphicsItem::mouseMoveEvent(event);
  if (preview_)
    preview_->setPath(orthogonalPreview(start_, scenePos()));
}
void EndpointGraphicsItem::mouseReleaseEvent(QGraphicsSceneMouseEvent *event) {
  QGraphicsItem::mouseReleaseEvent(event);
  if (preview_) {
    scene()->removeItem(preview_);
    delete preview_;
    preview_ = nullptr;
  }
  dragStateChanged_(false);
  if (pos() != start_)
    dropped_(scenePos());
}

WaypointGraphicsItem::WaypointGraphicsItem(
    std::function<void(QPointF)> moved, std::function<void()> removed)
    : moved_(std::move(moved)), removed_(std::move(removed)) {
  setFlags(ItemIsMovable | ItemIsSelectable | ItemIgnoresTransformations);
  setZValue(4);
}
QRectF WaypointGraphicsItem::boundingRect() const { return {-7, -7, 14, 14}; }
QPainterPath WaypointGraphicsItem::shape() const {
  QPainterPath path;
  path.addPolygon(QPolygonF{{0, -6}, {6, 0}, {0, 6}, {-6, 0}});
  path.closeSubpath();
  return path;
}
void WaypointGraphicsItem::paint(QPainter *painter,
                                 const QStyleOptionGraphicsItem *, QWidget *) {
  painter->setRenderHint(QPainter::Antialiasing);
  painter->setBrush(QApplication::palette().base());
  painter->setPen(cosmeticPen(QColor("#16a6c9"), 2));
  painter->drawPath(shape());
}
void WaypointGraphicsItem::mousePressEvent(QGraphicsSceneMouseEvent *event) {
  dragStart_ = pos();
  QGraphicsItem::mousePressEvent(event);
}
void WaypointGraphicsItem::mouseReleaseEvent(QGraphicsSceneMouseEvent *event) {
  QGraphicsItem::mouseReleaseEvent(event);
  if (pos() != dragStart_)
    moved_(pos());
}
void WaypointGraphicsItem::mouseDoubleClickEvent(
    QGraphicsSceneMouseEvent *event) {
  removed_();
  event->accept();
}

RailLabelGraphicsItem::RailLabelGraphicsItem(
    QString label, QString tooltip, bool railSelected,
    std::function<void(QPointF)> moved, std::optional<bool> referenceOnLeft)
    : label_(std::move(label)), railSelected_(railSelected),
      referenceOnLeft_(referenceOnLeft), moved_(std::move(moved)) {
  QFont font = QApplication::font();
  font.setBold(true);
  const qreal width = QFontMetricsF(font).horizontalAdvance(label_) + 18;
  const auto labelWidth = std::max<qreal>(referenceOnLeft_ ? 48 : 42, width);
  if (referenceOnLeft_)
    setRect(-labelWidth / 2 + (*referenceOnLeft_ ? -20 : 20), -30, labelWidth, 40);
  else
    setRect(0, 0, labelWidth, 24);
  setFlags(ItemIsMovable | ItemIsSelectable);
  setPen(Qt::NoPen);
  setToolTip(std::move(tooltip));
  setZValue(4);
}
void RailLabelGraphicsItem::paint(QPainter *painter,
                                  const QStyleOptionGraphicsItem *option,
                                  QWidget *) {
  painter->setRenderHint(QPainter::Antialiasing);
  const bool dark = QApplication::palette().window().color().lightness() < 128;
  const QColor accent("#b037b7");
  painter->setBrush(dark ? QColor("#30343a") : QColor("#f4f6f8"));
  painter->setPen(QPen(
      railSelected_ || option->state.testFlag(QStyle::State_Selected)
          ? accent
          : QColor("#62676d"),
      railSelected_ || option->state.testFlag(QStyle::State_Selected) ? 3 : 1.5));
  if (referenceOnLeft_) {
    const qreal sign = *referenceOnLeft_ ? -1 : 1;
    const QPolygonF pennant{
        {sign * 8, 0}, {sign * 15, -7}, {sign * 25, -7},
        {sign * 32, 0}, {sign * 25, 7}, {sign * 15, 7}};
    painter->drawPolygon(pennant);
    painter->drawLine(QPointF(0, 0), QPointF(sign * 8, 0));
    painter->drawLine(QPointF(sign * 12, -2), QPointF(sign * 28, -2));
    painter->drawLine(QPointF(sign * 12, 2), QPointF(sign * 28, 2));
    QFont font = QApplication::font();
    font.setBold(true);
    painter->setFont(font);
    painter->setPen(QApplication::palette().text().color());
    painter->drawText(rect().adjusted(0, 0, 0, -19), Qt::AlignCenter, label_);
    return;
  }
  painter->drawRoundedRect(rect(), 6, 6);
  QFont font = QApplication::font();
  font.setBold(true);
  painter->setFont(font);
  painter->setPen(QApplication::palette().text().color());
  painter->drawText(rect().adjusted(8, 0, -8, 0),
                    Qt::AlignCenter | Qt::TextSingleLine, label_);
}
void RailLabelGraphicsItem::mousePressEvent(QGraphicsSceneMouseEvent *event) {
  start_ = pos();
  QGraphicsRectItem::mousePressEvent(event);
}
void RailLabelGraphicsItem::mouseReleaseEvent(QGraphicsSceneMouseEvent *event) {
  QGraphicsRectItem::mouseReleaseEvent(event);
  if (pos() != start_)
    moved_(pos());
}

} // namespace pbt::presentation
