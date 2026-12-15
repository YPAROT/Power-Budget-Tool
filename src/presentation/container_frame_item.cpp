// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "presentation/container_frame_item.h"

#include <QApplication>
#include <QFontMetricsF>
#include <QGraphicsSceneMouseEvent>
#include <QPainter>
#include <QStyleOptionGraphicsItem>

#include <algorithm>
#include <cmath>
#include <utility>

namespace pbt::presentation {
namespace {

constexpr qreal inset = 8.0;
constexpr qreal iconSize = 24.0;
constexpr qreal badgeWidth = 112.0;

QString watts(double value) {
  if (std::abs(value) < 0.00005)
    return QStringLiteral("0 W");
  return QStringLiteral("%1 W").arg(value, 0, 'g', 4);
}

void drawWarningSymbol(QPainter &painter, const QRectF &area) {
  painter.save();
  QPen pen(painter.pen());
  pen.setWidthF(1.5);
  pen.setCapStyle(Qt::RoundCap);
  pen.setJoinStyle(Qt::RoundJoin);
  painter.setPen(pen);
  const QPointF center = area.center();
  const QPolygonF triangle{center + QPointF(0, -6),
                           center + QPointF(-6, 5),
                           center + QPointF(6, 5)};
  painter.drawPolygon(triangle);
  painter.drawLine(center + QPointF(0, -2), center + QPointF(0, 2));
  painter.drawPoint(center + QPointF(0, 4));
  painter.restore();
}

} // namespace

ContainerFrameItem::ContainerFrameItem(const QRectF &bounds,
                                       ContainerFrameContent content,
                                       std::function<void()> toggled,
                                       std::function<void(QPointF)> moved)
    : QGraphicsRectItem(bounds), content_(std::move(content)),
      toggled_(std::move(toggled)), moved_(std::move(moved)) {
  setFlag(ItemIsSelectable);
  setPen(Qt::NoPen);
  QString tooltip = content_.name;
  if (hasWarning())
    tooltip += QStringLiteral("\nPertes : %1\nLimite : %2")
                   .arg(watts(content_.lossPower), watts(*content_.lossLimit));
  setToolTip(tooltip);
}

qreal ContainerFrameItem::naturalHeaderWidth() const {
  QFont nameFont = QApplication::font();
  nameFont.setBold(true);
  const qreal nameWidth = QFontMetricsF(nameFont).horizontalAdvance(content_.name);
  QFont metricFont = QApplication::font();
  metricFont.setPointSizeF(std::max(7.0, metricFont.pointSizeF() - 1.0));
  const qreal metricWidth =
      QFontMetricsF(metricFont).horizontalAdvance(powerSummary());
  const qreal titleWidth = inset + iconSize + 8 + nameWidth + 12 +
                           (hasWarning() ? badgeWidth + 8 : 0);
  return std::max(MinimumHeaderWidth,
                  std::max(titleWidth, metricWidth + 2 * inset));
}

QRectF ContainerFrameItem::headerRect() const {
  const qreal available = std::max<qreal>(0, rect().width() - 2 * inset);
  const qreal maximum = std::min(MaximumHeaderWidth, available);
  const qreal width = std::min(std::max(MinimumHeaderWidth,
                                       naturalHeaderWidth()),
                               maximum);
  return {rect().left() + inset, rect().top() + 5, width, HeaderHeight};
}

QString ContainerFrameItem::displayedName() const {
  QFont font = QApplication::font();
  font.setBold(true);
  const qreal reserved = inset + iconSize + 8 + 10 +
                         (hasWarning() ? badgeWidth + 8 : 0);
  const qreal width = std::max<qreal>(0, headerRect().width() - reserved);
  return QFontMetricsF(font).elidedText(content_.name, Qt::ElideRight,
                                       static_cast<int>(width));
}

bool ContainerFrameItem::hasWarning() const {
  return content_.lossLimit && content_.lossPower > *content_.lossLimit;
}

QString ContainerFrameItem::powerSummary() const {
  return QStringLiteral("Pin %1  ·  Pout %2  ·  Pertes %3")
      .arg(watts(content_.inputPower), watts(content_.outputPower),
           watts(content_.lossPower));
}

void ContainerFrameItem::paint(QPainter *painter,
                               const QStyleOptionGraphicsItem *option,
                               QWidget *) {
  painter->setRenderHint(QPainter::Antialiasing);
  const QPalette palette = QApplication::palette();
  const bool dark = palette.window().color().lightness() < 128;
  const QColor neutralBorder = dark ? QColor("#92979d") : QColor("#62676d");
  const QColor warning = QColor("#d97800");
  const QColor border = hasWarning() ? warning : neutralBorder;

  QPen framePen(border, hasWarning() ? 3.0 : 2.0, Qt::DashLine);
  if (option->state.testFlag(QStyle::State_Selected))
    framePen.setWidthF(framePen.widthF() + 1.5);
  painter->setPen(framePen);
  painter->setBrush(Qt::NoBrush);
  painter->drawRoundedRect(rect(), 4, 4);

  const QRectF header = headerRect();
  painter->setPen(QPen(border, option->state.testFlag(QStyle::State_Selected)
                                  ? 2.5
                                  : 1.5));
  painter->setBrush(hasWarning()
                        ? (dark ? QColor("#4b371c") : QColor("#fff0d5"))
                        : palette.window().color());
  painter->drawRoundedRect(header, 4, 4);

  painter->drawPixmap(
      QRectF(header.left() + inset, header.top() + 6, iconSize, iconSize)
          .toRect(),
      content_.icon);

  const qreal textLeft = header.left() + inset + iconSize + 8;
  const qreal badgeLeft = hasWarning() ? header.right() - badgeWidth - 7
                                       : header.right() - 7;
  QFont nameFont = QApplication::font();
  nameFont.setBold(true);
  painter->setFont(nameFont);
  painter->setPen(palette.windowText().color());
  painter->drawText(QRectF(textLeft, header.top() + 4,
                           std::max<qreal>(0, badgeLeft - textLeft - 5), 20),
                    Qt::AlignLeft | Qt::AlignVCenter, displayedName());

  QFont metricFont = QApplication::font();
  metricFont.setPointSizeF(std::max(7.0, metricFont.pointSizeF() - 1.0));
  painter->setFont(metricFont);
  painter->setPen(palette.windowText().color().lighter(dark ? 130 : 85));
  painter->drawText(header.adjusted(inset, 24, -inset, -2),
                    Qt::AlignLeft | Qt::AlignVCenter, powerSummary());

  if (hasWarning()) {
    const QRectF badge(header.right() - badgeWidth - 7, header.top() + 5,
                       badgeWidth, 20);
    painter->setPen(Qt::NoPen);
    painter->setBrush(warning);
    painter->drawRoundedRect(badge, 7, 7);
    painter->setPen(Qt::white);
    drawWarningSymbol(*painter,
                      {badge.left() + 5, badge.top() + 3, 14, 14});
    QFont badgeFont = QApplication::font();
    badgeFont.setBold(true);
    badgeFont.setPointSizeF(6.5);
    painter->setFont(badgeFont);
    painter->drawText(badge.adjusted(23, 0, -3, 0),
                      Qt::AlignLeft | Qt::AlignVCenter,
                      QStringLiteral("AVERTISSEMENT"));
  }
}

void ContainerFrameItem::mousePressEvent(QGraphicsSceneMouseEvent *event) {
  dragStart_ = pos();
  dragging_ = moved_ && event->button() == Qt::LeftButton &&
              headerRect().contains(event->pos());
  QGraphicsRectItem::mousePressEvent(event);
}

void ContainerFrameItem::mouseMoveEvent(QGraphicsSceneMouseEvent *event) {
  if (dragging_) {
    setPos(dragStart_ + event->scenePos() - event->buttonDownScenePos(Qt::LeftButton));
    event->accept();
    return;
  }
  QGraphicsRectItem::mouseMoveEvent(event);
}

void ContainerFrameItem::mouseReleaseEvent(QGraphicsSceneMouseEvent *event) {
  QGraphicsRectItem::mouseReleaseEvent(event);
  const auto delta = pos() - dragStart_;
  if (std::exchange(dragging_, false) && !delta.isNull())
    moved_(delta);
}

void ContainerFrameItem::mouseDoubleClickEvent(
    QGraphicsSceneMouseEvent *event) {
  event->accept();
  toggled_();
}

} // namespace pbt::presentation
