#include <gtest/gtest.h>

#include "ReadCounter.h"

#include <QFile>
#include <QTemporaryFile>

#include <optional>
#include <thread>

TEST(ReadCounterTest, CountsWhatTheThreadReads) {
  QTemporaryFile file;
  ASSERT_TRUE(file.open());
  file.write(QByteArray(3 << 20, 'x'));
  file.close();

  qint64 counted = 0;
  std::thread reader([&] {
    const ReadCounter counter = ReadCounter::forCurrentThread();
    QFile again(file.fileName());
    ASSERT_TRUE(again.open(QIODevice::ReadOnly));
    while (!again.read(65536).isEmpty()) {
    }
    counted = counter.bytesRead();
  });
  reader.join();
#if defined(Q_OS_LINUX) || defined(Q_OS_WIN)
  EXPECT_GE(counted, 3 << 20);
#else
  EXPECT_EQ(counted, -1);
#endif
}

#ifdef Q_OS_LINUX
// Another thread's reads are not this one's, and the count can be read from elsewhere
TEST(ReadCounterTest, OnLinuxEachThreadCountsItsOwn) {
  QTemporaryFile file;
  ASSERT_TRUE(file.open());
  file.write(QByteArray(2 << 20, 'x'));
  file.close();

  std::optional<ReadCounter> idle;
  std::thread waiting([&] { idle = ReadCounter::forCurrentThread(); });
  waiting.join();
  // That thread has ended, so its count is gone
  EXPECT_EQ(idle->bytesRead(), -1);

  const ReadCounter mine = ReadCounter::forCurrentThread();
  std::thread other([&] {
    QFile again(file.fileName());
    ASSERT_TRUE(again.open(QIODevice::ReadOnly));
    again.readAll();
  });
  other.join();
  EXPECT_LT(mine.bytesRead(), 1 << 20);
}
#endif
