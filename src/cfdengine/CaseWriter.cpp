#include "CaseWriter.h"

#include "DictRenderer.h"
#include "solvers/DictBuilder.h"
#include "solvers/ICaseLayout.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStringList>

namespace {

// The changed region only: lines shared at the start and the end are left out
QString describeChange(const QByteArray &before, const QByteArray &after) {
  const QStringList oldLines = QString::fromUtf8(before).split('\n');
  const QStringList newLines = QString::fromUtf8(after).split('\n');

  int start = 0;
  while (start < oldLines.size() && start < newLines.size() && oldLines[start] == newLines[start])
    ++start;
  int oldEnd = oldLines.size();
  int newEnd = newLines.size();
  while (oldEnd > start && newEnd > start && oldLines[oldEnd - 1] == newLines[newEnd - 1]) {
    --oldEnd;
    --newEnd;
  }

  QStringList change;
  for (int i = start; i < oldEnd; ++i)
    change << QStringLiteral("- ") + oldLines[i];
  for (int i = start; i < newEnd; ++i)
    change << QStringLiteral("+ ") + newLines[i];
  return change.join('\n');
}

} // namespace

QString contentHash(const QByteArray &contents) {
  return QString::fromLatin1(QCryptographicHash::hash(contents, QCryptographicHash::Sha256).toHex());
}

QString overwriteConflict(const QString &caseDirectory, const QString &relativePath,
                          const QByteArray &contents, const QString &recordedHash) {
  QFile file(QDir(caseDirectory).filePath(relativePath));
  if (!file.exists())
    return {};
  if (!file.open(QIODevice::ReadOnly))
    return QStringLiteral("Cannot read the existing file: ") + file.fileName();
  const QByteArray current = file.readAll();
  if (current == contents || contentHash(current) == recordedHash)
    return {};
  return describeChange(current, contents);
}

bool writeCaseFile(const QString &caseDirectory, const QString &relativePath,
                   const QByteArray &contents, QString *error) {
  const QString path = QDir(caseDirectory).filePath(relativePath);
  if (!QDir().mkpath(QFileInfo(path).path())) {
    *error = QStringLiteral("Cannot create directory for: ") + path;
    return false;
  }
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() || !file.commit()) {
    *error = QStringLiteral("Cannot write file: ") + path;
    return false;
  }
  return true;
}

bool restoreInitialFields(const QString &caseDirectory, QString *error) {
  const QDir caseDir(caseDirectory);
  const QString original = caseDir.filePath(CaseFile::originalInitialTime());
  const QString working = caseDir.filePath(CaseFile::initialTime());
  if (!QFileInfo(original).isDir()) {
    if (error)
      *error = QStringLiteral("The case has no %1 to start from: write the case again.").arg(CaseFile::originalInitialTime());
    return false;
  }
  // Replaced: what a step wrote there last time goes
  QDir(working).removeRecursively();
  QDir().mkpath(working);
  QDirIterator files(original, QDir::Files, QDirIterator::Subdirectories);
  while (files.hasNext()) {
    const QString from = files.next();
    const QString to = QDir(working).filePath(QDir(original).relativeFilePath(from));
    QDir().mkpath(QFileInfo(to).absolutePath());
    if (!QFile::copy(from, to)) {
      if (error)
        *error = QStringLiteral("Cannot copy %1 to %2.").arg(from, to);
      return false;
    }
  }
  return true;
}

bool writeDictionaries(const QString &caseDirectory, const DictBuilder &builder, QString *error) {
  for (const QString &path : builder.paths()) {
    if (!writeCaseFile(caseDirectory, path, renderFoamDictionary(*builder.find(path)), error))
      return false;
  }
  return true;
}
