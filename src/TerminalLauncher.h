#ifndef TERMINALLAUNCHER_H
#define TERMINALLAUNCHER_H

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>
#include <QVector>

/**
 * TerminalLauncher — opens the system's terminal in a folder, and starts other programs
 * of the user's (ParaView) without what Ryujin set for itself.
 *
 * There is no portable "default terminal", so each platform's usual ones are tried:
 *
 * - Linux: $TERMINAL, then the desktop's own (from XDG_CURRENT_DESKTOP: gnome-terminal,
 *   konsole, xfce4-terminal), then x-terminal-emulator (Debian's chosen default), then
 *   other common ones, xterm last. With an OpenFOAM, the terminal runs bash with an rc
 *   file that reads ~/.bashrc and then OpenFOAM's etc/bashrc, so its commands and
 *   aliases work whatever the user's own shell; OpenFOAM's bashrc is for bash only.
 * - macOS: Terminal.app, through `open -a Terminal <folder>`, without OpenFOAM.
 * - Windows: Windows Terminal (`wt -d <folder>`), then cmd, without OpenFOAM.
 */
namespace TerminalLauncher {

struct Command {
  QString program;
  QStringList arguments;
};

// OpenFOAM's etc/bashrc from an install's directory or the bashrc itself; empty if
// neither is there
QString foamBashrc(const QString &openFoamPath);
// What would be tried for a folder, in order; with rcFile, each runs `bash --rcfile`
QVector<Command> candidates(const QString &folder, const QProcessEnvironment &environment, const QString &rcFile = {});
// The rc file's text: the user's ~/.bashrc, OpenFOAM's bashrc, then the folder
QString rcText(const QString &bashrc, const QString &folder);
// Starts the first that can be started, with OpenFOAM loaded when openFoamPath leads to
// a bashrc; the program that was, or empty
QString open(const QString &folder, const QString &openFoamPath = {});

// The environment for programs of the user's: without what Ryujin sets for itself
QProcessEnvironment externalEnvironment();
bool startDetached(const QString &program, const QStringList &arguments, const QString &workingDirectory);

} // namespace TerminalLauncher

#endif // !TERMINALLAUNCHER_H
