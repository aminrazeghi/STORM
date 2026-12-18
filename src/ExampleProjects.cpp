#include "ExampleProjects.h"

#include "cfdengine/GeometryConverter.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QVariantMap>
#include <algorithm>

namespace ExampleProjects {

namespace {

QJsonObject description(const QString &folder) {
  QFile file(QDir(folder).filePath(QStringLiteral("example.json")));
  if (!file.open(QIODevice::ReadOnly))
    return {};
  return QJsonDocument::fromJson(file.readAll()).object();
}

// A resource path as a URL QML's Image reads; a file on disk as a file URL
QString urlOf(const QString &path) {
  if (path.startsWith(QLatin1Char(':')))
    return QStringLiteral("qrc") + path;
  return QUrl::fromLocalFile(path).toString();
}

// Copied by reading and writing, as QFile::copy from resources makes the file read-only
bool copyFile(const QString &from, const QString &to, QString *error) {
  QFile source(from);
  if (!source.open(QIODevice::ReadOnly)) {
    *error = QStringLiteral("Cannot read ") + from;
    return false;
  }
  if (!QDir().mkpath(QFileInfo(to).absolutePath())) {
    *error = QStringLiteral("Cannot create directory: ") + QFileInfo(to).absolutePath();
    return false;
  }
  QFile target(to);
  if (!target.open(QIODevice::WriteOnly | QIODevice::Truncate) || target.write(source.readAll()) < 0) {
    *error = QStringLiteral("Cannot write ") + to;
    return false;
  }
  target.close();
  // Scripts such as Allrun stay executable
  if (QFileInfo(from).isExecutable() || from.endsWith(QLatin1String("/Allrun")) || from.endsWith(QLatin1String("/Allclean")))
    target.setPermissions(target.permissions() | QFileDevice::ExeOwner | QFileDevice::ExeUser);
  return true;
}

bool copyTree(const QString &from, const QString &to, QString *error) {
  const QDir root(from);
  QDirIterator files(from, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
  while (files.hasNext()) {
    const QString file = files.next();
    if (!copyFile(file, QDir(to).filePath(root.relativeFilePath(file)), error))
      return false;
  }
  return true;
}

} // namespace

QVariantList list(const QString &root) {
  QVariantList examples;
  for (const QString &id : QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
    const QString folder = QDir(root).filePath(id);
    const QJsonObject about = description(folder);
    if (about.isEmpty() || !QFileInfo(QDir(folder).filePath(QStringLiteral("case"))).isDir())
      continue;
    const QString preview = QDir(folder).filePath(QStringLiteral("preview.png"));
    const QJsonObject settings = projectSettings(folder);
    examples.append(QVariantMap{
        {QStringLiteral("id"), id},
        {QStringLiteral("title"), about.value(QStringLiteral("title")).toString(id)},
        {QStringLiteral("description"), about.value(QStringLiteral("description")).toString()},
        {QStringLiteral("source"), about.value(QStringLiteral("source")).toString()},
        {QStringLiteral("mesh"), about.value(QStringLiteral("mesh")).toString()},
        // The process counts it was set up with
        {QStringLiteral("meshProcessors"), qMax(1, settings.value(QStringLiteral("snappyHexMesh")).toObject()
                                                       .value(QStringLiteral("processors")).toInt(1))},
        {QStringLiteral("solverProcessors"), qMax(1, settings.value(QStringLiteral("physics")).toObject()
                                                         .value(QStringLiteral("values")).toObject()
                                                         .value(QStringLiteral("case/run/processors")).toInt(1))},
        {QStringLiteral("preview"), QFile::exists(preview) ? urlOf(preview) : QString()}});
  }
  std::sort(examples.begin(), examples.end(), [](const QVariant &a, const QVariant &b) {
    return a.toMap().value(QStringLiteral("title")).toString().localeAwareCompare(
               b.toMap().value(QStringLiteral("title")).toString()) < 0;
  });
  return examples;
}

QString folder(const QString &id, const QString &root) {
  if (id.isEmpty() || id.contains(QLatin1Char('/')) || id.startsWith(QLatin1Char('.')))
    return {};
  const QString path = QDir(root).filePath(id);
  return description(path).isEmpty() ? QString() : path;
}

QString meshMethod(const QString &id, const QString &root) {
  const QString path = folder(id, root);
  return path.isEmpty() ? QString() : description(path).value(QStringLiteral("mesh")).toString();
}

QVariantMap meshImport(const QString &id, const QString &root) {
  const QString path = folder(id, root);
  if (path.isEmpty())
    return {};
  const QJsonObject about = description(path);
  if (about.value(QStringLiteral("mesh")).toString() != QLatin1String("import"))
    return {};
  return about.value(QStringLiteral("meshImport")).toObject().toVariantMap();
}

QJsonObject projectSettings(const QString &exampleFolder) {
  QFile file(QDir(exampleFolder).filePath(QStringLiteral("project.json")));
  if (!file.open(QIODevice::ReadOnly))
    return {};
  return QJsonDocument::fromJson(file.readAll()).object();
}

QString freeName(const QString &parentDir, const QString &id) {
  const QDir parent(parentDir);
  QString name = id;
  for (int n = 2; parent.exists(name); ++n)
    name = id + QLatin1Char('_') + QString::number(n);
  return name;
}

bool copyGeometry(const QString &exampleFolder, const QString &projectDirectory, QString *error) {
  const QString geometry = QDir(exampleFolder).filePath(QStringLiteral("geometry"));
  if (!QFileInfo(geometry).isDir())
    return true;
  const QDir target(QDir(projectDirectory).filePath(QStringLiteral("geometry")));
  const QDir root(geometry);
  QDirIterator files(geometry, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
  while (files.hasNext()) {
    const QString file = files.next();
    const QString relative = root.relativeFilePath(file);
    // An OBJ is bundled for its size (motorBike's is 10 MB, its STL 80), and becomes the
    // STL the project lists, a solid of each group, as Import Geometry would make it
    if (QFileInfo(file).suffix().compare(QLatin1String("obj"), Qt::CaseInsensitive) == 0) {
      const QString stl = target.filePath(relative.chopped(4) + QStringLiteral(".stl"));
      if (!QDir().mkpath(QFileInfo(stl).absolutePath())) {
        *error = QStringLiteral("Cannot create directory: ") + QFileInfo(stl).absolutePath();
        return false;
      }
      const GeometryConverter::Result converted = GeometryConverter::objToStl(file, stl);
      if (!converted.error.isEmpty()) {
        *error = converted.error;
        return false;
      }
      continue;
    }
    if (!copyFile(file, target.filePath(relative), error))
      return false;
  }
  return true;
}

bool copyCase(const QString &exampleFolder, const QString &caseDirectory, QString *error) {
  if (!copyTree(QDir(exampleFolder).filePath(QStringLiteral("case")), caseDirectory, error))
    return false;
  // The tutorial's restore0Dir: 0/ is the run's working copy of 0.orig/
  const QDir original(QDir(caseDirectory).filePath(QStringLiteral("0.orig")));
  const QDir zero(QDir(caseDirectory).filePath(QStringLiteral("0")));
  if (original.exists() && zero.entryList(QDir::Files).isEmpty())
    return copyTree(original.path(), zero.path(), error);
  return true;
}

} // namespace ExampleProjects
