#ifndef READCOUNTER_H
#define READCOUNTER_H

#include <QtGlobal>

// How many bytes a thread has read since the counter was made, for showing how far a
// reader is through its files. Made on that thread and read from any. On Linux it is
// the thread's own count (/proc/self/task/<id>/io); on Windows the whole process's,
// which counts other threads' reads too; elsewhere it is not known.
class ReadCounter {
public:
  // Starts counting the calling thread's reads
  static ReadCounter forCurrentThread();
  // Bytes read since then, or -1 where this system does not say
  qint64 bytesRead() const;

private:
  static qint64 readNow(qint64 thread);
  qint64 m_thread = 0;
  qint64 m_start = -1;
};

#endif // READCOUNTER_H
