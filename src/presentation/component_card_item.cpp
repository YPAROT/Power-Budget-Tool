// SPDX-FileCopyrightText: 2026 Yann Parot
// SPDX-License-Identifier: LGPL-3.0-or-later
// Developed with generative AI assistance; see NOTICE.md.

#include "presentation/component_card_item.h"

#include <QApplication>
#include <QFontMetricsF>
#include <QGraphicsSceneMouseEvent>
#include <QPainter>
#include <QStyleOptionGraphicsItem>
#include <QTextLayout>

#include <algorithm>
#include <array>
#include <cmath>
#include <type_traits>

namespace pbt::presentation {
namespace {

constexpr qreal margin = 10.0;
constexpr qreal iconSize = 32.0;
constexpr qreal headerBottom = 65.0;
constexpr qreal badgeWidth = 112.0;

struct StateStyle {
  QColor background;
  QColor border;
  QColor badge;
  QColor badgeText;
  QString label;
};

StateStyle styleFor(CardVisualState state, bool dark) {
  switch (state) {
  case CardVisualState::Powered:
    return {dark ? QColor("#193247") : QColor("#dceeff"), QColor("#27834a"),
            QColor("#27834a"), Qt::white, QStringLiteral("ALIMENTÉ")};
  case CardVisualState::Partial:
    return {dark ? QColor("#4b371c") : QColor("#fff0d5"), QColor("#d97800"),
            QColor("#d97800"), Qt::white, QStringLiteral("PARTIEL")};
  case CardVisualState::Off:
    return {dark ? QColor("#36393d") : QColor("#e5e7e9"), QColor("#6f767d"),
            QColor("#6f767d"), Qt::white, QStringLiteral("OFF")};
  case CardVisualState::Unpowered:
    return {dark ? QColor("#303047") : QColor("#deddf0"), QColor("#68639b"),
            QColor("#68639b"), Qt::white, QStringLiteral("NON ALIMENTÉ")};
  case CardVisualState::Warning:
    return {dark ? QColor("#4b371c") : QColor("#fff0d5"), QColor("#d97800"),
            QColor("#d97800"), Qt::white, QStringLiteral("AVERTISSEMENT")};
  case CardVisualState::Error:
    return {dark ? QColor("#4a2529") : QColor("#ffe0e0"), QColor("#c9343b"),
            QColor("#c9343b"), Qt::white, QStringLiteral("ERREUR")};
  }
  return {};
}

void drawStateSymbol(QPainter &painter, CardVisualState state,
                     const QRectF &area, QColor partialFill = {}) {
  painter.save();
  QPen pen(painter.pen());
  pen.setWidthF(1.8);
  pen.setCapStyle(Qt::RoundCap);
  pen.setJoinStyle(Qt::RoundJoin);
  painter.setPen(pen);
  painter.setBrush(Qt::NoBrush);
  const QPointF c = area.center();
  switch (state) {
  case CardVisualState::Powered:
    painter.drawLine(c + QPointF(-4, 0), c + QPointF(-1, 3));
    painter.drawLine(c + QPointF(-1, 3), c + QPointF(5, -4));
    break;
  case CardVisualState::Partial:
    painter.drawEllipse(c, 6, 6);
    painter.setBrush(partialFill.isValid() ? partialFill : painter.pen().color());
    painter.drawPie(QRectF(c.x() - 6, c.y() - 6, 12, 12), 90 * 16, 180 * 16);
    break;
  case CardVisualState::Off:
    painter.drawArc(QRectF(c.x() - 5, c.y() - 4, 10, 10), 35 * 16,
                    290 * 16);
    painter.drawLine(c + QPointF(0, -6), c + QPointF(0, 0));
    break;
  case CardVisualState::Unpowered: {
    QPainterPath bolt;
    bolt.moveTo(c.x() + 1, c.y() - 7);
    bolt.lineTo(c.x() - 5, c.y() + 1);
    bolt.lineTo(c.x() - 1, c.y() + 1);
    bolt.lineTo(c.x() - 2, c.y() + 7);
    bolt.lineTo(c.x() + 5, c.y() - 2);
    bolt.lineTo(c.x() + 1, c.y() - 2);
    bolt.closeSubpath();
    painter.fillPath(bolt, painter.pen().color());
    break;
  }
  case CardVisualState::Warning: {
    QPolygonF triangle{c + QPointF(0, -7), c + QPointF(-7, 6),
                       c + QPointF(7, 6)};
    painter.drawPolygon(triangle);
    painter.drawLine(c + QPointF(0, -3), c + QPointF(0, 2));
    painter.drawPoint(c + QPointF(0, 4));
    break;
  }
  case CardVisualState::Error:
    painter.drawEllipse(c, 7, 7);
    painter.drawLine(c + QPointF(-3, -3), c + QPointF(3, 3));
    painter.drawLine(c + QPointF(3, -3), c + QPointF(-3, 3));
    break;
  }
  painter.restore();
}

QString powerText(const std::optional<double> value) {
  if (!value)
    return QString::fromUtf8("\xE2\x80\x94");
  if (std::abs(*value) < 0.00005)
    return QStringLiteral("0 W");
  return QStringLiteral("%1 W").arg(*value, 0, 'g', 4);
}

QStringList wrapTwoLines(const QString &text, const QFont &font, qreal width) {
  QTextLayout layout(text, font);
  QStringList lines;
  layout.beginLayout();
  for (int index = 0; index < 2; ++index) {
    QTextLine line = layout.createLine();
    if (!line.isValid())
      break;
    line.setLineWidth(width);
    QString value = text.mid(line.textStart(), line.textLength()).trimmed();
    const bool remaining = line.textStart() + line.textLength() < text.size();
    if (index == 1 && remaining)
      value = QFontMetricsF(font).elidedText(
          text.mid(line.textStart()).trimmed(), Qt::ElideRight,
          static_cast<int>(width));
    lines.push_back(value);
  }
  layout.endLayout();
  if (lines.isEmpty())
    lines.push_back({});
  return lines;
}

QPixmap tintedPixmap(const QString &path, const QColor &color, QSize size) {
  QPixmap pixmap = QIcon(path).pixmap(size);
  QPainter painter(&pixmap);
  painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
  painter.fillRect(pixmap.rect(), color);
  return pixmap;
}

} // namespace

QString componentTypeName(const domain::ComponentSpec &spec) {
  return std::visit(
      [](const auto &value) {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, domain::SourceSpec>)
          return QStringLiteral("SOURCE");
        if constexpr (std::is_same_v<T, domain::ConstantPowerLoadSpec>)
          return QStringLiteral("CHARGE");
        if constexpr (std::is_same_v<T, domain::LinearConverterSpec>)
          return QStringLiteral("CV LINÉAIRE");
        if constexpr (std::is_same_v<T, domain::DcDcConverterSpec>)
          return QStringLiteral("DC/DC");
        return QStringLiteral("LOI PERSONNALISÉE");
      },
      spec);
}

