#include "SolverLogParser.h"

#include <QRegularExpression>
#include <QSet>

bool SolverLogParser::feed(const QString &text) {
  const int before = m_steps;
  int solvesBefore = 0;
  for (const auto &series : std::as_const(m_series))
    solvesBefore += series.size();
  m_partial += text;
  qsizetype newline = m_partial.indexOf(QLatin1Char('\n'));
  while (newline >= 0) {
    line(m_partial.left(newline));
    m_partial.remove(0, newline + 1);
    newline = m_partial.indexOf(QLatin1Char('\n'));
  }
  int solves = 0;
  for (const auto &series : std::as_const(m_series))
    solves += series.size();
  return m_steps != before || solves != solvesBefore;
}

void SolverLogParser::reset() { *this = SolverLogParser(); }

void SolverLogParser::setHistory(const QMap<QString, QVector<QPointF>> &series, const QStringList &order) {
  reset();
  m_series = series;
  m_order = order;
  // A step is a time any field was solved at
  QSet<double> times;
  for (const auto &points : series) {
    for (const QPointF &point : points)
      times.insert(point.x());
    if (!points.isEmpty())
      m_time = qMax(m_time, points.last().x());
  }
  m_historySteps = int(times.size());
}

QMap<QString, double> SolverLogParser::latest() const {
  QMap<QString, double> values;
  for (auto it = m_series.cbegin(); it != m_series.cend(); ++it) {
    if (!it.value().isEmpty())
      values.insert(it.key(), it.value().last().y());
  }
  return values;
}

void SolverLogParser::line(const QString &raw) {
  const QString text = raw.trimmed();
  static const QRegularExpression time(QStringLiteral(R"(^Time = ([-+0-9.eE]+)[a-zA-Z]*$)"));
  static const QRegularExpression solve(
      QStringLiteral(R"(Solving for (\S+), Initial residual = ([-+0-9.eE]+), Final residual = ([-+0-9.eE]+))"));
  static const QRegularExpression courant(QStringLiteral(R"(^Courant Number mean: ([-+0-9.eE]+) max: ([-+0-9.eE]+))"));
  static const QRegularExpression interfaceCourant(QStringLiteral(R"(^Interface Courant Number mean: ([-+0-9.eE]+) max: ([-+0-9.eE]+))"));

  if (m_inFatal) {
    if (text.isEmpty() && !m_fatal.isEmpty())
      m_inFatal = false;
    else if (!text.isEmpty())
      m_fatal += (m_fatal.isEmpty() ? QString() : QStringLiteral(" ")) + text;
    return;
  }
  if (text.contains(QLatin1String("FOAM FATAL"))) {
    m_inFatal = true;
    return;
  }
  if (const QRegularExpressionMatch match = time.match(text); match.hasMatch()) {
    m_time = match.captured(1).toDouble();
    ++m_steps;
    m_solvedThisStep.clear();
    m_region.clear();
    return;
  }
  // A multi-region solver names the region it solves next: "Solving for fluid region
  // TubeFluid", "Solving for solid region Bundle" (v2606's chtMultiRegion solvers), whose
  // fields are then <region>/<field>
  static const QRegularExpression region(QStringLiteral(R"(^Solving for (?:fluid|solid) region (\S+)$)"));
  if (const QRegularExpressionMatch match = region.match(text); match.hasMatch()) {
    m_region = match.captured(1);
    return;
  }
  if (const QRegularExpressionMatch match = solve.match(text); match.hasMatch()) {
    const QString field = m_region.isEmpty() ? match.captured(1) : m_region + QLatin1Char('/') + match.captured(1);
    // Later solves of a field in the same step (PISO's correctors) are not plotted
    if (m_solvedThisStep.contains(field))
      return;
    m_solvedThisStep << field;
    if (!m_series.contains(field))
      m_order << field;
    m_series[field].append(QPointF(m_time, match.captured(2).toDouble()));
    return;
  }
  if (const QRegularExpressionMatch match = courant.match(text); match.hasMatch()) {
    m_courantMax = match.captured(2).toDouble();
    return;
  }
  if (const QRegularExpressionMatch match = interfaceCourant.match(text); match.hasMatch()) {
    m_interfaceCourantMax = match.captured(2).toDouble();
    return;
  }
  if (text.contains(QLatin1String("solution converged in")) || text.contains(QLatin1String("reached convergence"))) {
    m_converged = true;
    return;
  }
  if (text == QLatin1String("End"))
    m_ended = true;
}
