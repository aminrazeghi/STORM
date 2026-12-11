#include "PlotPath.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

void PlotPath::add(const QPointF &point) {
  const qint64 key = qint64(std::floor(point.x()));
  const int at = m_count++;
  if (m_open && key == m_column.key) {
    m_column.last = point;
    m_column.lastAt = at;
    if (point.y() < m_column.low.y()) {
      m_column.low = point;
      m_column.lowAt = at;
    }
    if (point.y() > m_column.high.y()) {
      m_column.high = point;
      m_column.highAt = at;
    }
    return;
  }
  if (m_open)
    flush(m_column, m_points);
  m_column = {key, point, point, point, point, at, at, at, at};
  m_open = true;
}

QVector<QPointF> PlotPath::points() const {
  QVector<QPointF> all = m_points;
  if (m_open)
    flush(m_column, all);
  return all;
}

void PlotPath::flush(const Column &column, QVector<QPointF> &into) {
  std::array<std::pair<int, QPointF>, 4> kept = {{{column.firstAt, column.first},
                                                  {column.lowAt, column.low},
                                                  {column.highAt, column.high},
                                                  {column.lastAt, column.last}}};
  std::sort(kept.begin(), kept.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
  int previous = -1;
  for (const auto &[at, point] : kept) {
    if (at == previous)
      continue;
    into.append(point);
    previous = at;
  }
}
