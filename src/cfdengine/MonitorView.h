#ifndef MONITORVIEW_H
#define MONITORVIEW_H

#include "MonitorFiles.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QRegularExpression>
#include <QTimer>
#include <QVariantMap>

class PhysicsSetup;
class ProjectManager;
class SimulationRunner;

/**
 * MonitorView — the run-time monitors of the case (the addons of addons.json whose
 * category is "monitor"), each with what its function object wrote: its curves, their
 * units, the latest values, and a state for the graphs panel. While the solver runs it
 * reads their postProcessing files every second; MonitorFiles reads only those that grew.
 *
 * A monitor's state is one of:
 * - recorded: it has values, and no run is going;
 * - running: it has values, and the solver is running;
 * - waiting: the solver is running, and it has written nothing yet;
 * - pending: nothing yet, and nothing running: values appear once the case runs;
 * - failed: the last run failed and it wrote nothing;
 * - invalid: its settings have an error (no patch chosen...), so the case cannot run;
 * - unavailable: this solver or OpenFOAM cannot record it, so it is not written;
 * - files: it writes fields or surfaces for the results, and has no graph.
 * Values from an earlier run stay until a run from the start deletes them.
 */
class MonitorView : public QObject {
  Q_OBJECT
  // The monitors' names, in the order they were added within each kind; changes only
  // when one is added or removed
  Q_PROPERTY(QStringList names READ names NOTIFY namesChanged)
  // Changes with every new value or state, for the graphs to repaint
  Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
  MonitorView(ProjectManager *project, PhysicsSetup *physics, SimulationRunner *simulation, QObject *parent = nullptr);

  QStringList names() const { return m_names; }
  int revision() const { return m_revision; }

  // {name, addon, label (its kind), group, about, explain, output, unit, state, message,
  //  path (its scope path), curves: [{name, index, unit, shown, latest, location, secondary}],
  //  points (the most of any curve), lastTime}
  Q_INVOKABLE QVariantMap monitor(const QString &name) const;
  // A curve's colour, the same in the graph and its legend
  Q_INVOKABLE QString curveColor(int index) const;
  // The values of a monitor, for its graph
  const MonitorFiles::Series *series(const QString &name) const;

  // Lists the monitors again from the setup, and reads their files
  Q_INVOKABLE void refresh();

signals:
  void namesChanged();
  void changed();

private:
  struct Monitor {
    QString name;
    QString addon;
    QString region;
    QJsonObject params;
    // Why it is not written, or its settings' first error
    QString unavailable;
    QString invalid;
    QStringList dirs;
    // Only these files of its directories (interfaceHeight's height.dat)
    QStringList files;
    // Read from the solver's logs instead: its program, the line, and its curves
    QString logProgram;
    QRegularExpression logPattern;
    QStringList logCurves;
    // The unit of each curve's field (probes), and of the monitor
    QString unit;
    QHash<QString, QString> fieldUnits;
    MonitorFiles::Reader reader;
    MonitorFiles::Series series;
  };

  void readFiles();
  void onRunState();
  QString state(const Monitor &monitor, QString &message) const;
  QString curveUnit(const Monitor &monitor, const QString &curve) const;

  ProjectManager *m_project;
  PhysicsSetup *m_physics;
  SimulationRunner *m_simulation;
  QStringList m_names;
  QHash<QString, Monitor> m_monitors;
  QTimer m_poll;
  int m_revision = 0;
};

#endif // !MONITORVIEW_H
