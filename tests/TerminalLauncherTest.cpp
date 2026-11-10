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

#if defined(Q_OS_LINUX)

TEST(TerminalLauncherTest, WithOpenFoamEachTerminalRunsBashWithTheRcFile) {
  QProcessEnvironment environment;
  environment.insert("XDG_CURRENT_DESKTOP", "GNOME");
  const auto commands = TerminalLauncher::candidates("/p", environment, "/cache/rc");
  EXPECT_EQ(commands[0].arguments, (QStringList{"--working-directory=/p", "--", "bash", "--rcfile", "/cache/rc"}));
  for (const auto &command : commands) {
    if (command.program == "xterm" || command.program == "x-terminal-emulator")
      EXPECT_EQ(command.arguments, (QStringList{"-e", "bash", "--rcfile", "/cache/rc"}));
    if (command.program == "konsole")
      EXPECT_EQ(command.arguments, (QStringList{"--workdir", "/p", "-e", "bash", "--rcfile", "/cache/rc"}));
    if (command.program == "kitty")
      EXPECT_EQ(command.arguments, (QStringList{"--directory", "/p", "bash", "--rcfile", "/cache/rc"}));
    if (command.program == "tilix")
      EXPECT_EQ(command.arguments, (QStringList{"--working-directory=/p", "-e", "'bash' '--rcfile' '/cache/rc'"}));
  }
}

TEST(TerminalLauncherTest, TheTerminalsBashHasTheUsersSettingsThenOpenFoam) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  // An OpenFOAM install, by its directory as a shipped one is given
  QDir().mkpath(dir.filePath("OpenFOAM-v1/etc"));
  QFile bashrc(dir.filePath("OpenFOAM-v1/etc/bashrc"));
  ASSERT_TRUE(bashrc.open(QIODevice::WriteOnly));
  bashrc.write("export WM_PROJECT_DIR=/fake/openfoam WM_PROJECT_VERSION=v1\nalias foamRan='echo ran'\n");
  bashrc.close();
  EXPECT_EQ(TerminalLauncher::foamBashrc(dir.filePath("OpenFOAM-v1")), bashrc.fileName());
  EXPECT_EQ(TerminalLauncher::foamBashrc(bashrc.fileName()), bashrc.fileName());
  EXPECT_EQ(TerminalLauncher::foamBashrc(dir.filePath("nothing")), "");
  // The user's own settings, read first
  QDir().mkpath(dir.filePath("home"));
  QFile userRc(dir.filePath("home/.bashrc"));
  ASSERT_TRUE(userRc.open(QIODevice::WriteOnly));
  userRc.write("export USER_SETTING=kept WM_PROJECT_DIR=/users/own\n");
  userRc.close();
  // A terminal that runs its command, as an interactive shell does, and records it
  const QString project = dir.filePath("my 'project'");
  QDir().mkpath(project);
  const QString terminal = dir.filePath("fake-terminal");
  QFile script(terminal);
  ASSERT_TRUE(script.open(QIODevice::WriteOnly));
  script.write(QString("#!/bin/sh\n[ \"$1\" = -e ] && shift\n"
                       "exec \"$@\" -i -c 'echo \"$WM_PROJECT_DIR $USER_SETTING $PWD\"; alias foamRan' > '%1' 2>/dev/null\n")
                   .arg(dir.filePath("started"))
                   .toUtf8());
  script.close();
  script.setPermissions(script.permissions() | QFileDevice::ExeOwner);

  const QByteArray previous[] = {qgetenv("TERMINAL"), qgetenv("HOME"), qgetenv("XDG_CACHE_HOME")};
  qputenv("TERMINAL", terminal.toUtf8());
  qputenv("HOME", dir.filePath("home").toUtf8());
  qputenv("XDG_CACHE_HOME", dir.filePath("cache").toUtf8());
  EXPECT_EQ(TerminalLauncher::open(project, dir.filePath("OpenFOAM-v1")), terminal);
  qputenv("TERMINAL", previous[0]);
  qputenv("HOME", previous[1]);
  qputenv("XDG_CACHE_HOME", previous[2]);

  QDeadlineTimer deadline(5000);
  QStringList lines;
  while (!deadline.hasExpired()) {
    QFile started(dir.filePath("started"));
    if (started.open(QIODevice::ReadOnly))
      lines = QString::fromUtf8(started.readAll()).split('\n', Qt::SkipEmptyParts);
    if (lines.size() >= 3)
      break;
    QThread::msleep(20);
  }
  ASSERT_EQ(lines.size(), 3) << lines.join('\n').toStdString();
  EXPECT_EQ(lines[0], "OpenFOAM v1 is loaded (/fake/openfoam).");
  // OpenFOAM's after the user's own, in the project's folder, with its aliases
  EXPECT_EQ(lines[1], "/fake/openfoam kept " + project);
  EXPECT_EQ(lines[2], "alias foamRan='echo ran'");
}

#endif
