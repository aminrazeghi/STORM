#include "TerminalLauncher.h"

#include <QDir>
#include <QProcess>
#include <QStandardPaths>

namespace {

TerminalLauncher::Command linuxTerminal(const QString &program, const QString &folder) {
  // The option each takes for the folder to start in
  if (program == QLatin1String("gnome-terminal") || program == QLatin1String("xfce4-terminal") ||
      program == QLatin1String("mate-terminal") || program == QLatin1String("tilix") ||
      program == QLatin1String("alacritty") || program == QLatin1String("terminator"))
    return {program, {QStringLiteral("--working-directory=") + folder}};
  if (program == QLatin1String("konsole"))
    return {program, {QStringLiteral("--workdir"), folder}};
  if (program == QLatin1String("kitty"))
    return {program, {QStringLiteral("--directory"), folder}};
  if (program == QLatin1String("wezterm"))
    return {program, {QStringLiteral("start"), QStringLiteral("--cwd"), folder}};
  // Others start in their working directory
  return {program, {}};
}

} // namespace

QVector<TerminalLauncher::Command> TerminalLauncher::candidates(const QString &folder,
                                                               const QProcessEnvironment &environment) {
  const QString native = QDir::toNativeSeparators(folder);
#if defined(Q_OS_WIN)
  Q_UNUSED(environment);
  return {{QStringLiteral("wt.exe"), {QStringLiteral("-d"), native}},
          {QStringLiteral("cmd.exe"), {QStringLiteral("/c"), QStringLiteral("start"), QStringLiteral("cmd.exe"), QStringLiteral("/K"),
                                       QStringLiteral("cd /d \"%1\"").arg(native)}}};
#elif defined(Q_OS_MACOS)
  Q_UNUSED(environment);
  return {{QStringLiteral("open"), {QStringLiteral("-a"), QStringLiteral("Terminal"), native}}};
#else
  QStringList programs;
  const QString chosen = environment.value(QStringLiteral("TERMINAL")).trimmed();
  if (!chosen.isEmpty())
    programs << chosen;
  const QString desktop = environment.value(QStringLiteral("XDG_CURRENT_DESKTOP")).toLower();
  if (desktop.contains(QLatin1String("kde")))
    programs << QStringLiteral("konsole");
  else if (desktop.contains(QLatin1String("xfce")))
    programs << QStringLiteral("xfce4-terminal");
  else if (desktop.contains(QLatin1String("mate")))
    programs << QStringLiteral("mate-terminal");
  else if (desktop.contains(QLatin1String("gnome")) || desktop.contains(QLatin1String("unity")) ||
           desktop.contains(QLatin1String("cinnamon")))
    programs << QStringLiteral("gnome-terminal");
  programs << QStringLiteral("x-terminal-emulator") << QStringLiteral("gnome-terminal") << QStringLiteral("konsole")
           << QStringLiteral("xfce4-terminal") << QStringLiteral("mate-terminal") << QStringLiteral("tilix")
           << QStringLiteral("terminator") << QStringLiteral("kitty") << QStringLiteral("alacritty")
           << QStringLiteral("wezterm") << QStringLiteral("xterm");
  programs.removeDuplicates();
  QVector<Command> commands;
  for (const QString &program : programs)
    commands << linuxTerminal(program, native);
  return commands;
#endif
}

QString TerminalLauncher::open(const QString &folder) {
  for (const Command &command : candidates(folder, QProcessEnvironment::systemEnvironment())) {
    const QString path = QStandardPaths::findExecutable(command.program);
    if (path.isEmpty())
      continue;
    if (QProcess::startDetached(path, command.arguments, folder))
      return command.program;
  }
  return {};
}
