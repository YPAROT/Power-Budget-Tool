// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once

#include <QGraphicsRectItem>
#include <QPixmap>

#include <functional>
#include <optional>

namespace pbt::presentation {

struct ContainerFrameContent {
  QString name;
  QPixmap icon;
  double inputPower{};
  double outputPower{};
  double lossPower{};
  std::optional<double> lossLimit;
};

class ContainerFrameItem final : public QGraphicsRectItem {
public:
  static constexpr qreal HeaderHeight = 48.0;
  static constexpr qreal TopReservation = 58.0;
  static constexpr qreal MinimumHeaderWidth = 220.0;
  static constexpr qreal MaximumHeaderWidth = 380.0;

  ContainerFrameItem(const QRectF &bounds, ContainerFrameContent content,
                     std::function<void()> toggled,
                     std::function<void(QPointF)> moved = {});

  QRectF headerRect() const;
  QString displayedName() const;
  bool hasWarning() const;

protected:
  void paint(QPainter *painter, const QStyleOptionGraphicsItem *option,
             QWidget *widget) override;
  void mousePressEvent(QGraphicsSceneMouseEvent *) override;
  void mouseMoveEvent(QGraphicsSceneMouseEvent *) override;
  void mouseReleaseEvent(QGraphicsSceneMouseEvent *) override;
  void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override;

private:
  qreal naturalHeaderWidth() const;
  QString powerSummary() const;

  ContainerFrameContent content_;
  std::function<void()> toggled_;
  std::function<void(QPointF)> moved_;
  QPointF dragStart_;
  bool dragging_{};
};

} // namespace pbt::presentation
