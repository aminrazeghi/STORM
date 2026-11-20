#include "CommandLine.h"

#include <QFileInfo>

#include "cfdengine/GeometryConverter.h"

#ifndef RYUJIN_VERSION
#define RYUJIN_VERSION "unknown"
#endif

namespace CommandLine {

bool requested(const QByteArray &value) {
  const QByteArray v = value.trimmed().toLower();
  return v == "1" || v == "true";
}

QString version() { return QStringLiteral(RYUJIN_VERSION); }

QString helpText() {
  return QStringLiteral(
      "Usage: RYUJIN_CLI=1 ryujin [option]\n"
      "       ryujin [file]\n"
      "\n"
      "Ryujin sets up, runs and shows OpenFOAM simulations. With RYUJIN_CLI set to 1 or\n"
      "true it reads the options below; without it, it opens its window, with the file\n"
      "if one is given.\n"
      "\n"
      "Options:\n"
      "  -h, --help           Show this help and exit\n"
      "  -v, --version        Show Ryujin's version and exit\n"
      "  -o, --open <file>    Open the window and import %1 file into\n"
      "                       the project created or opened next\n"
      "  <file>               The same as --open <file>\n")
      .arg(GeometryConverter::stepSupported() ? QStringLiteral("an STL, OBJ or STEP") : QStringLiteral("an STL or OBJ"));
}

static CommandLine::Command error(const QString &message) {
  Command command;
  command.kind = Command::Error;
  command.error = message;
  return command;
}

static CommandLine::Command open(const QString &file) {
  Command command;
  command.kind = Command::Open;
  command.file = file;
  return command;
}

Command parse(const QStringList &arguments) {
  if (arguments.isEmpty())
    return {};
  const QString &first = arguments.first();
  if (first == "--open" || first == "-o") {
    if (arguments.size() < 2)
      return error(QStringLiteral("%1 needs a file").arg(first));
    if (arguments.size() > 2)
      return error(QStringLiteral("one file at a time, not: ") + arguments.mid(1).join(' '));
    return open(arguments.at(1));
  }
  if (arguments.size() > 1)
    return error(QStringLiteral("one option at a time, not: ") + arguments.join(' '));
  if (first.startsWith("--open=")) {
    const QString file = first.mid(7);
    return file.isEmpty() ? error(QStringLiteral("--open needs a file")) : open(file);
  }
  if (first == "--help" || first == "-h") {
    Command command;
    command.kind = Command::Help;
    return command;
  }
  if (first == "--version" || first == "-v") {
    Command command;
    command.kind = Command::Version;
    return command;
  }
  if (first.startsWith('-'))
    return error(QStringLiteral("unknown option: ") + first);
  return open(first);
}

QString geometryFileProblem(const QString &path) {
  const QFileInfo info(path);
  if (!info.exists())
    return QStringLiteral("%1 does not exist").arg(path);
  if (!info.isFile() || !info.isReadable())
    return QStringLiteral("%1 is not a readable file").arg(path);
  const QString suffix = info.suffix().toLower();
  if (suffix == "stl" || suffix == "obj")
    return {};
  if (GeometryConverter::isStep(path))
    return GeometryConverter::stepSupported()
               ? QString()
               : QStringLiteral("%1 is a STEP file, which this build of Ryujin cannot read").arg(path);
  return QStringLiteral("%1 is not an STL, OBJ, or STEP file").arg(path);
}

int run(const Command &command, QTextStream &out, QTextStream &err) {
  int code = 0;
  switch (command.kind) {
  case Command::None:
    err << helpText();
    code = 2;
    break;
  case Command::Help:
    out << helpText();
    break;
  case Command::Version:
    out << "Ryujin " << version() << "\n";
    break;
  case Command::Error:
    err << "ryujin: " << command.error << "\nTry --help.\n";
    code = 2;
    break;
  case Command::Open:
    err << "ryujin: opening a file needs the window\n";
    code = 2;
    break;
  }
  out.flush();
  err.flush();
  return code;
}

} // namespace CommandLine
