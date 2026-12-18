#include "MonitorPlot.h"

#include "cfdengine/PlotPath.h"

#include "cfdengine/AxisLabels.h"

#include "cfdengine/MonitorView.h"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>
#include <limits>

MonitorPlot::MonitorPlot(QQuickItem *parent) : QQuickPaintedItem(parent) {
  setAntialiasing(true);
  connect(this, &MonitorPlot::styleChanged, this, [this] { update(); });
}

QObject *MonitorPlot::source() const { return m_source; }

void MonitorPlot::setSource(QObject *source) {
  auto *view = qobject_cast<MonitorView *>(source);
  if (view == m_source)
    return;
  if (m_source)
    disconnect(m_source, nullptr, this, nullptr);
  m_source = view;
  if (m_source)
    connect(m_source, &MonitorView::changed, this, [this] { update(); });
  emit sourceChanged();
  update();
}

QVector<double> MonitorPlot::ticks(double low, double high, int count) {
  QVector<double> list;
  if (!(high > low) || count < 1)
    return list;
  // 1, 2, or 5 times a power of ten
  const double rough = (high - low) / count;
  const double power = std::pow(10, std::floor(std::log10(rough)));
  double step = power;
  for (const double factor : {1.0, 2.0, 5.0, 10.0}) {
    step = factor * power;
    if (step >= rough)
      break;
  }
  for (double value = std::ceil(low / step) * step; value <= high + step * 1e-9; value += step)
    list << (std::abs(value) < step * 1e-9 ? 0.0 : value);
  return list;
}

void MonitorPlot::drawTimeAxis(QPainter *painter, const QRectF &area, double tMin, double tMax, double width,
                               const QColor &textColor, const QColor &gridColor) {
  const QFontMetrics metrics(painter->font());
  const QVector<double> times = ticks(tMin, tMax, std::max(2, int(area.width() / 70)));
  const double step = times.size() > 1 ? times[1] - times[0] : 0;
  const double reach = std::max(std::abs(tMin), std::abs(tMax));
  double lastRight = -1e9;
  for (const double time : times) {
    const double at = area.left() + (time - tMin) / (tMax - tMin) * area.width();
    painter->setPen(QPen(gridColor, 1, Qt::DotLine));
    if (at > area.left() + 1 && at < area.right() - 1)
      painter->drawLine(QPointF(at, area.top()), QPointF(at, area.bottom()));
    const QString text = step > 0 ? AxisLabels::label(time, reach, step) : QString::number(time, 'g', 5);
    const double textWidth = metrics.horizontalAdvance(text);
    const double left = std::clamp(at - textWidth / 2, 0.0, std::max(0.0, width - textWidth - 1));
    if (left < lastRight + 6)
      continue;
    painter->setPen(textColor);
    painter->drawText(QRectF(left, area.bottom() + 3, textWidth + 1, metrics.height()), Qt::AlignLeft | Qt::AlignTop, text);
    lastRight = left + textWidth;
  }
}

void MonitorPlot::paint(QPainter *painter) {
  QFont font = painter->font();
  font.setPixelSize(10);
  painter->setFont(font);
  const QFontMetrics metrics(font);

  const MonitorFiles::Series *series = m_source ? m_source->series(m_monitor) : nullptr;
  double tMin = std::numeric_limits<double>::infinity();
  double tMax = -tMin;
  double vMin = tMin;
  double vMax = -tMin;
  if (series) {
    for (const MonitorFiles::Curve &curve : series->curves) {
      if (!m_shown.contains(curve.name))
        continue;
      for (const QPointF &point : curve.points) {
        if (!std::isfinite(point.y()))
          continue;
        tMin = std::min(tMin, point.x());
        tMax = std::max(tMax, point.x());
        vMin = std::min(vMin, point.y());
        vMax = std::max(vMax, point.y());
      }
    }
  }
  const bool any = std::isfinite(tMin);
  if (!any) {
    tMin = 0;
    tMax = 1;
    vMin = 0;
    vMax = 1;
  }
  if (tMax <= tMin)
    tMax = tMin + 1;
  // A constant value sits mid-height
  if (vMax - vMin <= std::abs(vMax) * 1e-12 + 1e-300) {
    const double pad = std::abs(vMax) > 0 ? std::abs(vMax) * 0.1 : 1;
    vMin -= pad;
    vMax += pad;
  } else {
    const double pad = (vMax - vMin) * 0.05;
    vMin -= pad;
    vMax += pad;
  }

  const QVector<double> valueTicks = ticks(vMin, vMax, std::max(3, int(height() / 30)));
  int labelWidth = 0;
  // As many digits as the ticks' spacing needs
  const double tickStep = valueTicks.size() > 1 ? valueTicks[1] - valueTicks[0] : 0;
  const double tickReach = valueTicks.isEmpty() ? 0 : std::max(std::abs(valueTicks.first()), std::abs(valueTicks.last()));
  const auto tickLabel = [&](double tick) {
    return tickStep > 0 ? AxisLabels::label(tick, tickReach, tickStep) : QString::number(tick, 'g', 6);
  };
  for (const double tick : valueTicks)
    labelWidth = std::max(labelWidth, metrics.horizontalAdvance(tickLabel(tick)));
  const QRectF area(labelWidth + 8, 8, width() - labelWidth - 16, height() - 10 - metrics.height() - 6);
  if (area.width() < 20 || area.height() < 20)
    return;
  const auto x = [&](double t) { return area.left() + (t - tMin) / (tMax - tMin) * area.width(); };
  const auto y = [&](double v) { return area.bottom() - (v - vMin) / (vMax - vMin) * area.height(); };

  for (const double tick : valueTicks) {
    const double at = y(tick);
    painter->setPen(QPen(m_gridColor, 1));
    painter->drawLine(QPointF(area.left(), at), QPointF(area.right(), at));
    painter->setPen(m_textColor);
    painter->drawText(QRectF(0, at - 7, area.left() - 4, 14), Qt::AlignRight | Qt::AlignVCenter, tickLabel(tick));
  }
  painter->setPen(QPen(m_gridColor, 1));
  painter->drawRect(area);
  drawTimeAxis(painter, area, tMin, tMax, width(), m_textColor, m_gridColor);
  painter->setPen(m_textColor);
  if (!any) {
    painter->drawText(area, Qt::AlignCenter | Qt::TextWordWrap,
                      series && !series->isEmpty() ? tr("Every curve is hidden") : tr("Values appear here as the solver runs"));
    return;
  }

  painter->setClipRect(area.adjusted(-1, -1, 1, 1));
  for (int i = 0; series && i < series->curves.size(); ++i) {
    const MonitorFiles::Curve &curve = series->curves.at(i);
    if (!m_shown.contains(curve.name))
      continue;
    const QColor colour(m_source->curveColor(i));
    // Reduced to what each pixel column shows, as a long run has many values
    PlotPath reduced;
    for (const QPointF &point : curve.points) {
      if (std::isfinite(point.y()))
        reduced.add(QPointF(x(point.x()), y(point.y())));
    }
    const QVector<QPointF> points = reduced.points();
    painter->setPen(QPen(colour, 1.5));
    painter->drawPolyline(points.constData(), int(points.size()));
    // A single value, as after one step, is a dot
    if (curve.points.size() == 1) {
      painter->setBrush(colour);
      painter->drawEllipse(QPointF(x(curve.points.first().x()), y(curve.points.first().y())), 2.5, 2.5);
      painter->setBrush(Qt::NoBrush);
    }
  }
}