QString componentIconPath(const domain::ComponentSpec &spec) {
  return std::visit(
      [](const auto &value) {
        using T = std::decay_t<decltype(value)>;
        if constexpr (std::is_same_v<T, domain::SourceSpec>)
          return QStringLiteral(":/icons/resources/source.svg");
        if constexpr (std::is_same_v<T, domain::ConstantPowerLoadSpec>)
          return QStringLiteral(":/icons/resources/load.svg");
        if constexpr (std::is_same_v<T, domain::LinearConverterSpec>)
          return QStringLiteral(":/icons/resources/linear.svg");
        if constexpr (std::is_same_v<T, domain::DcDcConverterSpec>)
          return QStringLiteral(":/icons/resources/dcdc.svg");
        return QStringLiteral(":/icons/resources/custom-law.svg");
      },
      spec);
}

QPixmap componentIconPixmap(const domain::ComponentSpec &spec,
                            const QPalette &palette, QSize size) {
  return tintedPixmap(componentIconPath(spec), palette.windowText().color(),
                      size);
}

QIcon componentIcon(const domain::ComponentSpec &spec,
                    const QPalette &palette) {
  return themedIcon(componentIconPath(spec), palette);
}

QIcon themedIcon(const QString &resourcePath, const QPalette &palette) {
  QIcon icon;
  for (const int size : {16, 24, 32, 48})
    icon.addPixmap(tintedPixmap(resourcePath, palette.windowText().color(),
                                {size, size}));
  return icon;
}

ComponentCardItem::ComponentCardItem(ComponentCardContent content,
                                     std::function<void(QPointF)> moved,
                                     std::function<void()> toggled)
    : QGraphicsRectItem(0, 0, CardWidth, CardHeight),
      content_(std::move(content)), moved_(std::move(moved)),
      toggled_(std::move(toggled)) {
  setFlags(ItemIsMovable | ItemIsSelectable);
  setPen(Qt::NoPen);
  setToolTip(content_.name);
}

