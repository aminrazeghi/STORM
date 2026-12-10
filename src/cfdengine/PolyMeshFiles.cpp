#include "PolyMeshFiles.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>

#include <cstring>

namespace PolyMeshFiles {

namespace {

const QString kPolyMesh = QStringLiteral("constant/polyMesh");

// Skips whitespace and // and /* */ comments; false at the end of the data
bool skipBlank(const QByteArray &data, qsizetype &at) {
  while (at < data.size()) {
    const char c = data[at];
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
      ++at;
    } else if (c == '/' && at + 1 < data.size() && data[at + 1] == '/') {
      const qsizetype end = data.indexOf('\n', at);
      at = end < 0 ? data.size() : end + 1;
    } else if (c == '/' && at + 1 < data.size() && data[at + 1] == '*') {
      const qsizetype end = data.indexOf("*/", at + 2);
      at = end < 0 ? data.size() : end + 2;
    } else {
      return true;
    }
  }
  return false;
}

// One more than the highest label of owner's list, read in pieces so a large file
// takes little memory
qint64 cellsFromOwner(QFile &owner) {
  // The header and the list's start are in the first few kB
  const QByteArray head = owner.read(65536);
  const qsizetype foamFile = head.indexOf("FoamFile");
  const qsizetype headerEnd = foamFile < 0 ? -1 : head.indexOf('}', foamFile);
  if (headerEnd < 0)
    return 0;
  const QString header = QString::fromLatin1(head.left(headerEnd));
  const bool binary = QRegularExpression(QStringLiteral(R"(\bformat\s+binary\s*;)")).match(header).hasMatch();
  const QRegularExpressionMatch arch = QRegularExpression(QStringLiteral(R"(label\s*=\s*(\d+))")).match(header);
  const int labelBytes = arch.hasMatch() && arch.captured(1) == QLatin1String("64") ? 8 : 4;

  qsizetype at = headerEnd + 1;
  if (!skipBlank(head, at))
    return 0;
  qint64 count = 0;
  while (at < head.size() && head[at] >= '0' && head[at] <= '9')
    count = count * 10 + (head[at++] - '0');
  if (!skipBlank(head, at) || head[at] != '(' || count <= 0)
    return 0;
  ++at;
  owner.seek(at);

  qint64 highest = -1;
  if (binary) {
    qint64 left = count * labelBytes;
    while (left > 0) {
      const QByteArray piece = owner.read(qMin<qint64>(left, 1 << 22));
      if (piece.isEmpty() || piece.size() % labelBytes != 0)
        return 0;
      left -= piece.size();
      for (qsizetype i = 0; i < piece.size(); i += labelBytes) {
        qint64 label;
        if (labelBytes == 8) {
          std::memcpy(&label, piece.constData() + i, 8);
        } else {
          qint32 small;
          std::memcpy(&small, piece.constData() + i, 4);
          label = small;
        }
        highest = qMax(highest, label);
      }
    }
    return highest + 1;
  }

  // ASCII: numbers until ')', a number possibly split between pieces
  qint64 number = 0;
  bool inNumber = false;
  while (true) {
    const QByteArray piece = owner.read(1 << 22);
    if (piece.isEmpty())
      return 0;
    for (const char c : piece) {
      if (c >= '0' && c <= '9') {
        number = number * 10 + (c - '0');
        inNumber = true;
        continue;
      }
      if (inNumber) {
        highest = qMax(highest, number);
        number = 0;
        inNumber = false;
      }
      if (c == ')')
        return highest + 1;
    }
  }
}

} // namespace

QStringList meshDirectories(const QString &caseDirectory) {
  const QDir directory(caseDirectory);
  if (directory.exists(kPolyMesh + QStringLiteral("/boundary")))
    return {kPolyMesh};
  QStringList directories;
  for (const QString &processor : directory.entryList({QStringLiteral("processor*")}, QDir::Dirs | QDir::NoDotAndDotDot)) {
    const QString mesh = processor + QLatin1Char('/') + kPolyMesh;
    if (directory.exists(mesh + QStringLiteral("/boundary")))
      directories << mesh;
  }
  return directories;
}

