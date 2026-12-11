#include "ResidualPlot.h"

#include "cfdengine/FieldSymbols.h"
#include "cfdengine/PlotPalette.h"
#include "cfdengine/PlotPath.h"

#include "cfdengine/SimulationRunner.h"

#include <QPainter>
#include <QPainterPath>

#include <cmath>

ResidualPlot::ResidualPlot(QQuickItem *parent) : QQuickPaintedItem(parent) {
  setAntialiasing(true);
  connect(this, &ResidualPlot::styleChanged, this, [this] { update(); });
  m_repaint.setSingleShot(true);
  m_repaint.setInterval(250);
  connect(&m_repaint, &QTimer::timeout, this, [this] { update(); });
}

QObject *ResidualPlot::source() const { return m_source; }

void ResidualPlot::setSource(QObject *source) {
  auto *runner = qobject_cast<SimulationRunner *>(source);
  if (runner == m_source)
    return;
  if (m_source)
    disconnect(m_source, nullptr, this, nullptr);
  m_source = runner;
  if (m_source)
    connect(m_source, &SimulationRunner::residualsChanged, this, [this] {
      if (!m_repaint.isActive())
        m_repaint.start();
    });
  emit sourceChanged();
  update();
}

QColor ResidualPlot::seriesColor(int index) { return QColor(plotColor(index)); }

void ResidualPlot::paint(QPainter *painter) {
  const QRectF area(46, 8, width() - 54, height() - 30);
  if (area.width() < 20 || area.height() < 20)
    return;
  QFont font = painter->font();
  font.setPixelSize(10);
  painter->setFont(font);

  const SolverLogParser *parser = m_source ? &m_source->parser() : nullptr;
  const QStringList fields = parser ? parser->fields() : QStringList();
  double tMin = 0;
  double tMax = 1;
  double rMin = 1e-6;
  double rMax = 1;
  bool any = false;
  for (const QString &field : fields) {
    for (const QPointF &point : parser->series(field)) {
      if (point.y() <= 0)
        continue;
      tMin = any ? std::min(tMin, point.x()) : point.x();
      tMax = any ? std::max(tMax, point.x()) : point.x();
      rMin = std::min(rMin, point.y());
      rMax = std::max(rMax, point.y());
      any = true;
    }
  }
  if (tMax <= tMin)
    tMax = tMin + 1;
  const double decadeMin = std::floor(std::log10(rMin));
  const double decadeMax = std::ceil(std::log10(rMax));
  const auto x = [&](double t) { return area.left() + (t - tMin) / (tMax - tMin) * area.width(); };
  const auto y = [&](double r) {
    return area.bottom() - (std::log10(r) - decadeMin) / std::max(1.0, decadeMax - decadeMin) * area.height();
  };

  // A line per decade
  painter->setPen(QPen(m_gridColor, 1));
  for (double decade = decadeMin; decade <= decadeMax; ++decade) {
    const double at = y(std::pow(10, decade));
    painter->drawLine(QPointF(area.left(), at), QPointF(area.right(), at));
    painter->setPen(m_textColor);
    painter->drawText(QRectF(0, at - 7, area.left() - 4, 14), Qt::AlignRight | Qt::AlignVCenter,
                      QStringLiteral("1e%1").arg(static_cast<int>(decade)));
    painter->setPen(QPen(m_gridColor, 1));
  }
  painter->drawRect(area);
  painter->setPen(m_textColor);
  painter->drawText(QRectF(area.left(), area.bottom() + 4, area.width(), 14), Qt::AlignLeft, QString::number(tMin, 'g', 4));
  painter->drawText(QRectF(area.left(), area.bottom() + 4, area.width(), 14), Qt::AlignRight, QString::number(tMax, 'g', 4));
  if (!any) {
    painter->drawText(area, Qt::AlignCenter, tr("Residuals appear here as the solver runs"));
    return;
  }

  for (int i = 0; i < fields.size(); ++i) {
    // Reduced to what each pixel column shows: a long run has hundreds of thousands
    PlotPath reduced;
    for (const QPointF &point : parser->series(fields[i])) {
      if (point.y() > 0)
        reduced.add(QPointF(x(point.x()), y(point.y())));
    }
    const QVector<QPointF> points = reduced.points();
    painter->setPen(QPen(seriesColor(i), 1.5));
    painter->drawPolyline(points.constData(), int(points.size()));
    // The legend, top right
    const QRectF key(area.right() - 70, area.top() + 4 + i * 13, 66, 12);
    painter->fillRect(QRectF(key.left(), key.center().y() - 1, 10, 2), seriesColor(i));
    painter->setPen(m_textColor);
    painter->drawText(key.adjusted(14, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, fieldSymbol(fields[i]));
  }
}
