#ifndef RESIDUALPLOT_H
#define RESIDUALPLOT_H

#include <QColor>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QTimer>

class SimulationRunner;

/**
 * ResidualPlot — the initial residual of each equation against time (or iteration), on
 * a logarithmic axis, as a run reports them, with a legend. It draws what the runner's
 * SolverLogParser has read, and repaints with each new residual.
 */
class ResidualPlot : public QQuickPaintedItem {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(QObject *source READ source WRITE setSource NOTIFY sourceChanged)
  Q_PROPERTY(QColor textColor MEMBER m_textColor NOTIFY styleChanged)
  Q_PROPERTY(QColor gridColor MEMBER m_gridColor NOTIFY styleChanged)

public:
  explicit ResidualPlot(QQuickItem *parent = nullptr);

  QObject *source() const;
  void setSource(QObject *source);
  void paint(QPainter *painter) override;

  // The colour of the i-th series
  static QColor seriesColor(int index);

signals:
  void sourceChanged();
  void styleChanged();

private:
  QPointer<SimulationRunner> m_source;
  // New residuals arrive with each step: repainted at most this often, as the window
  // waits for each repaint
  QTimer m_repaint;
  QColor m_textColor = QColor(0xc8, 0xcd, 0xd6);
  QColor m_gridColor = QColor(0x3a, 0x40, 0x4c);
};

#endif // !RESIDUALPLOT_H
