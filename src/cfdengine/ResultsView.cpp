#include "ResultsView.h"

#include "../Logger.h"
#include "../ProjectManager.h"
#include "../TerminalLauncher.h"
#include "SeedSource.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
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

bool ResultsView::readsDecomposed(const QString &caseDirectory) {
  const QDir directory(caseDirectory);
  if (!directory.exists(QStringLiteral("processor0")))
    return false;
  if (!directory.exists(QStringLiteral("constant/polyMesh/boundary")))
    return true;
  const QStringList processor = timeDirectories(directory.filePath(QStringLiteral("processor0")));
  if (processor.isEmpty())
    return false;
  const QStringList own = timeDirectories(directory.path());
  return own.isEmpty() || processor.last().toDouble() > own.last().toDouble();
}

void ResultsView::refresh() {
  QStringList times;
  if (m_project->hasCase()) {
    const QDir caseDirectory(m_project->caseDirectory());
    // Decomposed and not reconstructed: the times are in each processor's directory
    times = timeDirectories(readsDecomposed(caseDirectory.path()) ? caseDirectory.filePath(QStringLiteral("processor0"))
                                                                  : caseDirectory.path());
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

QString ResultsView::paraviewProgram() const {
  // The path set in Preferences, or paraview on PATH when that is unset or unusable
  const QString chosen = m_paraviewPath.trimmed();
  const QFileInfo info(chosen);
  if (!chosen.isEmpty() && info.isFile() && info.isExecutable())
    return info.absoluteFilePath();
  return QStandardPaths::findExecutable(QStringLiteral("paraview"));
}

QString ResultsView::paraviewProblem() const {
  if (!m_project->hasCase())
    return tr("Open a project with a case first.");
  if (paraviewProgram().isEmpty())
    return m_paraviewPath.trimmed().isEmpty() ? tr("ParaView was not found: set its path in Preferences.")
                                              : tr("ParaView was not found at %1, nor on PATH: set its path in Preferences.").arg(m_paraviewPath.trimmed());
  return {};
}

bool ResultsView::openInParaView() {
  if (const QString problem = paraviewProblem(); !problem.isEmpty()) {
    emit errorOccurred(problem);
    return false;
  }
  const QString program = paraviewProgram();
  const QString marker = QDir(m_project->caseDirectory()).filePath(QStringLiteral("case.foam"));
  if (!QFile::exists(marker)) {
    // An empty file, as ParaView picks its reader by the extension
    QFile file(marker);
    if (!file.open(QIODevice::WriteOnly)) {
      emit errorOccurred(tr("Cannot write %1, which ParaView opens: %2").arg(marker, file.errorString()));
      return false;
    }
  }
  // Without what STORM set for itself, such as its Qt Quick style
  if (!TerminalLauncher::startDetached(program, {marker}, m_project->caseDirectory())) {
    emit errorOccurred(tr("Cannot start ParaView: %1").arg(program));
    return false;
  }
  Logger::info(tr("Opened the case in ParaView (%1)").arg(program));
  return true;
}

namespace {
QJsonObject parseSource(const QString &json) { return QJsonDocument::fromJson(json.toUtf8()).object(); }
QString text(const QJsonObject &object) { return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact)); }
} // namespace

QString ResultsView::defaultSeedSource(const QString &type, const QVariantList &bounds) const {
  std::array<double, 6> b{0, 1, 0, 1, 0, 1};
  if (bounds.size() == 6) {
    for (int i = 0; i < 6; ++i)
      b[size_t(i)] = bounds[i].toDouble();
  }
  return text(SeedSource::defaultSource(type, b));
}

QVariantMap ResultsView::seedSourceScene(const QString &sourceJson, bool withHandles) const {
  return SeedSource::scene(parseSource(sourceJson), withHandles);
}

QString ResultsView::dragSeedSource(const QString &sourceJson, int handle, double distance, double step) const {
  return text(SeedSource::dragged(parseSource(sourceJson), handle, distance, step));
}

QString ResultsView::seedSourceProblem(const QString &sourceJson) const {
  return SeedSource::problems(parseSource(sourceJson)).join(QLatin1Char(' '));
}
