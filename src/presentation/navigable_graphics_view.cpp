// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "presentation/navigable_graphics_view.h"

#include <QApplication>
#include <QCursor>
#include <QPainter>
#include <QStyleOptionGraphicsItem>
#include <QGraphicsScene>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QScrollBar>
#include <QResizeEvent>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <utility>

namespace pbt::presentation {

NavigableGraphicsView::NavigableGraphicsView(QGraphicsScene *scene, Mode mode,
                                             QWidget *parent)
    : QGraphicsView(scene, parent), mode_(mode) {
  if (mode_ == Mode::HorizontalTimeline) {
    minimumZoom_ = 0.05;
    maximumZoom_ = 16.0;
  }
  setTransformationAnchor(NoAnchor);
  setResizeAnchor(NoAnchor);
  setFocusPolicy(Qt::StrongFocus);
  setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
  connect(horizontalScrollBar(), &QScrollBar::valueChanged, this,
          [this] { notifyViewportChanged(); });
  connect(verticalScrollBar(), &QScrollBar::valueChanged, this,
          [this] { notifyViewportChanged(); });
}

void NavigableGraphicsView::resetZoom() {
  resetTransform();
  zoom_ = 1.0;
  if (zoomChanged_)
    zoomChanged_(zoomPercent());
  notifyViewportChanged();
}

void NavigableGraphicsView::fitContent() {
  if (!scene() || scene()->items().empty()) {
    resetZoom();
    return;
  }
  const auto bounds = scene()->itemsBoundingRect().adjusted(
      -fitMargin_, -fitMargin_, fitMargin_, fitMargin_);
  resetTransform();
  if (mode_ == Mode::Diagram) {
    const double horizontal = std::max(1, viewport()->width() - 4) /
                              std::max(1.0, bounds.width());
    const double vertical = std::max(1, viewport()->height() - 4) /
                            std::max(1.0, bounds.height());
    zoom_ = std::clamp(std::min(horizontal, vertical), minimumZoom_,
                       maximumZoom_);
    scale(zoom_, zoom_);
    centerOn(bounds.center());
  } else {
    const double available = std::max(1, viewport()->width() - 4);
    zoom_ = std::clamp(available / std::max(1.0, bounds.width()), minimumZoom_,
                       maximumZoom_);
    scale(zoom_, 1.0);
    centerOn(bounds.center().x(), bounds.center().y());
  }
  if (zoomChanged_)
    zoomChanged_(zoomPercent());
  notifyViewportChanged();
}

void NavigableGraphicsView::setZoomRange(double minimum, double maximum) {
  minimumZoom_ = std::max(1.0e-9, minimum);
  maximumZoom_ = std::max(minimumZoom_, maximum);
}

void NavigableGraphicsView::setFitMargin(double sceneUnits) {
  fitMargin_ = std::max(0.0, sceneUnits);
}

double NavigableGraphicsView::zoomPercent() const { return zoom_ * 100.0; }

void NavigableGraphicsView::setZoomChangedCallback(
    std::function<void(double)> callback) {
  zoomChanged_ = std::move(callback);
  if (zoomChanged_)
    zoomChanged_(zoomPercent());
}

void NavigableGraphicsView::setViewportChangedCallback(
    std::function<void(QRectF)> callback) {
  viewportChanged_ = std::move(callback);
  notifyViewportChanged();
}

QRectF NavigableGraphicsView::visibleSceneRect() const {
  return mapToScene(viewport()->rect()).boundingRect();
}

void NavigableGraphicsView::wheelEvent(QWheelEvent *event) {
  const QPoint delta = event->pixelDelta().isNull() ? event->angleDelta()
                                                     : event->pixelDelta() * 8;
  if (event->modifiers().testFlag(Qt::ShiftModifier)) {
    horizontalScrollBar()->setValue(horizontalScrollBar()->value() - delta.y());
    event->accept();
    return;
  }
  const double steps = delta.y() / 120.0;
  if (std::abs(steps) < 0.01) {
    QGraphicsView::wheelEvent(event);
    return;
  }
  applyZoom(std::pow(1.15, steps), event->position());
  event->accept();
}

void NavigableGraphicsView::applyZoom(double factor,
                                      const QPointF &viewportAnchor) {
  // fitInView() peut aussi être utilisé par des vues spécialisées. La
  // transformation effective est alors la seule source fiable du zoom.
  const double current = std::max(1.0e-9, std::abs(transform().m11()));
  const double target =
      std::clamp(current * factor, minimumZoom_, maximumZoom_);
  factor = target / current;
  if (std::abs(factor - 1.0) < 1e-9)
    return;
  const QPointF before = mapToScene(viewportAnchor.toPoint());
  scale(factor, mode_ == Mode::Diagram ? factor : 1.0);
  zoom_ = target;
  if (zoomChanged_)
    zoomChanged_(zoomPercent());
  const QPointF after = mapToScene(viewportAnchor.toPoint());
  const QPointF movement = before - after;
  horizontalScrollBar()->setValue(horizontalScrollBar()->value() +
                                  qRound(movement.x() * transform().m11()));
  if (mode_ == Mode::Diagram)
    verticalScrollBar()->setValue(verticalScrollBar()->value() +
                                  qRound(movement.y() * transform().m22()));
  notifyViewportChanged();
}

void NavigableGraphicsView::beginPan(const QPoint &position) {
  panning_ = true;
  panStart_ = position;
  viewport()->setCursor(Qt::ClosedHandCursor);
}

void NavigableGraphicsView::panTo(const QPoint &position) {
  const QPoint delta = position - panStart_;
  panStart_ = position;
  horizontalScrollBar()->setValue(horizontalScrollBar()->value() - delta.x());
  if (mode_ == Mode::Diagram)
    verticalScrollBar()->setValue(verticalScrollBar()->value() - delta.y());
}

void NavigableGraphicsView::endPan() {
  panning_ = false;
  viewport()->unsetCursor();
}

void NavigableGraphicsView::setPlacementPreview(std::unique_ptr<QGraphicsItem> preview) {
  if (preview && !placementPreview_)
    placementHadMouseTracking_ = viewport()->hasMouseTracking();
  else if (!preview && placementPreview_)
    viewport()->setMouseTracking(placementHadMouseTracking_);
  placementPreview_ = std::move(preview);
  placementCursor_.reset();
  if (placementPreview_) {
    const auto cursor = viewport()->mapFromGlobal(QCursor::pos());
    if (viewport()->rect().contains(cursor))
      placementCursor_ = cursor;
  }
  if (placementPreview_)
    viewport()->setMouseTracking(true);
  viewport()->update();
}

QPointF NavigableGraphicsView::placementOrigin(const QPoint &cursor) const {
  return mapToScene(cursor) - placementPreview_->boundingRect().center();
}

bool NavigableGraphicsView::viewportEvent(QEvent *event) {
  if (placementPreview_ && event->type() == QEvent::Leave) {
    placementCursor_.reset();
    viewport()->update();
  }
  return QGraphicsView::viewportEvent(event);
}

void NavigableGraphicsView::drawForeground(QPainter *painter, const QRectF &rect) {
  QGraphicsView::drawForeground(painter, rect);
  if (!placementPreview_ || !placementCursor_)
    return;
  // A foreground preview leaves the document scene and its hit testing intact.
  painter->save();
  painter->translate(placementOrigin(*placementCursor_));
  painter->setOpacity(0.65);
  QStyleOptionGraphicsItem option;
  placementPreview_->paint(painter, &option, nullptr);
  painter->restore();
}

void NavigableGraphicsView::mousePressEvent(QMouseEvent *event) {
  if (event->button() == Qt::MiddleButton ||
      (event->button() == Qt::LeftButton && spacePressed_)) {
    beginPan(event->position().toPoint());
    event->accept();
    return;
  }
  if (placementPreview_ && event->button() == Qt::LeftButton) {
    event->accept();
    emit placementRequested(placementOrigin(event->position().toPoint()));
    return;
  }
  if (mode_ == Mode::Diagram && event->button() == Qt::LeftButton &&
      !itemAt(event->position().toPoint()))
    emit selectionClearRequested();
  QGraphicsView::mousePressEvent(event);
}

void NavigableGraphicsView::mouseMoveEvent(QMouseEvent *event) {
  if (placementPreview_) {
    placementCursor_ = event->position().toPoint();
    viewport()->update();
  }
  if (panning_) {
    panTo(event->position().toPoint());
    event->accept();
    return;
  }
  QGraphicsView::mouseMoveEvent(event);
}

void NavigableGraphicsView::mouseReleaseEvent(QMouseEvent *event) {
  if (panning_ && (event->button() == Qt::MiddleButton ||
                   event->button() == Qt::LeftButton)) {
    endPan();
    event->accept();
    return;
  }
  QGraphicsView::mouseReleaseEvent(event);
}

void NavigableGraphicsView::mouseDoubleClickEvent(QMouseEvent *event) {
  if (mode_ == Mode::HorizontalTimeline && event->button() == Qt::LeftButton) {
    fitContent();
    event->accept();
    return;
  }
  QGraphicsView::mouseDoubleClickEvent(event);
}

void NavigableGraphicsView::keyPressEvent(QKeyEvent *event) {
  if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
    spacePressed_ = true;
    viewport()->setCursor(Qt::OpenHandCursor);
    event->accept();
    return;
  }
  if (placementPreview_ && event->key() == Qt::Key_Escape) {
    event->accept();
    emit placementCancelled();
    return;
  }
  if (mode_ == Mode::Diagram && event->key() == Qt::Key_Escape && scene() &&
      !scene()->mouseGrabberItem()) {
    emit selectionClearRequested();
    event->accept();
    return;
  }
  QGraphicsView::keyPressEvent(event);
}

void NavigableGraphicsView::keyReleaseEvent(QKeyEvent *event) {
  if (event->key() == Qt::Key_Space && !event->isAutoRepeat()) {
    spacePressed_ = false;
    if (!panning_)
      viewport()->unsetCursor();
    event->accept();
    return;
  }
  QGraphicsView::keyReleaseEvent(event);
}

void NavigableGraphicsView::resizeEvent(QResizeEvent *event) {
  QGraphicsView::resizeEvent(event);
  notifyViewportChanged();
}

void NavigableGraphicsView::notifyViewportChanged() {
  if (viewportChanged_)
    viewportChanged_(visibleSceneRect());
}

} // namespace pbt::presentation
