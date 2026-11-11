#pragma once

#include <QObject>
#include <QTimer>

// The memory Ryujin uses and the system's, read every few seconds, for the status line.
// Linux reads /proc; Windows asks the system; elsewhere nothing is known (total 0).
class SystemMemory : public QObject {
  Q_OBJECT
  Q_PROPERTY(qint64 processBytes READ processBytes NOTIFY changed)
  Q_PROPERTY(qint64 usedBytes READ usedBytes NOTIFY changed)
  Q_PROPERTY(qint64 totalBytes READ totalBytes NOTIFY changed)
  Q_PROPERTY(double usedFraction READ usedFraction NOTIFY changed)

public:
  // Reads now, then every intervalMs; 0 reads only when refresh() is called
  explicit SystemMemory(int intervalMs = 3000, QObject *parent = nullptr);

  qint64 processBytes() const { return m_process; }
  qint64 usedBytes() const { return m_used; }
  qint64 totalBytes() const { return m_total; }
  double usedFraction() const { return m_total > 0 ? double(m_used) / double(m_total) : 0; }

  Q_INVOKABLE void refresh();

  // /proc/meminfo: total and used (total less MemAvailable) in bytes; {0, 0} if unreadable
  static std::pair<qint64, qint64> parseMemInfo(const QString &text);
  // /proc/self/status: VmRSS in bytes, 0 if absent
  static qint64 parseResident(const QString &text);

signals:
  void changed();

private:
  QTimer m_timer;
  qint64 m_process = 0;
  qint64 m_used = 0;
  qint64 m_total = 0;
};
