#include "TerminalLauncher.h"

#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QThread>

#include <gtest/gtest.h>

#if defined(Q_OS_LINUX)

TEST(TerminalLauncherTest, TheUsersChoiceComesFirstThenTheDesktopsOwnWithTheFolder) {
  QProcessEnvironment environment;
  environment.insert("TERMINAL", "foot");
  environment.insert("XDG_CURRENT_DESKTOP", "KDE");
  const auto commands = TerminalLauncher::candidates("/data/my project", environment);
  ASSERT_GE(commands.size(), 3);
  EXPECT_EQ(commands[0].program, "foot");
  EXPECT_EQ(commands[1].program, "konsole");
  EXPECT_EQ(commands[1].arguments, (QStringList{"--workdir", "/data/my project"}));
  EXPECT_EQ(commands[2].program, "x-terminal-emulator");
  EXPECT_EQ(commands.back().program, "xterm");
  // Each once
  QStringList programs;
  for (const auto &command : commands)
    programs << command.program;
  EXPECT_EQ(programs.removeDuplicates(), 0);

  environment.clear();
  environment.insert("XDG_CURRENT_DESKTOP", "ubuntu:GNOME");
  const auto gnome = TerminalLauncher::candidates("/p", environment);
  EXPECT_EQ(gnome[0].program, "gnome-terminal");
  EXPECT_EQ(gnome[0].arguments, (QStringList{"--working-directory=/p"}));
}

TEST(TerminalLauncherTest, OpensTheTerminalInTheFolder) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString project = dir.filePath("my project");
  QDir().mkpath(project);
  // A terminal that records where it started
  const QString terminal = dir.filePath("fake-terminal");
  QFile script(terminal);
  ASSERT_TRUE(script.open(QIODevice::WriteOnly));
  script.write(QString("#!/bin/sh\npwd > '%1'\n").arg(dir.filePath("started")).toUtf8());
  script.close();
  script.setPermissions(script.permissions() | QFileDevice::ExeOwner);

  const QByteArray previous = qgetenv("TERMINAL");
  qputenv("TERMINAL", terminal.toUtf8());
  EXPECT_EQ(TerminalLauncher::open(project), terminal);
  qputenv("TERMINAL", previous);

  QDeadlineTimer deadline(5000);
  while (!QFile::exists(dir.filePath("started")) && !deadline.hasExpired())
    QThread::msleep(20);
  QThread::msleep(50);
  QFile started(dir.filePath("started"));
  ASSERT_TRUE(started.open(QIODevice::ReadOnly));
  EXPECT_EQ(QString::fromUtf8(started.readAll()).trimmed(), project);
}

#endif
