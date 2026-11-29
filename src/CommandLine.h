#ifndef COMMANDLINE_H
#define COMMANDLINE_H

#include <QByteArray>
#include <QStringList>
#include <QTextStream>

// STORM's arguments. With STORM_CLI=1 or true, main reads them before any GUI object exists:
// --help and --version print and exit, and a new project or a geometry file starts the window
// with them. Without it, the window takes those the same way and leaves anything else alone.
namespace CommandLine {

struct Command {
  enum Kind { None, Help, Version, Window, Error };
  Kind kind = None;
  QString file;    // Window: a geometry file to import, as given, or empty
  QString project; // Window: a new project's folder, as given, or empty
  QString open;    // Window: a project file (.storm, or an older .foam) to open, as given, or empty
  // Window: the new project's process counts, 0 where not given (1, serial)
  int meshProcessors = 0;
  int solverProcessors = 0;
  QString error;   // Error: what is wrong with the arguments
};

// Whether this value of STORM_CLI asks for the command line: 1 or true, in any case
bool requested(const QByteArray &value);

// The arguments after the program's name: --help (-h) or --version (-v) alone, or any of
// --new <folder> (-n), --open <file> (-o, or the file alone: a .storm (or older .foam) file is a project to
// open, alone, any other a geometry file to import), and, with --new, --processors
// <n> (-p; both counts), --mesh-processors <n>, and --solver-processors <n>, each once and
// in any order; --name=value works for each long name
Command parse(const QStringList &arguments);

// A new project's folder as newProject takes it: the absolute parent and the name
struct ProjectPath {
  QString parent;
  QString name;
};
ProjectPath projectPath(const QString &folder);

// Why the window cannot import this file, or an empty string: it must exist, and be an STL,
// an OBJ, or, where this build reads it, a STEP file
QString geometryFileProblem(const QString &path);

// Why the window cannot open this project file, or an empty string: it must exist and hold
// a STORM project (a JSON object; the case's empty case.foam marker is not one)
QString projectFileProblem(const QString &path);

// Why the window cannot do what a Window command asks, or an empty string: the file's
// problem, and whether newProject would refuse the folder
QString windowProblem(const Command &command);

// Runs a command that needs no window, and returns the exit code: 0 for --help and
// --version, 2 for no or wrong arguments. Window is for the window, so it is not run here.
int run(const Command &command, QTextStream &out, QTextStream &err);

QString helpText();
QString version();

} // namespace CommandLine

#endif // COMMANDLINE_H
