#ifndef TERMINALLAUNCHER_H
#define TERMINALLAUNCHER_H

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>
#include <QVector>

/**
 * TerminalLauncher — opens the system's terminal in a folder. There is no portable
 * "default terminal", so each platform's usual ones are tried in order:
 *
 * - Linux: $TERMINAL, then the desktop's own (from XDG_CURRENT_DESKTOP: gnome-terminal,
 *   konsole, xfce4-terminal), then x-terminal-emulator (Debian's chosen default), then
 *   other common ones, xterm last.
 * - macOS: Terminal.app, through `open -a Terminal <folder>`.
 * - Windows: Windows Terminal (`wt -d <folder>`), then cmd.
 *
 * Each is started detached, in the folder, with the folder also passed by the
 * terminal's own option where it has one (gnome-terminal's server ignores the working
 * directory of the process that asked).
 */
namespace TerminalLauncher {

struct Command {
  QString program;
  QStringList arguments;
};

// What would be tried for a folder, in order
QVector<Command> candidates(const QString &folder, const QProcessEnvironment &environment);
// Starts the first that can be started; the program that was, or empty
QString open(const QString &folder);

} // namespace TerminalLauncher

#endif // !TERMINALLAUNCHER_H
