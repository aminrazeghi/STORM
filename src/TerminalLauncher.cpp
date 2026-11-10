#include "TerminalLauncher.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

// For a single-quoted shell word
QString quoted(QString text) { return QLatin1Char('\'') + text.replace(QLatin1String("'"), QLatin1String("'\\''")) + QLatin1Char('\''); }

TerminalLauncher::Command linuxTerminal(const QString &program, const QString &folder, const QStringList &shell) {
  // The option each takes for the folder to start in, and for the command to run
  const auto with = [&](QStringList arguments, const QString &execute) {
    if (!shell.isEmpty()) {
      if (!execute.isEmpty())
        arguments << execute;
      arguments << shell;
    }
    return TerminalLauncher::Command{program, arguments};
  };
  if (program == QLatin1String("gnome-terminal"))
    return with({QStringLiteral("--working-directory=") + folder}, QStringLiteral("--"));
  if (program == QLatin1String("xfce4-terminal") || program == QLatin1String("mate-terminal") || program == QLatin1String("terminator"))
    return with({QStringLiteral("--working-directory=") + folder}, QStringLiteral("-x"));
  if (program == QLatin1String("alacritty"))
    return with({QStringLiteral("--working-directory"), folder}, QStringLiteral("-e"));
  if (program == QLatin1String("konsole"))
    return with({QStringLiteral("--workdir"), folder}, QStringLiteral("-e"));
  if (program == QLatin1String("kitty"))
    return with({QStringLiteral("--directory"), folder}, {});
  if (program == QLatin1String("wezterm"))
    return with({QStringLiteral("start"), QStringLiteral("--cwd"), folder}, QStringLiteral("--"));
  if (program == QLatin1String("tilix")) {
    // Its -e takes the command as one string
    if (shell.isEmpty())
      return {program, {QStringLiteral("--working-directory=") + folder}};
    QStringList words;
    for (const QString &word : shell)
      words << quoted(word);
    return {program, {QStringLiteral("--working-directory=") + folder, QStringLiteral("-e"), words.join(QLatin1Char(' '))}};
  }
  // xterm, x-terminal-emulator, and others start in their working directory and take -e
  return with({}, QStringLiteral("-e"));
}

} // namespace

QString TerminalLauncher::foamBashrc(const QString &openFoamPath) {
  if (openFoamPath.isEmpty())
    return {};
  const QFileInfo info(openFoamPath);
  if (info.isFile())
    return info.absoluteFilePath();
  const QFileInfo inside(QDir(openFoamPath).filePath(QStringLiteral("etc/bashrc")));
  return inside.isFile() ? inside.absoluteFilePath() : QString();
}

QString TerminalLauncher::rcText(const QString &bashrc, const QString &folder) {
  return QStringLiteral("# Written by Ryujin for a terminal in a project: the user's own settings, then OpenFOAM\n"
                        "[ -f \"$HOME/.bashrc\" ] && . \"$HOME/.bashrc\"\n"
                        "if . %1 && [ -n \"$WM_PROJECT_DIR\" ]; then\n"
                        "    echo \"OpenFOAM $WM_PROJECT_VERSION is loaded ($WM_PROJECT_DIR).\"\n"
                        "else\n"
                        "    echo \"Ryujin could not load OpenFOAM from %2.\"\n"
                        "fi\n"
                        "cd %3\n")
      .arg(quoted(bashrc), bashrc, quoted(folder));
}

QVector<TerminalLauncher::Command> TerminalLauncher::candidates(const QString &folder, const QProcessEnvironment &environment,
                                                               const QString &rcFile) {
  const QString native = QDir::toNativeSeparators(folder);
#if defined(Q_OS_WIN)
  Q_UNUSED(environment);
  Q_UNUSED(rcFile);
  return {{QStringLiteral("wt.exe"), {QStringLiteral("-d"), native}},
          {QStringLiteral("cmd.exe"), {QStringLiteral("/c"), QStringLiteral("start"), QStringLiteral("cmd.exe"), QStringLiteral("/K"),
                                       QStringLiteral("cd /d \"%1\"").arg(native)}}};
#elif defined(Q_OS_MACOS)
  Q_UNUSED(environment);
  Q_UNUSED(rcFile);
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
  const QStringList shell = rcFile.isEmpty() ? QStringList() : QStringList{QStringLiteral("bash"), QStringLiteral("--rcfile"), rcFile};
  QVector<Command> commands;
  for (const QString &program : programs)
    commands << linuxTerminal(program, native, shell);
  return commands;
#endif
}

QString TerminalLauncher::open(const QString &folder, const QString &openFoamPath) {
  QString rcFile;
#if !defined(Q_OS_WIN) && !defined(Q_OS_MACOS)
  // One rc file per OpenFOAM and folder, kept in the cache, as the terminal may read it
  // after this returns
  if (const QString bashrc = foamBashrc(openFoamPath); !bashrc.isEmpty() && !QStandardPaths::findExecutable(QStringLiteral("bash")).isEmpty()) {
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const QByteArray key = QCryptographicHash::hash((bashrc + QLatin1Char('\n') + folder).toUtf8(), QCryptographicHash::Sha1).toHex().left(12);
    QSaveFile file(QDir(cache).filePath(QStringLiteral("terminal-%1.bashrc").arg(QString::fromLatin1(key))));
    if (QDir().mkpath(cache) && file.open(QIODevice::WriteOnly)) {
      file.write(rcText(bashrc, folder).toUtf8());
      if (file.commit())
        rcFile = file.fileName();
    }
  }
#else
  Q_UNUSED(openFoamPath);
#endif
  for (const Command &command : candidates(folder, QProcessEnvironment::systemEnvironment(), rcFile)) {
    const QString path = QStandardPaths::findExecutable(command.program);
    if (path.isEmpty())
      continue;
    if (startDetached(path, command.arguments, folder))
      return command.program;
  }
  return {};
}

QProcessEnvironment TerminalLauncher::externalEnvironment() {
  QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
  // Application.cpp sets the Qt Quick style for Ryujin alone
  environment.remove(QStringLiteral("QT_QUICK_CONTROLS_STYLE"));
  // The AppImage's own variables
  for (const char *name : {"APPDIR", "APPIMAGE", "ARGV0", "OWD"})
    environment.remove(QString::fromLatin1(name));
  return environment;
}

bool TerminalLauncher::startDetached(const QString &program, const QStringList &arguments, const QString &workingDirectory) {
  QProcess process;
  process.setProgram(program);
  process.setArguments(arguments);
  process.setWorkingDirectory(workingDirectory);
  process.setProcessEnvironment(externalEnvironment());
  return process.startDetached();
}
