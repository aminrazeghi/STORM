#include "ResidualPlot.h"

#include "cfdengine/FieldSymbols.h"
#include "cfdengine/PlotPalette.h"
#include "cfdengine/PlotPath.h"

#include "MonitorPlot.h"
#include "cfdengine/SimulationRunner.h"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>

ResidualPlot::ResidualPlot(QQuickItem *parent) : QQuickPaintedItem(parent) {
  setAntialiasing(true);
  connect(this, &ResidualPlot::styleChanged, this, [this] { update(); });
  m_repaint.setSingleShot(true);
  m_repaint.setInterval(250);
  connect(&m_repaint, &QTimer::timeout, this, [this] {
    update();
    emit legendChanged();
  });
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
  emit legendChanged();
  update();
}

QColor ResidualPlot::seriesColor(int index) { return QColor(plotColor(index)); }

bool ResidualPlot::seriesDashed(int index) { return (index / kPlotColors) % 2 == 1; }

QVariantList ResidualPlot::legend() const {
  QVariantList entries;
  if (!m_source)
    return entries;
  const SolverLogParser &parser = m_source->parser();
  const QStringList fields = parser.fields();
  for (int i = 0; i < fields.size(); ++i) {
    const QVector<QPointF> points = parser.series(fields[i]);
    QVariantMap entry{{QStringLiteral("name"), fields[i]},
                      {QStringLiteral("label"), fieldSymbol(fields[i])},
                      {QStringLiteral("color"), seriesColor(i).name()},
                      {QStringLiteral("dashed"), seriesDashed(i)},
                      {QStringLiteral("shown"), true}};
    if (!points.isEmpty())
      entry.insert(QStringLiteral("latest"), points.last().y());
    entries << entry;
  }
  return entries;
}

void ResidualPlot::paint(QPainter *painter) {
  QFont font = painter->font();
  font.setPixelSize(10);
  painter->setFont(font);
  const QFontMetrics metrics(font);

  const SolverLogParser *parser = m_source ? &m_source->parser() : nullptr;
  const QStringList fields = parser ? parser->fields() : QStringList();
  double tMin = 0;
  double tMax = 1;
  double rMin = 1e-6;
  double rMax = 1;
  bool any = false;
  for (const QString &field : fields) {
    if (m_hidden.contains(field))
      continue;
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
  // Room for the widest decade's label at the left, and the times below
  int labelWidth = 0;
  for (double decade = decadeMin; decade <= decadeMax; ++decade)
    labelWidth = std::max(labelWidth, metrics.horizontalAdvance(QStringLiteral("1e%1").arg(static_cast<int>(decade))));
  const QRectF area(labelWidth + 8, 8, width() - labelWidth - 16, height() - 10 - metrics.height() - 6);
  if (area.width() < 20 || area.height() < 20)
    return;
  const auto x = [&](double t) { return area.left() + (t - tMin) / (tMax - tMin) * area.width(); };
  const auto y = [&](double r) {
    return area.bottom() - (std::log10(r) - decadeMin) / std::max(1.0, decadeMax - decadeMin) * area.height();
  };

  // A line per decade, labelled while the labels do not touch
  const double decades = std::max(1.0, decadeMax - decadeMin);
  const int every = std::max(1, int(std::ceil((metrics.height() + 2) / (area.height() / decades))));
  for (double decade = decadeMin; decade <= decadeMax; ++decade) {
    const double at = y(std::pow(10, decade));
    painter->setPen(QPen(m_gridColor, 1));
    painter->drawLine(QPointF(area.left(), at), QPointF(area.right(), at));
    if (static_cast<int>(decadeMax - decade) % every != 0)
      continue;
    painter->setPen(m_textColor);
    painter->drawText(QRectF(0, at - 7, area.left() - 4, 14), Qt::AlignRight | Qt::AlignVCenter,
                      QStringLiteral("1e%1").arg(static_cast<int>(decade)));
  }
  painter->setPen(QPen(m_gridColor, 1));
  painter->drawRect(area);
  MonitorPlot::drawTimeAxis(painter, area, tMin, tMax, width(), m_textColor, m_gridColor);
  painter->setPen(m_textColor);
  if (!any) {
    painter->drawText(area, Qt::AlignCenter | Qt::TextWordWrap,
                      fields.isEmpty() ? tr("Residuals appear here as the solver runs") : tr("Every curve is hidden"));
    return;
  }

  painter->setClipRect(area.adjusted(-1, -1, 1, 1));
  for (int i = 0; i < fields.size(); ++i) {
    if (m_hidden.contains(fields[i]))
      continue;
    // Reduced to what each pixel column shows: a long run has hundreds of thousands
    PlotPath reduced;
    for (const QPointF &point : parser->series(fields[i])) {
      if (point.y() > 0)
        reduced.add(QPointF(x(point.x()), y(point.y())));
    }
    const QVector<QPointF> points = reduced.points();
    painter->setPen(QPen(seriesColor(i), 1.5, seriesDashed(i) ? Qt::DashLine : Qt::SolidLine));
    painter->drawPolyline(points.constData(), int(points.size()));
  }
}
