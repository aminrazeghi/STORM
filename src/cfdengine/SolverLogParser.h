#ifndef SOLVERLOGPARSER_H
#define SOLVERLOGPARSER_H

#include <QMap>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>

/**
 * SolverLogParser — what a solver's output says as it runs: each time step, the
 * initial residual of each equation solved in it (the first solve of a field in a step,
 * as OpenFOAM's residual plots take it; Ux, Uy, Uz apart), the Courant number, whether
 * the residual control was met, the end, and a fatal error. It reads text in pieces, as
 * FoamJobRunner hands it over, so a line may arrive in two. The same for ESI and
 * Foundation logs: Foundation's time carries its unit, "Time = 1s".
 *
 * A residual that falls is not proof the solution is converged or right, and nothing
 * here says it is.
 */
class SolverLogParser {
public:
  // Returns whether a time step or residual was read
  bool feed(const QString &text);
  void reset();
  // Starts from earlier runs' residuals (ResidualHistory), which what is fed then follows
  void setHistory(const QMap<QString, QVector<QPointF>> &series, const QStringList &order);

  QStringList fields() const { return m_order; }
  // (time, initial residual) of a field, by time step
  QVector<QPointF> series(const QString &field) const { return m_series.value(field); }
  // The latest initial residual of each field
  QMap<QString, double> latest() const;
  double time() const { return m_time; }
  // The time steps read from the output
  int steps() const { return m_steps; }
  // With those of the earlier runs setHistory was given, as a continued run counts them
  int totalSteps() const { return m_historySteps + m_steps; }
  double courantMax() const { return m_courantMax; }
  // Volume of fluid: the latest largest Courant number at the interface, -1 before any
  double interfaceCourantMax() const { return m_interfaceCourantMax; }
  bool converged() const { return m_converged; }
  bool ended() const { return m_ended; }
  // The text after FOAM FATAL ERROR, up to the next blank line
  QString fatal() const { return m_fatal; }

private:
  void line(const QString &text);

  QString m_partial;
  QMap<QString, QVector<QPointF>> m_series;
  QStringList m_order;
  QStringList m_solvedThisStep;
  // The region being solved in a multi-region log, empty otherwise
  QString m_region;
  double m_time = 0;
  int m_steps = 0;
  int m_historySteps = 0;
  double m_courantMax = -1;
  double m_interfaceCourantMax = -1;
  bool m_converged = false;
  bool m_ended = false;
  bool m_inFatal = false;
  QString m_fatal;
};

#endif // !SOLVERLOGPARSER_H
