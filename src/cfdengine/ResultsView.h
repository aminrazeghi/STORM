#ifndef RESULTSVIEW_H
#define RESULTSVIEW_H

#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class ProjectManager;

/**
 * ResultsView — what the Results tab reads from the case: the times a run saved, and
 * opening the case in ParaView. Showing the results is VtkViewport's (showResults).
 */
class ResultsView : public QObject {
  Q_OBJECT
  // The saved times, oldest first, 0 included; from processor0 for a decomposed case
  Q_PROPERTY(QStringList times READ times NOTIFY changed)
  Q_PROPERTY(bool hasResults READ hasResults NOTIFY changed)
  // Time 0's starting fields count as results to show (after Simulation.initialize)
  Q_PROPERTY(bool initialShown READ initialShown WRITE setInitialShown NOTIFY changed)
  // Why ParaView cannot be opened; empty if it can
  Q_PROPERTY(QString paraviewProblem READ paraviewProblem NOTIFY changed)

public:
  explicit ResultsView(ProjectManager *project, QObject *parent = nullptr);

  QStringList times() const { return m_times; }
  // Times after 0, or 0 alone once its starting fields are to be looked at (initialShown)
  bool hasResults() const {
    return m_times.size() > 1 || (m_times.size() == 1 && (m_times.first() != QLatin1String("0") || m_initialShown));
  }
  bool initialShown() const { return m_initialShown; }
  void setInitialShown(bool shown) {
    if (shown == m_initialShown)
      return;
    m_initialShown = shown;
    emit changed();
  }
  QString paraviewProblem() const;
  // The ParaView that Open in ParaView starts, or empty
  QString paraviewProgram() const;
  void setParaviewPath(const QString &path);

  // Reads the times again, after a run
  Q_INVOKABLE void refresh();
  // Starts ParaView on the case's case.foam, apart from STORM
  Q_INVOKABLE bool openInParaView();

  // The streamlines' seed source (SeedSource), as JSON text: one of a type fitting a mesh
  // of these bounds; what the view draws of it, with or without its arrows; and it after
  // an arrow's drag
  Q_INVOKABLE QString defaultSeedSource(const QString &type, const QVariantList &bounds) const;
  Q_INVOKABLE QVariantMap seedSourceScene(const QString &sourceJson, bool withHandles) const;
  Q_INVOKABLE QString dragSeedSource(const QString &sourceJson, int handle, double distance, double step) const;
  // Why a source draws nothing, or empty
  Q_INVOKABLE QString seedSourceProblem(const QString &sourceJson) const;

  // The time directories of a case directory, sorted by time
  static QStringList timeDirectories(const QString &directory);
  // Whether a case's results are read from processor*/: decomposed and either without a
  // mesh of its own or not reconstructed since (processor0 has a later time; a parallel run
  // stopped before reconstructPar keeps the mesh blockMesh made, with time 0 alone)
  static bool readsDecomposed(const QString &caseDirectory);

signals:
  void changed();
  void errorOccurred(const QString &message);

private:
  ProjectManager *m_project;
  QString m_paraviewPath;
  QStringList m_times;
  bool m_initialShown = false;
};

#endif // !RESULTSVIEW_H
