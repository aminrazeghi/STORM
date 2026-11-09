#include "Snapshot.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>

namespace FileTree {

bool copy(const QString &from, const QString &to) {
  const QFileInfo source(from);
  if (!source.exists())
    return false;
  if (!QDir().mkpath(QFileInfo(to).absolutePath()))
    return false;
  if (!source.isDir())
    return QFile::copy(from, to);
  if (!QDir().mkpath(to))
    return false;
  const QDir directory(from);
  for (const QFileInfo &entry : directory.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System)) {
    if (!copy(entry.filePath(), QDir(to).filePath(entry.fileName())))
      return false;
  }
  return true;
}

bool move(const QString &from, const QString &to) {
  if (!QDir().mkpath(QFileInfo(to).absolutePath()))
    return false;
  if (QFileInfo(from).isDir() ? QDir().rename(from, to) : QFile::rename(from, to))
    return true;
  return copy(from, to) && remove(from);
}

bool remove(const QString &path) {
  const QFileInfo info(path);
  if (info.isSymLink() || info.isFile())
    return QFile::remove(path);
  if (info.isDir())
    return QDir(path).removeRecursively();
  return true;
}

} // namespace FileTree

namespace {

QString keptName(Snapshot::Kept kept) {
  switch (kept) {
  case Snapshot::Kept::Copied:
    return QStringLiteral("copied");
  case Snapshot::Kept::Moved:
    return QStringLiteral("moved");
  case Snapshot::Kept::Absent:
    break;
  }
  return QStringLiteral("absent");
}

QString filesDirectory(const QString &directory) { return QDir(directory).filePath(QStringLiteral("files")); }

} // namespace

QJsonValue Snapshot::valueAt(const QJsonObject &document, const QString &path) {
  const QStringList keys = path.split(QLatin1Char('/'));
  QJsonValue value = document;
  for (const QString &key : keys) {
    if (!value.isObject() || !value.toObject().contains(key))
      return QJsonValue(QJsonValue::Undefined);
    value = value.toObject().value(key);
  }
  return value;
}

void Snapshot::setValueAt(QJsonObject &document, const QString &path, const QJsonValue &value) {
  const int slash = path.indexOf(QLatin1Char('/'));
  if (slash < 0) {
    if (value.isUndefined())
      document.remove(path);
    else
      document.insert(path, value);
    return;
  }
  const QString key = path.left(slash);
  QJsonObject child = document.value(key).toObject();
  setValueAt(child, path.mid(slash + 1), value);
  document.insert(key, child);
}

bool Snapshot::capture(const QString &directory, const QString &projectDirectory, const QJsonObject &document,
                       const QStringList &documentPaths, const QStringList &copied, const QStringList &moved, QString *error) {
  m_directory = directory;
  m_documentPaths = documentPaths;
  m_document = {};
  m_files.clear();
  for (const QString &path : documentPaths) {
    if (const QJsonValue value = valueAt(document, path); !value.isUndefined())
      m_document.insert(path, value);
  }
  if (!QDir().mkpath(directory)) {
    if (error)
      *error = QStringLiteral("Cannot create %1").arg(directory);
    return false;
  }
  const QDir project(projectDirectory);
  const QDir kept(filesDirectory(directory));
  const auto fail = [&](const QString &message) {
    // What was moved goes back
    for (const File &file : std::as_const(m_files)) {
      if (file.kept == Kept::Moved)
        FileTree::move(kept.filePath(file.path), project.filePath(file.path));
    }
    QDir(directory).removeRecursively();
    m_files.clear();
    if (error)
      *error = message;
    return false;
  };
  QStringList seen;
  const auto keep = [&](const QString &path, bool move) {
    const QString clean = QDir::cleanPath(path);
    if (clean.isEmpty() || seen.contains(clean))
      return true;
    seen.append(clean);
    if (!QFileInfo::exists(project.filePath(clean))) {
      m_files.append({clean, Kept::Absent});
      return true;
    }
    const bool done = move ? FileTree::move(project.filePath(clean), kept.filePath(clean))
                           : FileTree::copy(project.filePath(clean), kept.filePath(clean));
    if (!done)
      return false;
    m_files.append({clean, move ? Kept::Moved : Kept::Copied});
    return true;
  };
  for (const QString &path : moved) {
    if (!keep(path, true))
      return fail(QStringLiteral("Cannot move %1 into the undo history").arg(project.filePath(path)));
  }
  for (const QString &path : copied) {
    if (!keep(path, false))
      return fail(QStringLiteral("Cannot copy %1 into the undo history").arg(project.filePath(path)));
  }
  return true;
}

bool Snapshot::restoreFiles(const QString &projectDirectory, QString *error) const {
  const QDir project(projectDirectory);
  const QDir kept(filesDirectory(m_directory));
  for (const File &file : m_files) {
    const QString target = project.filePath(file.path);
    if (!FileTree::remove(target)) {
      if (error)
        *error = QStringLiteral("Cannot remove %1").arg(target);
      return false;
    }
    if (file.kept == Kept::Absent)
      continue;
    if (!FileTree::move(kept.filePath(file.path), target)) {
      if (error)
        *error = QStringLiteral("Cannot put back %1").arg(target);
      return false;
    }
  }
  return true;
}

void Snapshot::discard() const {
  if (!m_directory.isEmpty())
    QDir(m_directory).removeRecursively();
}

QJsonObject Snapshot::toJson() const {
  QJsonArray files;
  for (const File &file : m_files)
    files.append(QJsonObject{{QStringLiteral("path"), file.path}, {QStringLiteral("kept"), keptName(file.kept)}});
  return {{QStringLiteral("document"), m_document},
          {QStringLiteral("documentPaths"), QJsonArray::fromStringList(m_documentPaths)},
          {QStringLiteral("files"), files}};
}

Snapshot Snapshot::fromJson(const QString &directory, const QJsonObject &json) {
  Snapshot snapshot;
  snapshot.m_directory = directory;
  snapshot.m_document = json.value(QStringLiteral("document")).toObject();
  for (const QJsonValue &path : json.value(QStringLiteral("documentPaths")).toArray())
    snapshot.m_documentPaths.append(path.toString());
  for (const QJsonValue &value : json.value(QStringLiteral("files")).toArray()) {
    const QJsonObject entry = value.toObject();
    const QString kept = entry.value(QStringLiteral("kept")).toString();
    snapshot.m_files.append({entry.value(QStringLiteral("path")).toString(),
                             kept == QLatin1String("copied") ? Kept::Copied
                             : kept == QLatin1String("moved") ? Kept::Moved
                                                              : Kept::Absent});
  }
  return snapshot;
}