QRectF ComponentCardItem::nameArea() {
  return {50.0, 8.0, CardWidth - 50.0 - badgeWidth - 16.0, 36.0};
}

QRectF ComponentCardItem::badgeArea() {
  return {CardWidth - margin - badgeWidth, 10.0, badgeWidth, 24.0};
}

QPointF ComponentCardItem::inputAnchor() { return {0, CardHeight / 2.0}; }
QPointF ComponentCardItem::outputAnchor() {
  return {CardWidth, CardHeight / 2.0};
}

QStringList ComponentCardItem::displayedNameLines() const {
  QFont font = QApplication::font();
  font.setBold(true);
  font.setPointSizeF(std::max(8.0, font.pointSizeF()));
  return wrapTwoLines(content_.name, font, nameArea().width());
}

void ComponentCardItem::paint(QPainter *painter,
                              const QStyleOptionGraphicsItem *option,
                              QWidget *) {
  painter->setRenderHint(QPainter::Antialiasing);
  const auto palette = QApplication::palette();
  const bool dark = palette.window().color().lightness() < 128;
  const auto style = styleFor(content_.state, dark);
  QPen border(style.border, option->state.testFlag(QStyle::State_Selected) ? 3
                                                                          : 2);
  painter->setPen(border);
  painter->setBrush(style.background);
  painter->drawRoundedRect(rect(), 4, 4);

  painter->drawPixmap(QRectF(margin, 10, iconSize, iconSize).toRect(),
                      content_.icon);

  QFont nameFont = QApplication::font();
  nameFont.setBold(true);
  nameFont.setPointSizeF(std::max(8.0, nameFont.pointSizeF()));
  painter->setFont(nameFont);
  painter->setPen(palette.windowText().color());
  const auto lines = displayedNameLines();
  const QFontMetricsF nameMetrics(nameFont);
  qreal lineY = nameArea().top() + nameMetrics.ascent();
  for (const auto &line : lines) {
    painter->drawText(QPointF(nameArea().left(), lineY), line);
    lineY += nameMetrics.height();
  }

  QFont secondary = QApplication::font();
  secondary.setPointSizeF(std::max(7.0, secondary.pointSizeF() - 1.0));
  painter->setFont(secondary);
  painter->setPen(palette.windowText().color().lighter(dark ? 140 : 80));
  painter->drawText(QRectF(nameArea().left(), 45, nameArea().width(), 17),
                    Qt::AlignLeft | Qt::AlignVCenter, content_.type);

  painter->setPen(Qt::NoPen);
  painter->setBrush(style.badge);
  painter->drawRoundedRect(badgeArea(), 8, 8);
  painter->setPen(style.badgeText);
  drawStateSymbol(*painter, content_.state,
                  QRectF(badgeArea().left() + 6, badgeArea().top() + 4, 16,
                         16));
  QFont badgeFont = QApplication::font();
  badgeFont.setBold(true);
  badgeFont.setPointSizeF(7.0);
  painter->setFont(badgeFont);
  painter->drawText(badgeArea().adjusted(26, 0, -4, 0),
                    Qt::AlignLeft | Qt::AlignVCenter, style.label);

  painter->setPen(QPen(style.border.lighter(dark ? 130 : 150), 1));
  painter->drawLine(QPointF(margin, headerBottom),
                    QPointF(CardWidth - margin, headerBottom));

  const QStringList labels{QStringLiteral("Pin"), QStringLiteral("Pout"),
                           QStringLiteral("Pertes")};
  const std::array<std::optional<double>, 3> values{
      content_.inputPower, content_.outputPower, content_.lossPower};
  const qreal columnWidth = (CardWidth - 2 * margin) / 3.0;
  for (int index = 0; index < 3; ++index) {
    const QRectF column(margin + index * columnWidth, headerBottom + 4,
                        columnWidth, CardHeight - headerBottom - 7);
    if (index > 0)
      painter->drawLine(QPointF(column.left(), column.top() + 5),
                        QPointF(column.left(), column.bottom() - 3));
    painter->setPen(palette.windowText().color().lighter(dark ? 130 : 90));
    QFont labelFont = secondary;
    labelFont.setPointSizeF(7.0);
    painter->setFont(labelFont);
    painter->drawText(column.adjusted(2, 1, -2, -20),
                      Qt::AlignHCenter | Qt::AlignTop, labels[index]);
    painter->setPen(palette.windowText().color());
    QFont valueFont = QApplication::font();
    valueFont.setBold(true);
    valueFont.setPointSizeF(std::max(8.0, valueFont.pointSizeF()));
    painter->setFont(valueFont);
    painter->drawText(column.adjusted(2, 20, -2, -1),
                      Qt::AlignHCenter | Qt::AlignVCenter,
                      powerText(values[index]));
  }
}

