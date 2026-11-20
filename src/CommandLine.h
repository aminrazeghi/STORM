#ifndef COMMANDLINE_H
#define COMMANDLINE_H

#include <QByteArray>
#include <QStringList>
#include <QTextStream>

// Ryujin's arguments. With RYUJIN_CLI=1 or true, main reads them before any GUI object exists:
// --help and --version print and exit, and a geometry file starts the window with it. Without
// it, the window takes a geometry file the same way and leaves anything else alone.
namespace CommandLine {

struct Command {
  enum Kind { None, Help, Version, Open, Error };
  Kind kind = None;
  QString file;  // Open: the file as given
  QString error; // Error: what is wrong with the arguments
};

// Whether this value of RYUJIN_CLI asks for the command line: 1 or true, in any case
bool requested(const QByteArray &value);

// The arguments after the program's name: one of --help (-h), --version (-v),
// --open <file> (-o <file>, --open=<file>), or a file alone
Command parse(const QStringList &arguments);

// Why the window cannot import this file, or an empty string: it must exist, and be an STL,
// an OBJ, or, where this build reads it, a STEP file
QString geometryFileProblem(const QString &path);

// Runs a command that needs no window, and returns the exit code: 0 for --help and
// --version, 2 for no or wrong arguments. Open is for the window, so it is not run here.
int run(const Command &command, QTextStream &out, QTextStream &err);

QString helpText();
QString version();

} // namespace CommandLine

#endif // COMMANDLINE_H
