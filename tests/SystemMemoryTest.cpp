#include <gtest/gtest.h>

#include "SystemMemory.h"

TEST(SystemMemoryTest, UsedIsTotalLessAvailable) {
  const QString meminfo = QStringLiteral("MemTotal:       16000000 kB\n"
                                         "MemFree:         1000000 kB\n"
                                         "MemAvailable:    4000000 kB\n"
                                         "Buffers:          200000 kB\n");
  const auto [total, used] = SystemMemory::parseMemInfo(meminfo);
  EXPECT_EQ(total, 16000000LL * 1024);
  EXPECT_EQ(used, 12000000LL * 1024);
}

TEST(SystemMemoryTest, AnOldKernelWithoutMemAvailableCountsFreeBuffersAndCache) {
  const QString meminfo = QStringLiteral("MemTotal: 1000 kB\nMemFree: 100 kB\nBuffers: 50 kB\nCached: 250 kB\n");
  const auto [total, used] = SystemMemory::parseMemInfo(meminfo);
  EXPECT_EQ(total, 1000 * 1024);
  EXPECT_EQ(used, 600 * 1024);
}

TEST(SystemMemoryTest, NothingReadableIsNothingKnown) {
  EXPECT_EQ(SystemMemory::parseMemInfo(QString()), std::make_pair(qint64(0), qint64(0)));
  EXPECT_EQ(SystemMemory::parseResident(QStringLiteral("Name: x\n")), 0);
}

TEST(SystemMemoryTest, ResidentIsVmRss) {
  EXPECT_EQ(SystemMemory::parseResident(QStringLiteral("VmPeak: 900 kB\nVmRSS:\t  512 kB\nVmData: 3 kB\n")), 512 * 1024);
}

#ifdef Q_OS_LINUX
TEST(SystemMemoryTest, ThisMachineReportsItsMemory) {
  const SystemMemory memory(0);
  EXPECT_GT(memory.totalBytes(), 0);
  EXPECT_GT(memory.usedBytes(), 0);
  EXPECT_LE(memory.usedBytes(), memory.totalBytes());
  EXPECT_GT(memory.processBytes(), 0);
}
#endif
