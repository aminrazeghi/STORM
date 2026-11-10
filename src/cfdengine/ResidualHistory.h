#ifndef RESIDUALHISTORY_H
#define RESIDUALHISTORY_H

#include <QMap>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>

#include <limits>

/**
 * ResidualHistory — the initial residuals a case's runs wrote through the residuals
 * function object Ryujin puts in controlDict (functions/residuals): ESI's solverInfo,
 * postProcessing/residuals/<start>/solverInfo.dat with <field>_initial columns, or
 * Foundation's residuals, residuals.dat with a column per field. Both write a vector's
 * components apart (Ux, Uy, ...), as SolverLogParser reads them from the log, so a run
 * continued from its latest time plots on from the runs before it.
 */
namespace ResidualHistory {

// The function object's name in controlDict, and its directory in postProcessing
inline QString functionName() { return QStringLiteral("residuals"); }

struct Series {
  QMap<QString, QVector<QPointF>> points;
  // The fields in the order they first appear
  QStringList order;
};

// One file's rows; "N/A" and anything else that is not a number is skipped
Series parse(const QString &text);

// Every run's file, by its start time: a run that started at t replaces what earlier ones
// wrote after t, as it went on from there. Points after upTo are left out.
Series read(const QString &caseDirectory, double upTo = std::numeric_limits<double>::infinity());

} // namespace ResidualHistory

#endif // !RESIDUALHISTORY_H
