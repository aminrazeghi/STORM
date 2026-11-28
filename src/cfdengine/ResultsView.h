#ifndef RESULTSVIEW_H
#define RESULTSVIEW_H

#include <QObject>
#include <QStringList>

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
  // Why ParaView cannot be opened; empty if it can
  Q_PROPERTY(QString paraviewProblem READ paraviewProblem NOTIFY changed)

public:
  explicit ResultsView(ProjectManager *project, QObject *parent = nullptr);

  QStringList times() const { return m_times; }
  bool hasResults() const { return m_times.size() > 1 || (m_times.size() == 1 && m_times.first() != QLatin1String("0")); }
  QString paraviewProblem() const;
  // The ParaView that Open in ParaView starts, or empty
  QString paraviewProgram() const;
  void setParaviewPath(const QString &path);

  // Reads the times again, after a run
  Q_INVOKABLE void refresh();
  // Starts ParaView on the case's case.foam, apart from STORM
  Q_INVOKABLE bool openInParaView();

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
};

#endif // !RESULTSVIEW_H
