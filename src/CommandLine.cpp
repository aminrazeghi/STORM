#include "CommandLine.h"

#include <QDir>
#include <QFileInfo>

#include "ProjectManager.h"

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
      "Usage: RYUJIN_CLI=1 ryujin [options]\n"
      "       ryujin [--new <folder>] [file]\n"
      "\n"
      "Ryujin sets up, runs and shows OpenFOAM simulations. With RYUJIN_CLI set to 1 or\n"
      "true it reads the options below; without it, it opens its window, taking --new\n"
      "and a file the same way.\n"
      "\n"
      "Options:\n"
      "  -h, --help            Show this help and exit\n"
      "  -v, --version         Show Ryujin's version and exit\n"
      "  -n, --new <folder>    Open the window and create a project in this folder, which\n"
      "                        must not exist yet; its parent must. The folder's name is\n"
      "                        the project's: letters, digits, '_', '-' and '.'\n"
      "  -o, --open <file>     Open the window and import %1 file into the\n"
      "                        new project, or the project created or opened next\n"
      "  <file>                The same as --open <file>\n"
      "\n"
      "For --new only, as a project's process counts are set when it is created\n"
      "(1, the default, runs serially; more runs with MPI):\n"
      "  -p, --processors <n>          For meshing and the solver\n"
      "      --mesh-processors <n>     For snappyHexMesh (cfMesh runs serially)\n"
      "      --solver-processors <n>   For the solver\n"
      "\n"
      "Example: ryujin --new ~/Ryujin-Projects/wing -p 8 wing.stl\n")
      .arg(GeometryConverter::stepSupported() ? QStringLiteral("an STL, OBJ or STEP") : QStringLiteral("an STL or OBJ"));
}

static CommandLine::Command error(const QString &message) {
  Command command;
  command.kind = Command::Error;
  command.error = message;
  return command;
}

static CommandLine::Command only(Command::Kind kind) {
  Command command;
  command.kind = kind;
  return command;
}

Command parse(const QStringList &arguments) {
  if (arguments.isEmpty())
    return {};
  const QString &first = arguments.first();
  if (first == "--help" || first == "-h" || first == "--version" || first == "-v") {
    if (arguments.size() > 1)
      return error(QStringLiteral("%1 goes alone, not with: ").arg(first) + arguments.mid(1).join(' '));
    return only(first.contains('h') ? Command::Help : Command::Version);
  }

  Command command;
  command.kind = Command::Window;
  // The options that take a value: their long and short names, and what the value is
  struct Option {
    QString name;
    QString shortName;
    QString what;
  };
  static const QList<Option> options = {
      {"--new", "-n", "folder"},
      {"--open", "-o", "file"},
      {"--processors", "-p", "count"},
      {"--mesh-processors", "", "count"},
      {"--solver-processors", "", "count"},
  };
  QStringList seen;
  int both = 0;
  for (int i = 0; i < arguments.size(); ++i) {
    const QString &argument = arguments.at(i);
    if (argument == "--help" || argument == "-h" || argument == "--version" || argument == "-v")
      return error(QStringLiteral("%1 goes alone").arg(argument));

    // The option, and its value from "--name=value" or the next argument
    const Option *option = nullptr;
    QString value;
    for (const Option &candidate : options) {
      if (argument == candidate.name || (!candidate.shortName.isEmpty() && argument == candidate.shortName)) {
        if (i + 1 >= arguments.size())
          return error(QStringLiteral("%1 needs a %2").arg(argument, candidate.what));
        option = &candidate;
        value = arguments.at(++i);
      } else if (argument.startsWith(candidate.name + '=')) {
        option = &candidate;
        value = argument.mid(candidate.name.size() + 1);
      }
      if (option)
        break;
    }
    if (!option) {
      if (argument.startsWith('-'))
        return error(QStringLiteral("unknown option: ") + argument);
      option = &options.at(1); // a file alone
      value = argument;
    }
    if (value.isEmpty())
      return error(QStringLiteral("%1 needs a %2").arg(option->name, option->what));
    if (seen.contains(option->name))
      return error(option->name == "--open" ? QStringLiteral("one file at a time")
                                            : QStringLiteral("%1 is given twice").arg(option->name));
    seen << option->name;

    if (option->what == "count") {
      bool ok = false;
      const int count = value.toInt(&ok);
      if (!ok || count < 1)
        return error(QStringLiteral("%1 needs a whole number from 1, not %2").arg(option->name, value));
      if (option->name == "--processors")
        both = count;
      else if (option->name == "--mesh-processors")
        command.meshProcessors = count;
      else
        command.solverProcessors = count;
    } else if (option->name == "--new") {
      command.project = value;
    } else {
      command.file = value;
    }
  }
  // The one for both, unless the other says otherwise
  if (both > 0) {
    if (command.meshProcessors == 0)
      command.meshProcessors = both;
    if (command.solverProcessors == 0)
      command.solverProcessors = both;
  }
  if ((command.meshProcessors > 0 || command.solverProcessors > 0) && command.project.isEmpty())
    return error(QStringLiteral("the processor counts are a new project's, so they need --new"));
  return command;
}

ProjectPath projectPath(const QString &folder) {
  // A trailing slash would leave no name
  const QFileInfo info(QDir::cleanPath(QDir(folder).absolutePath()));
  return {info.absolutePath(), info.fileName()};
}

QString windowProblem(const Command &command) {
  QStringList problems;
  if (!command.file.isEmpty())
    problems << geometryFileProblem(command.file);
  if (!command.project.isEmpty()) {
    const ProjectPath path = projectPath(command.project);
    problems << ProjectManager::newProjectProblem(path.parent, path.name);
  }
  problems.removeAll(QString());
  return problems.join('\n');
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
  case Command::Window:
    err << "ryujin: a project or a file needs the window\n";
    code = 2;
    break;
  }
  out.flush();
  err.flush();
  return code;
}

} // namespace CommandLine
