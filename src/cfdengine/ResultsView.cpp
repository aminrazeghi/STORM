#include "ResultsView.h"

#include "../Logger.h"
#include "../ProjectManager.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

#include <algorithm>

ResultsView::ResultsView(ProjectManager *project, QObject *parent) : QObject(parent), m_project(project) {
  connect(m_project, &ProjectManager::projectOpened, this, &ResultsView::refresh);
  connect(this, &ResultsView::errorOccurred, this, [](const QString &message) { Logger::error(message); });
  refresh();
}

QStringList ResultsView::timeDirectories(const QString &directory) {
  static const QRegularExpression time(QStringLiteral("^[0-9][0-9.eE+-]*$"));
  QStringList list;
  for (const QString &name : QDir(directory).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
    bool number = false;
    name.toDouble(&number);
    if (number && time.match(name).hasMatch())
      list << name;
  }
  std::sort(list.begin(), list.end(), [](const QString &a, const QString &b) { return a.toDouble() < b.toDouble(); });
  return list;
}

void ResultsView::refresh() {
  QStringList times;
  if (m_project->hasCase()) {
    const QDir caseDirectory(m_project->caseDirectory());
    times = timeDirectories(caseDirectory.path());
    // Decomposed and not reconstructed: the times are in each processor's directory
    if (times.size() <= 1 && caseDirectory.exists(QStringLiteral("processor0")))
      times = timeDirectories(caseDirectory.filePath(QStringLiteral("processor0")));
  }
  if (times == m_times)
    return;
  m_times = times;
  emit changed();
}

void ResultsView::setParaviewPath(const QString &path) {
  if (path == m_paraviewPath)
    return;
  m_paraviewPath = path;
  emit changed();
}

QString ResultsView::paraviewProblem() const {
  if (!m_project->hasCase())
    return tr("Open a project with a case first.");
  const QString program = m_paraviewPath.isEmpty() ? QStandardPaths::findExecutable(QStringLiteral("paraview")) : m_paraviewPath;
  if (program.isEmpty() || !QFileInfo(program).isExecutable())
    return tr("ParaView was not found: set its path in Preferences.");
  return {};
}

bool ResultsView::openInParaView() {
  if (const QString problem = paraviewProblem(); !problem.isEmpty()) {
    emit errorOccurred(problem);
    return false;
  }
  const QString program = m_paraviewPath.isEmpty() ? QStandardPaths::findExecutable(QStringLiteral("paraview")) : m_paraviewPath;
  const QString marker = QDir(m_project->caseDirectory()).filePath(QStringLiteral("case.foam"));
  if (!QProcess::startDetached(program, {marker}, m_project->caseDirectory())) {
    emit errorOccurred(tr("Cannot start ParaView: %1").arg(program));
    return false;
  }
  Logger::info(tr("Opened the case in ParaView"));
  return true;
}
