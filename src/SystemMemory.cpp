#include "SystemMemory.h"

#include <QFile>
#include <QRegularExpression>

#ifdef Q_OS_WIN
#include <windows.h>
#include <psapi.h>
#endif

namespace {

// "<key>:   123 kB" in bytes, or -1
qint64 kilobytes(const QString &text, const QString &key) {
  const QRegularExpression line(QStringLiteral("^%1:\\s*(\\d+)\\s*kB").arg(QRegularExpression::escape(key)),
                                QRegularExpression::MultilineOption);
  const QRegularExpressionMatch match = line.match(text);
  return match.hasMatch() ? match.captured(1).toLongLong() * 1024 : -1;
}

QString readProc(const QString &path) {
  QFile file(path);
  // /proc files report no size, so read to the end
  return file.open(QIODevice::ReadOnly) ? QString::fromLatin1(file.readAll()) : QString();
}

} // namespace

SystemMemory::SystemMemory(int intervalMs, QObject *parent) : QObject(parent) {
  refresh();
  if (intervalMs > 0) {
    connect(&m_timer, &QTimer::timeout, this, &SystemMemory::refresh);
    m_timer.start(intervalMs);
  }
}

std::pair<qint64, qint64> SystemMemory::parseMemInfo(const QString &text) {
  const qint64 total = kilobytes(text, QStringLiteral("MemTotal"));
  qint64 available = kilobytes(text, QStringLiteral("MemAvailable"));
  if (total <= 0)
    return {0, 0};
  // Kernels before 3.14 have no MemAvailable
  if (available < 0) {
    available = 0;
    for (const char *key : {"MemFree", "Buffers", "Cached"})
      available += qMax<qint64>(0, kilobytes(text, QLatin1String(key)));
  }
  return {total, qBound<qint64>(0, total - available, total)};
}

qint64 SystemMemory::parseResident(const QString &text) {
  return qMax<qint64>(0, kilobytes(text, QStringLiteral("VmRSS")));
}

void SystemMemory::refresh() {
  qint64 process = 0, used = 0, total = 0;
#if defined(Q_OS_LINUX)
  std::tie(total, used) = parseMemInfo(readProc(QStringLiteral("/proc/meminfo")));
  process = parseResident(readProc(QStringLiteral("/proc/self/status")));
#elif defined(Q_OS_WIN)
  MEMORYSTATUSEX status;
  status.dwLength = sizeof(status);
  if (GlobalMemoryStatusEx(&status)) {
    total = qint64(status.ullTotalPhys);
    used = qint64(status.ullTotalPhys - status.ullAvailPhys);
  }
  PROCESS_MEMORY_COUNTERS counters;
  if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
    process = qint64(counters.WorkingSetSize);
#endif
  if (process == m_process && used == m_used && total == m_total)
    return;
  m_process = process;
  m_used = used;
  m_total = total;
  emit changed();
}