qint64 cells(const QString &polyMeshDirectory) {
  QFile owner(QDir(polyMeshDirectory).filePath(QStringLiteral("owner")));
  if (!owner.open(QIODevice::ReadOnly))
    return 0;
  static const QRegularExpression note(QStringLiteral(R"(nCells:\s*(\d+))"));
  const QRegularExpressionMatch match = note.match(QString::fromLatin1(owner.peek(4096)));
  if (match.hasMatch())
    return match.captured(1).toLongLong();
  return cellsFromOwner(owner);
}

qint64 caseCells(const QString &caseDirectory) {
  qint64 total = 0;
  for (const QString &directory : meshDirectories(caseDirectory))
    total += cells(QDir(caseDirectory).filePath(directory));
  return total;
}

qint64 caseMeshBytes(const QString &caseDirectory) {
  qint64 total = 0;
  for (const QString &directory : meshDirectories(caseDirectory)) {
    const QDir mesh(QDir(caseDirectory).filePath(directory));
    for (const char *name : {"points", "faces", "owner", "neighbour", "boundary"}) {
      for (const QString &file : {QString::fromLatin1(name), QString::fromLatin1(name) + QStringLiteral(".gz")}) {
        const QFileInfo info(mesh.filePath(file));
        if (info.isFile())
          total += info.size();
      }
    }
  }
  return total;
}

bool renamePatchInTimes(const QString &caseDirectory, const QString &region, const QString &from, const QString &to,
                        int *fieldsRenamed, QString *error) {
  if (fieldsRenamed)
    *fieldsRenamed = 0;
  const QDir directory(caseDirectory);
  QStringList places{QString()};
  for (const QString &processor : directory.entryList({QStringLiteral("processor*")}, QDir::Dirs | QDir::NoDotAndDotDot))
    places << processor + QLatin1Char('/');
  // A patch's entry: its name at the start of a line, before its dictionary
  const QRegularExpression entry(QStringLiteral("^([ \\t]*)") + QRegularExpression::escape(from) + QStringLiteral("([ \\t\\r\\n]*\\{)"),
                                 QRegularExpression::MultilineOption);
  QMap<QString, QByteArray> rewritten;
  for (const QString &place : std::as_const(places)) {
    for (const QString &time : QDir(directory.filePath(place)).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
      bool number = false;
      const double value = time.toDouble(&number);
      if (!number || value == 0)
        continue;
      const QString fields = place + time + (region.isEmpty() ? QString() : QLatin1Char('/') + region);
      for (const QFileInfo &file : QDir(directory.filePath(fields)).entryInfoList(QDir::Files)) {
        if (file.suffix() == QLatin1String("gz")) {
          if (error)
            *error = QStringLiteral("%1 is compressed, so the fields of the saved times cannot be renamed.").arg(fields + QLatin1Char('/') + file.fileName());
          return false;
        }
        QFile in(file.filePath());
        if (!in.open(QIODevice::ReadOnly)) {
          if (error)
            *error = QStringLiteral("Cannot read %1.").arg(file.filePath());
          return false;
        }
        const QByteArray data = in.readAll();
        // Only what follows boundaryField: the internal field may be binary
        const qsizetype start = data.indexOf("boundaryField");
        if (start < 0)
          continue;
        // Latin-1 keeps every byte as it is
        QString tail = QString::fromLatin1(data.constData() + start, data.size() - start);
        int count = 0;
        for (auto it = entry.globalMatch(tail); it.hasNext(); it.next())
          ++count;
        if (count == 0)
          continue;
        if (count > 1) {
          if (error)
            *error = QStringLiteral("%1 names %2 more than once, so the saved times were left alone.").arg(file.filePath(), from);
          return false;
        }
        tail.replace(entry, QStringLiteral("\\1") + to + QStringLiteral("\\2"));
        rewritten.insert(file.filePath(), data.left(start) + tail.toLatin1());
      }
    }
  }
  // Every file read first, so one that cannot be read leaves them all as they were
  for (auto it = rewritten.cbegin(); it != rewritten.cend(); ++it) {
    QSaveFile out(it.key());
    if (!out.open(QIODevice::WriteOnly) || out.write(it.value()) != it.value().size() || !out.commit()) {
      if (error)
        *error = QStringLiteral("Cannot write %1.").arg(it.key());
      return false;
    }
  }
  if (fieldsRenamed)
    *fieldsRenamed = int(rewritten.size());
  return true;
}

} // namespace PolyMeshFiles
