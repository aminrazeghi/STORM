#ifndef MONITORFILES_H
#define MONITORFILES_H

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QPointF>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>

#include <limits>

/**
 * MonitorFiles — what a run's function objects wrote, read back for the graphs: the
 * files of postProcessing/<name>/<start>/, one directory per run, in the layout both
 * forks share. A header line "# Time <column>..." names the columns, and each row is a
 * time and its values, separated by tabs or spaces:
 *
 * - a number is a value (sum(phi), Cd, min);
 * - "(x y z)" is a vector: its magnitude, and its components as secondary curves;
 *   "((x y z) (x y z))" is several, named from the header ("forces(pressure viscous)");
 * - a vector after a value, under a "location" header, is where that value is
 *   (fieldMinMax, volFieldValue's writeLocation): kept as that curve's latest location;
 * - a word is a label of the row (yPlus's patch, fieldMinMax's field), which prefixes
 *   the names of the row's values, as such files hold a row per patch or field;
 * - a cell or processor number is left out.
 *
 * A file without the .dat extension is a probe's field (postProcessing/probes/0/U),
 * its columns numbered probes. Several .dat files in one directory (ESI's force.dat and
 * moment.dat) prefix their curves with their names. A "# Location 0 1" row before the
 * header numbers groups of columns (interfaceHeight's hB and hL of each location), which
 * then name their curves "hB 0", "hL 0", "hB 1". A run continued from time t writes
 * a directory of its own: it replaces what earlier runs wrote after t.
 */
namespace MonitorFiles {

struct Curve {
  QString name;
  QVector<QPointF> points;
  // A vector's component: hidden until asked for
  bool secondary = false;
  // Where the latest value is, "(x y z)", for a minimum or maximum
  QString location;
};

struct Series {
  QVector<Curve> curves;

  int indexOf(const QString &name) const;
  const Curve *curve(const QString &name) const;
  bool isEmpty() const;
  // The latest time of any curve, or -infinity when there are none
  double lastTime() const;
  void append(const QString &name, double time, double value, bool secondary);
  // Adds another's points after its own, curve by curve
  void merge(const Series &other);
  // Drops the points after a time, as a run continued from it replaced them
  void cutAfter(double time);
};

// The words of a line, a parenthesised group (with what precedes it) being one:
// "1  areaAverage(U)  (7.49 -4.4e-04 0)" → ["1", "areaAverage(U)", "(7.49 -4.4e-04 0)"]
QStringList tokens(const QString &line);

// A monitor's directories in postProcessing: its spec's dirs ("${item}_min"), or its name
QStringList directories(const QJsonObject &monitorSpec, const QString &item);

// One file's text. prefix starts each curve's name; probes is true for a probe's field
// file, whose numbered columns are probes.
Series parse(const QString &text, const QString &prefix = {}, bool probes = false);

// A solver's log: each line matching pattern gives a value per capture, named by curves,
// at the time of the next "Time = " line (the solvers print their Courant numbers before
// the step's time); a match with no time after it is left out
Series parseLog(const QString &text, const QRegularExpression &pattern, const QStringList &curves);

/** Reads one monitor's directories, reusing what it read of files that did not change
 *  since, by their size and time: a running solver appends to them every step. */
class Reader {
public:
  // Every run's files in postProcessing/<dir> for each of dirs, in order of their start;
  // points after upTo are left out
  Series read(const QString &caseDirectory, const QStringList &dirs, double upTo = std::numeric_limits<double>::infinity(),
              const QStringList &files = {});
  // Every log of the program in logs/ (<program>-<stamp>.log, in the order they were
  // written), each later run replacing what earlier ones had from its first time on
  Series readLogs(const QString &caseDirectory, const QString &program, const QRegularExpression &pattern,
                  const QStringList &curves);
  void clear() { m_files.clear(); }

private:
  struct File {
    qint64 size = -1;
    QDateTime modified;
    Series series;
  };
  QHash<QString, File> m_files;
};

} // namespace MonitorFiles

#endif // !MONITORFILES_H
