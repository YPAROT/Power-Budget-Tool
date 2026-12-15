// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once

#include <QGraphicsView>
#include <QGraphicsItem>
#include <QRectF>
#include <functional>
#include <memory>
#include <optional>

namespace pbt::presentation {

class NavigableGraphicsView final : public QGraphicsView {
  Q_OBJECT
public:
  enum class Mode { Diagram, HorizontalTimeline };

  explicit NavigableGraphicsView(QGraphicsScene *, Mode, QWidget *parent = nullptr);

  void resetZoom();
  void fitContent();
  void setZoomRange(double minimum, double maximum);
  void setFitMargin(double sceneUnits);
  double zoomPercent() const;
  void setZoomChangedCallback(std::function<void(double)> callback);
  void setViewportChangedCallback(std::function<void(QRectF)> callback);
  QRectF visibleSceneRect() const;
  void setPlacementPreview(std::unique_ptr<QGraphicsItem>);

signals:
  void selectionClearRequested();
  void placementRequested(QPointF origin);
  void placementCancelled();

protected:
  bool viewportEvent(QEvent *) override;
  void drawForeground(QPainter *, const QRectF &) override;
  void wheelEvent(QWheelEvent *) override;
  void mousePressEvent(QMouseEvent *) override;
  void mouseMoveEvent(QMouseEvent *) override;
  void mouseReleaseEvent(QMouseEvent *) override;
  void mouseDoubleClickEvent(QMouseEvent *) override;
  void keyPressEvent(QKeyEvent *) override;
  void keyReleaseEvent(QKeyEvent *) override;
  void resizeEvent(QResizeEvent *) override;

private:
  QPointF placementOrigin(const QPoint &) const;
  void beginPan(const QPoint &);
  void panTo(const QPoint &);
  void endPan();
  void applyZoom(double factor, const QPointF &viewportAnchor);
  void notifyViewportChanged();

  Mode mode_;
  bool spacePressed_{};
  bool panning_{};
  QPoint panStart_;
  std::unique_ptr<QGraphicsItem> placementPreview_;
  std::optional<QPoint> placementCursor_;
  bool placementHadMouseTracking_{};
  double zoom_{1.0};
  double minimumZoom_{0.10};
  double maximumZoom_{4.0};
  double fitMargin_{20.0};
  std::function<void(double)> zoomChanged_;
  std::function<void(QRectF)> viewportChanged_;
};

} // namespace pbt::presentation
