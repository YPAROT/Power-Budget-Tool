#pragma once

#include <QGraphicsView>
#include <functional>

namespace pbt::presentation {

class NavigableGraphicsView final : public QGraphicsView {
public:
  enum class Mode { Diagram, HorizontalTimeline };

  explicit NavigableGraphicsView(QGraphicsScene *, Mode, QWidget *parent = nullptr);

  void resetZoom();
  void fitContent();
  double zoomPercent() const;
  void setZoomChangedCallback(std::function<void(double)> callback);

protected:
  void wheelEvent(QWheelEvent *) override;
  void mousePressEvent(QMouseEvent *) override;
  void mouseMoveEvent(QMouseEvent *) override;
  void mouseReleaseEvent(QMouseEvent *) override;
  void mouseDoubleClickEvent(QMouseEvent *) override;
  void keyPressEvent(QKeyEvent *) override;
  void keyReleaseEvent(QKeyEvent *) override;

private:
  void beginPan(const QPoint &);
  void panTo(const QPoint &);
  void endPan();
  void applyZoom(double factor, const QPointF &viewportAnchor);

  Mode mode_;
  bool spacePressed_{};
  bool panning_{};
  QPoint panStart_;
  double zoom_{1.0};
  std::function<void(double)> zoomChanged_;
};

} // namespace pbt::presentation
