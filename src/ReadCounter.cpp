#include "ReadCounter.h"

#include <QFile>
#include <QRegularExpression>

#if defined(Q_OS_LINUX)
#include <sys/syscall.h>
#include <unistd.h>
#elif defined(Q_OS_WIN)
#include <windows.h>
#endif

ReadCounter ReadCounter::forCurrentThread() {
  ReadCounter counter;
#if defined(Q_OS_LINUX)
  counter.m_thread = static_cast<qint64>(syscall(SYS_gettid));
#endif
  counter.m_start = readNow(counter.m_thread);
  return counter;
}

qint64 ReadCounter::bytesRead() const {
  if (m_start < 0)
    return -1;
  const qint64 now = readNow(m_thread);
  return now < 0 ? -1 : qMax<qint64>(0, now - m_start);
}

qint64 ReadCounter::readNow(qint64 thread) {
#if defined(Q_OS_LINUX)
  // rchar counts what read() returned, cached or not, which is what a parser goes through
  QFile io(QStringLiteral("/proc/self/task/%1/io").arg(thread));
  if (!io.open(QIODevice::ReadOnly))
    return -1;
  static const QRegularExpression rchar(QStringLiteral("^rchar:\\s*(\\d+)"), QRegularExpression::MultilineOption);
  const QRegularExpressionMatch match = rchar.match(QString::fromLatin1(io.readAll()));
  return match.hasMatch() ? match.captured(1).toLongLong() : -1;
#elif defined(Q_OS_WIN)
  Q_UNUSED(thread)
  IO_COUNTERS counters;
  if (!GetProcessIoCounters(GetCurrentProcess(), &counters))
    return -1;
  return static_cast<qint64>(counters.ReadTransferCount);
#else
  Q_UNUSED(thread)
  return -1;
#endif
}
