// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#pragma once

#include "domain/model.h"

#include <QGraphicsRectItem>
#include <QIcon>
#include <QPalette>
#include <QPixmap>
#include <QStringList>

#include <functional>
#include <optional>

namespace pbt::presentation {

enum class CardVisualState { Powered, Off, Unpowered, Warning, Error };

struct ComponentCardContent {
  QString name;
  QString type;
  QPixmap icon;
  CardVisualState state{CardVisualState::Unpowered};
  std::optional<double> inputPower;
  std::optional<double> outputPower;
  std::optional<double> lossPower;
};

QString componentTypeName(const domain::ComponentSpec &spec);
QString componentIconPath(const domain::ComponentSpec &spec);
QPixmap componentIconPixmap(const domain::ComponentSpec &spec,
                            const QPalette &palette, QSize size);
QIcon componentIcon(const domain::ComponentSpec &spec,
                    const QPalette &palette);
QIcon themedIcon(const QString &resourcePath, const QPalette &palette);

class ComponentCardItem final : public QGraphicsRectItem {
public:
  static constexpr qreal CardWidth = 260.0;
  static constexpr qreal CardHeight = 120.0;

  ComponentCardItem(ComponentCardContent content,
                    std::function<void(QPointF)> moved,
                    std::function<void()> toggled);

  static QRectF nameArea();
  static QRectF badgeArea();
  static QPointF inputAnchor();
  static QPointF outputAnchor();

  QStringList displayedNameLines() const;

protected:
  void paint(QPainter *painter, const QStyleOptionGraphicsItem *option,
             QWidget *widget) override;
  void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
  void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;
  void mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event) override;

private:
  ComponentCardContent content_;
  std::function<void(QPointF)> moved_;
  std::function<void()> toggled_;
  QPointF dragStart_;
};

} // namespace pbt::presentation
