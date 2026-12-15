// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once

#include "domain/model.h"

#include <QGraphicsItem>
#include <QGraphicsPathItem>
#include <QGraphicsRectItem>

#include <functional>

namespace pbt::presentation {

class ConnectionGraphicsItem final : public QGraphicsPathItem {
public:
  ConnectionGraphicsItem(const QPainterPath &, domain::EntityState,
                         bool connectionSelected, bool railSelected,
                         std::function<void(QPointF)> addWaypoint,
                         std::function<void(bool)> selected);

  QPainterPath shape() const override;

protected:
  void paint(QPainter *, const QStyleOptionGraphicsItem *, QWidget *) override;
  void mousePressEvent(QGraphicsSceneMouseEvent *) override;
  void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *) override;

private:
  domain::EntityState state_;
  bool connectionSelected_{};
  bool railSelected_{};
  std::function<void(QPointF)> addWaypoint_;
  std::function<void(bool)> selected_;
};

class PortGraphicsItem final : public QGraphicsItem {
public:
  PortGraphicsItem(domain::PortDirection,
                   std::function<void(QPointF)> dropped,
                   std::function<void(bool)> dragStateChanged);

  QRectF boundingRect() const override;
  QPainterPath shape() const override;
  void setCompatible(bool);
  void setNoConnect(bool);

protected:
  void paint(QPainter *, const QStyleOptionGraphicsItem *, QWidget *) override;
  void mousePressEvent(QGraphicsSceneMouseEvent *) override;
  void mouseMoveEvent(QGraphicsSceneMouseEvent *) override;
  void mouseReleaseEvent(QGraphicsSceneMouseEvent *) override;
  void keyPressEvent(QKeyEvent *) override;

private:
  domain::PortDirection direction_;
  bool compatible_{};
  bool noConnect_{};
  std::function<void(QPointF)> dropped_;
  std::function<void(bool)> dragStateChanged_;
  QPointF start_;
  QGraphicsPathItem *preview_{};
};

class HierarchicalPortItem final : public QGraphicsItem {
public:
  HierarchicalPortItem(domain::PortDirection, QString name, QString rail,
                       std::function<void(QPointF)> moved, bool warning=false,
                       bool error=false);
  void setRailHighlighted(bool highlighted) { railHighlighted_ = highlighted; update(); }
  QRectF boundingRect() const override;
protected:
  void paint(QPainter *, const QStyleOptionGraphicsItem *, QWidget *) override;
  void mousePressEvent(QGraphicsSceneMouseEvent *) override;
  void mouseReleaseEvent(QGraphicsSceneMouseEvent *) override;
private:
  domain::PortDirection direction_; QString name_,rail_; std::function<void(QPointF)> moved_; QPointF start_; bool warning_{},error_{},railHighlighted_{};
};

class EndpointGraphicsItem final : public QGraphicsItem {
public:
  EndpointGraphicsItem(bool dangling, std::function<void(QPointF)> dropped,
                       std::function<void(bool)> dragStateChanged);
  QRectF boundingRect() const override;
  QPainterPath shape() const override;

protected:
  void paint(QPainter *, const QStyleOptionGraphicsItem *, QWidget *) override;
  void mousePressEvent(QGraphicsSceneMouseEvent *) override;
  void mouseMoveEvent(QGraphicsSceneMouseEvent *) override;
  void mouseReleaseEvent(QGraphicsSceneMouseEvent *) override;

private:
  bool dangling_{};
  std::function<void(QPointF)> dropped_;
  std::function<void(bool)> dragStateChanged_;
  QPointF start_;
  QGraphicsPathItem *preview_{};
};

class WaypointGraphicsItem final : public QGraphicsItem {
public:
  WaypointGraphicsItem(std::function<void(QPointF)> moved,
                       std::function<void()> removed);
  QRectF boundingRect() const override;
  QPainterPath shape() const override;

protected:
  void paint(QPainter *, const QStyleOptionGraphicsItem *, QWidget *) override;
  void mousePressEvent(QGraphicsSceneMouseEvent *) override;
  void mouseReleaseEvent(QGraphicsSceneMouseEvent *) override;
  void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *) override;

private:
  std::function<void(QPointF)> moved_;
  std::function<void()> removed_;
  QPointF dragStart_;
};

class RailLabelGraphicsItem final : public QGraphicsRectItem {
public:
  RailLabelGraphicsItem(QString label, QString tooltip, bool railSelected,
                        std::function<void(QPointF)> moved,
                        std::optional<bool> referenceOnLeft = {});
  void setRailHighlighted(bool highlighted) { railSelected_ = highlighted; update(); }

protected:
  void paint(QPainter *, const QStyleOptionGraphicsItem *, QWidget *) override;
  void mousePressEvent(QGraphicsSceneMouseEvent *) override;
  void mouseReleaseEvent(QGraphicsSceneMouseEvent *) override;

private:
  QString label_;
  bool railSelected_{};
  std::optional<bool> referenceOnLeft_;
  std::function<void(QPointF)> moved_;
  QPointF start_;
};

} // namespace pbt::presentation
