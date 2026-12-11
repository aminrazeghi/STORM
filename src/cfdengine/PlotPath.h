#ifndef PLOTPATH_H
#define PLOTPATH_H

#include <QPointF>
#include <QVector>

/**
 * A curve's points, already in pixels, reduced to what can be seen: in each column of
 * one pixel, its first, lowest, highest, and last point, in their order. Drawn as a
 * line, it looks the same as every point drawn, with at most four points a column, so
 * a run of a million steps paints as fast as one of a thousand (ResidualPlot,
 * MonitorPlot: stroking every point of a long run on each step kept the render thread,
 * and the window waiting on it, busy).
 *
 * Points are added in order of x; a point going back in x starts a column of its own.
 */
class PlotPath {
public:
  void add(const QPointF &point);
  // The points kept, the column being filled included
  QVector<QPointF> points() const;

private:
  struct Column {
    qint64 key = 0;
    QPointF first, last, low, high;
    int firstAt = 0, lastAt = 0, lowAt = 0, highAt = 0;
  };
  static void flush(const Column &column, QVector<QPointF> &into);

  QVector<QPointF> m_points;
  Column m_column;
  bool m_open = false;
  int m_count = 0;
};

#endif // PLOTPATH_H