void ComponentCardItem::mousePressEvent(QGraphicsSceneMouseEvent *event) {
  dragStart_ = pos();
  QGraphicsRectItem::mousePressEvent(event);
}

void ComponentCardItem::mouseReleaseEvent(QGraphicsSceneMouseEvent *event) {
  QGraphicsRectItem::mouseReleaseEvent(event);
  if (pos() != dragStart_)
    moved_(pos());
}

void ComponentCardItem::mouseDoubleClickEvent(
    QGraphicsSceneMouseEvent *event) {
  QGraphicsRectItem::mouseDoubleClickEvent(event);
  toggled_();
}

BlockCardItem::BlockCardItem(ComponentCardContent content, std::vector<BlockCardPort> ports,
                             std::function<void(QPointF)> moved, std::function<void()> opened,
                             bool powerLimitExceeded)
    : content_(std::move(content)), ports_(std::move(ports)),
      powerLimitExceeded_(powerLimitExceeded), moved_(std::move(moved)), opened_(std::move(opened)) {
  QFontMetrics fm(QApplication::font()); qreal widest=fm.horizontalAdvance(content_.name)+190;
  int inputs=0,outputs=0; for(const auto&p:ports_){widest=std::max<qreal>(widest,fm.horizontalAdvance(p.name)*2+90); p.direction==domain::PortDirection::Input?++inputs:++outputs;}
  const qreal width=std::max<qreal>(300,std::min<qreal>(560,widest+30));const int rows=std::max(inputs,outputs);
  const qreal height=rows==0?120.0:132.0+rows*24.0; setRect(0,0,width,height);
  int in=0,out=0; for(const auto&p:ports_){const int index=p.direction==domain::PortDirection::Input?in++:out++; anchors_[p.id]={p.direction==domain::PortDirection::Input?0.0:width,144.0+index*24.0};}
  setFlags(ItemIsMovable|ItemIsSelectable|ItemIsFocusable); setAcceptHoverEvents(true);
}
QPointF BlockCardItem::portAnchor(const domain::BlockPortId&id)const{auto it=anchors_.find(id);return it==anchors_.end()?rect().center():it->second;}
void BlockCardItem::paint(QPainter*p,const QStyleOptionGraphicsItem*o,QWidget*){
  p->setRenderHint(QPainter::Antialiasing);
  const auto palette = QApplication::palette();
  const bool dark = palette.window().color().lightness() < 128;
  const bool partial = content_.state == CardVisualState::Partial;
  const bool error = content_.state == CardVisualState::Error;
  const bool secondBadge = powerLimitExceeded_ && (partial || error);
  const auto cardState = powerLimitExceeded_ && !error ? CardVisualState::Warning
                         : partial ? CardVisualState::Powered : content_.state;
  const auto style = styleFor(cardState, dark);
  p->setBrush(style.background);
  p->setPen(QPen(style.border, o->state.testFlag(QStyle::State_Selected) ? 3 : 2));
  p->drawRoundedRect(rect(), 4, 4);

  const qreal badgeLeft = rect().width() - margin - badgeWidth;
  p->drawPixmap(QRectF(margin, 10, iconSize, iconSize).toRect(), content_.icon);
  QFont nameFont = QApplication::font();
  nameFont.setBold(true);
  nameFont.setPointSizeF(std::max(8.0, nameFont.pointSizeF()));
  p->setFont(nameFont);
  p->setPen(palette.windowText().color());
  const QRectF blockNameArea(50, 8, badgeLeft - 56, 36);
  const auto lines = wrapTwoLines(content_.name, nameFont, blockNameArea.width());
  const QFontMetricsF metrics(nameFont);
  qreal lineY = blockNameArea.top() + metrics.ascent();
  for (const auto &line : lines) {
    p->drawText(QPointF(blockNameArea.left(), lineY), line);
    lineY += metrics.height();
  }

  QFont secondary = QApplication::font();
  secondary.setPointSizeF(std::max(7.0, secondary.pointSizeF() - 1));
  p->setFont(secondary);
  p->setPen(palette.windowText().color().lighter(dark ? 140 : 80));
  const qreal typeWidth = secondBadge ? badgeLeft - 56 : rect().width() - 60;
  p->drawText(QRectF(50, 45, typeWidth, 17), Qt::AlignLeft | Qt::AlignVCenter,
              QFontMetricsF(secondary).elidedText(content_.type, Qt::ElideRight, typeWidth));

  const auto drawBadge = [&](CardVisualState state, qreal top, bool limit) {
    const auto badgeStyle = styleFor(state, dark);
    const QRectF badge(badgeLeft, top, badgeWidth, 24);
    p->setPen(Qt::NoPen);
    const bool partialBadge = state == CardVisualState::Partial;
    p->setBrush(partialBadge ? styleFor(CardVisualState::Off, dark).badge : badgeStyle.badge);
    p->drawRoundedRect(badge, 8, 8);
    p->setPen(badgeStyle.badgeText);
    drawStateSymbol(*p, state, QRectF(badge.left() + 6, badge.top() + 4, 16, 16),
                    partialBadge ? QColor("#72e09e") : QColor{});
    QFont badgeFont = QApplication::font();
    badgeFont.setBold(true);
    badgeFont.setPointSizeF(7);
    p->setFont(badgeFont);
    p->drawText(badge.adjusted(26, 0, -4, 0), Qt::AlignLeft | Qt::AlignVCenter,
                limit ? QStringLiteral("DÉPASSEMENT") : badgeStyle.label);
  };
  if (powerLimitExceeded_ && !error) {
    drawBadge(CardVisualState::Warning, 10, true);
    if (partial)
      drawBadge(CardVisualState::Partial, 37, false);
  } else {
    drawBadge(content_.state, 10, false);
    if (powerLimitExceeded_)
      drawBadge(CardVisualState::Warning, 37, true);
  }
  p->setPen(QPen(style.border.lighter(dark?130:150),1));p->drawLine(QPointF(margin,headerBottom),QPointF(rect().width()-margin,headerBottom));const QStringList labels{QStringLiteral("Pin"),QStringLiteral("Pout"),QStringLiteral("Pertes")};const std::array<std::optional<double>,3>values{content_.inputPower,content_.outputPower,content_.lossPower};const qreal columnWidth=(rect().width()-2*margin)/3.0;for(int index=0;index<3;++index){const QRectF column(margin+index*columnWidth,headerBottom+4,columnWidth,52);if(index>0)p->drawLine(QPointF(column.left(),column.top()+5),QPointF(column.left(),column.bottom()-3));p->setPen(palette.windowText().color().lighter(dark?130:90));QFont labelFont=secondary;labelFont.setPointSizeF(7);p->setFont(labelFont);p->drawText(column.adjusted(2,1,-2,-20),Qt::AlignHCenter|Qt::AlignTop,labels[index]);p->setPen(palette.windowText().color());QFont valueFont=QApplication::font();valueFont.setBold(true);valueFont.setPointSizeF(std::max(8.0,valueFont.pointSizeF()));p->setFont(valueFont);p->drawText(column.adjusted(2,20,-2,-1),Qt::AlignHCenter|Qt::AlignVCenter,powerText(values[index]));}
  if(!ports_.empty()){p->setPen(QPen(style.border.lighter(dark?130:150),1));p->drawLine(QPointF(margin,120),QPointF(rect().width()-margin,120));p->setFont(secondary);for(const auto&port:ports_){const auto a=anchors_.at(port.id);p->setPen(QPen(style.border,2));p->setBrush(palette.base());p->drawEllipse(a,5,5);p->setPen(palette.windowText().color());const QRectF area=port.direction==domain::PortDirection::Input?QRectF(12,a.y()-9,rect().width()/2-18,18):QRectF(rect().width()/2+6,a.y()-9,rect().width()/2-18,18);p->drawText(area,port.direction==domain::PortDirection::Input?Qt::AlignLeft|Qt::AlignVCenter:Qt::AlignRight|Qt::AlignVCenter,port.name);}}
}
void BlockCardItem::mousePressEvent(QGraphicsSceneMouseEvent*e){start_=pos();QGraphicsRectItem::mousePressEvent(e);}
void BlockCardItem::mouseReleaseEvent(QGraphicsSceneMouseEvent*e){QGraphicsRectItem::mouseReleaseEvent(e);if(pos()!=start_&&moved_)moved_(pos());}
void BlockCardItem::mouseDoubleClickEvent(QGraphicsSceneMouseEvent*e){if(opened_)opened_();e->accept();}

} // namespace pbt::presentation
