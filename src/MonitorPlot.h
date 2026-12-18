#ifndef MONITORPLOT_H
#define MONITORPLOT_H

#include <QColor>
#include <QPointer>
#include <QQuickPaintedItem>

class QPainter;
#include <QStringList>

class MonitorView;

/**
 * MonitorPlot — one monitor's curves against time (or iteration) on a linear axis, as
 * MonitorView read them from its postProcessing files. It draws the curves named in
 * shown, each in its colour from MonitorView::curveColor, and repaints with each new value.
 * Its legend is QML's, so a curve can be shown or hidden by clicking it.
 */
class MonitorPlot : public QQuickPaintedItem {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(QObject *source READ source WRITE setSource NOTIFY sourceChanged)
  Q_PROPERTY(QString monitor MEMBER m_monitor NOTIFY styleChanged)
  // The names of the curves to draw
  Q_PROPERTY(QStringList shown MEMBER m_shown NOTIFY styleChanged)
  Q_PROPERTY(QColor textColor MEMBER m_textColor NOTIFY styleChanged)
  Q_PROPERTY(QColor gridColor MEMBER m_gridColor NOTIFY styleChanged)

public:
  explicit MonitorPlot(QQuickItem *parent = nullptr);

  QObject *source() const;
  void setSource(QObject *source);
  void paint(QPainter *painter) override;

  // Round steps for an axis from low to high, about count of them
  static QVector<double> ticks(double low, double high, int count);
  // The time axis under area: a line and a label at each round time, as many as fit
  // without touching, every label inside width
  static void drawTimeAxis(QPainter *painter, const QRectF &area, double tMin, double tMax, double width,
                           const QColor &textColor, const QColor &gridColor);

signals:
  void sourceChanged();
  void styleChanged();

private:
  QPointer<MonitorView> m_source;
  QString m_monitor;
  QStringList m_shown;
  QColor m_textColor = QColor(0xc8, 0xcd, 0xd6);
  QColor m_gridColor = QColor(0x3a, 0x40, 0x4c);
};

#endif // !MONITORPLOT_H
