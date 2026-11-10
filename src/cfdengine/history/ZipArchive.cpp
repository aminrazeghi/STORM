#include "ZipArchive.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <array>
#include <limits>

namespace {

quint32 crc32(const QByteArray &data) {
  static const std::array<quint32, 256> table = [] {
    std::array<quint32, 256> entries{};
    for (quint32 n = 0; n < 256; ++n) {
      quint32 c = n;
      for (int k = 0; k < 8; ++k)
        c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      entries[n] = c;
    }
    return entries;
  }();
  quint32 crc = 0xFFFFFFFFu;
  for (const char byte : data)
    crc = table[(crc ^ static_cast<quint8>(byte)) & 0xFF] ^ (crc >> 8);
  return crc ^ 0xFFFFFFFFu;
}

void put16(QByteArray &out, quint16 value) {
  out.append(char(value & 0xFF));
  out.append(char((value >> 8) & 0xFF));
}
void put32(QByteArray &out, quint32 value) {
  put16(out, quint16(value & 0xFFFF));
  put16(out, quint16(value >> 16));
}

// MS-DOS time and date, which zip stores
quint16 dosTime(const QDateTime &time) {
  const QTime t = time.time();
  return quint16((t.hour() << 11) | (t.minute() << 5) | (t.second() / 2));
}
quint16 dosDate(const QDateTime &time) {
  const QDate d = time.date();
  return quint16(((qMax(d.year(), 1980) - 1980) << 9) | (d.month() << 5) | d.day());
}

quint32 unixMode(const QFileInfo &info) {
  quint32 mode = info.isDir() ? 0040000 : 0100000;
  const QFileDevice::Permissions p = info.permissions();
  if (p & QFileDevice::ReadOwner) mode |= 0400;
  if (p & QFileDevice::WriteOwner) mode |= 0200;
  if (p & QFileDevice::ExeOwner) mode |= 0100;
  if (p & QFileDevice::ReadGroup) mode |= 040;
  if (p & QFileDevice::WriteGroup) mode |= 020;
  if (p & QFileDevice::ExeGroup) mode |= 010;
  if (p & QFileDevice::ReadOther) mode |= 04;
  if (p & QFileDevice::WriteOther) mode |= 02;
  if (p & QFileDevice::ExeOther) mode |= 01;
  return mode;
}

constexpr quint64 kLimit = std::numeric_limits<quint32>::max();

} // namespace

bool ZipArchive::writeFolder(const QString &folder, const QString &zipFile, QString *error) {
  const auto fail = [error](const QString &message) {
    if (error)
      *error = message;
    return false;
  };
  const QFileInfo root(folder);
  if (!root.isDir())
    return fail(QObject::tr("%1 is not a folder.").arg(folder));

  // Directories first, so empty ones are kept, then files, in a stable order
  QStringList paths{root.absoluteFilePath()};
  QDirIterator it(root.absoluteFilePath(), QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
  while (it.hasNext())
    paths << it.next();
  paths.sort();

  QSaveFile out(zipFile);
  if (!out.open(QIODevice::WriteOnly))
    return fail(QObject::tr("Cannot write %1: %2").arg(zipFile, out.errorString()));

  QByteArray central;
  quint64 offset = 0;
  quint16 count = 0;
  const QDir base = QFileInfo(root.absoluteFilePath()).dir();
  for (const QString &path : paths) {
    const QFileInfo info(path);
    if (info.isSymLink())
      continue;
    QString name = base.relativeFilePath(path);
    QByteArray data;
    if (info.isDir()) {
      name += QLatin1Char('/');
    } else {
      QFile file(path);
      if (!file.open(QIODevice::ReadOnly))
        return fail(QObject::tr("Cannot read %1: %2").arg(path, file.errorString()));
      if (quint64(file.size()) > kLimit)
        return fail(QObject::tr("%1 is over 4 GiB, which this zip cannot hold. Export without zipping.").arg(path));
      data = file.readAll();
    }
    const quint32 crc = crc32(data);
    // qCompress: a 4-byte length, a 2-byte zlib header, raw deflate, a 4-byte Adler-32
    QByteArray stored = data;
    quint16 method = 0;
    if (!data.isEmpty()) {
      const QByteArray zlib = qCompress(data, 6);
      if (zlib.size() > 10 && zlib.size() - 10 < data.size()) {
        stored = zlib.mid(6, zlib.size() - 10);
        method = 8;
      }
    }
    if (offset + quint64(stored.size()) > kLimit || count == std::numeric_limits<quint16>::max())
      return fail(QObject::tr("The export is over 4 GiB or 65535 files, which this zip cannot hold. Export without zipping."));

    const QByteArray nameBytes = name.toUtf8();
    const QDateTime modified = info.lastModified();
    QByteArray local;
    put32(local, 0x04034b50);
    put16(local, 20);
    put16(local, 0x0800); // names are UTF-8
    put16(local, method);
    put16(local, dosTime(modified));
    put16(local, dosDate(modified));
    put32(local, crc);
    put32(local, quint32(stored.size()));
    put32(local, quint32(data.size()));
    put16(local, quint16(nameBytes.size()));
    put16(local, 0);
    local += nameBytes;

    put32(central, 0x02014b50);
    put16(central, (3 << 8) | 20); // made on Unix, so the permissions below are read
    put16(central, 20);
    put16(central, 0x0800);
    put16(central, method);
    put16(central, dosTime(modified));
    put16(central, dosDate(modified));
    put32(central, crc);
    put32(central, quint32(stored.size()));
    put32(central, quint32(data.size()));
    put16(central, quint16(nameBytes.size()));
    put16(central, 0);
    put16(central, 0);
    put16(central, 0);
    put16(central, 0);
    put32(central, (unixMode(info) << 16) | (info.isDir() ? 0x10 : 0));
    put32(central, quint32(offset));
    central += nameBytes;

    if (out.write(local) != local.size() || out.write(stored) != stored.size())
      return fail(QObject::tr("Cannot write %1: %2").arg(zipFile, out.errorString()));
    offset += quint64(local.size() + stored.size());
    ++count;
  }
  if (offset + quint64(central.size()) > kLimit)
    return fail(QObject::tr("The export is over 4 GiB, which this zip cannot hold. Export without zipping."));

  QByteArray end;
  put32(end, 0x06054b50);
  put16(end, 0);
  put16(end, 0);
  put16(end, count);
  put16(end, count);
  put32(end, quint32(central.size()));
  put32(end, quint32(offset));
  put16(end, 0);
  if (out.write(central) != central.size() || out.write(end) != end.size() || !out.commit())
    return fail(QObject::tr("Cannot write %1: %2").arg(zipFile, out.errorString()));
  return true;
}
