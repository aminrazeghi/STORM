#include "Application.h"
#include "CommandLine.h"

#include <QCoreApplication>
#include <QTextStream>

#include <cstdio>

#ifdef _WIN32
#include <windows.h>
#endif

int main(int argc, char *argv[]) {
  if (CommandLine::requested(qgetenv("RYUJIN_CLI"))) {
#ifdef _WIN32
    // A GUI program has no console: print into the one it was started from, if any
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
      freopen("CONOUT$", "w", stdout);
      freopen("CONOUT$", "w", stderr);
    }
#endif
    // No window yet, so no display is needed for --help, --version, or a mistake. Gone before the
    // window's application is made, as there is one at a time.
    {
      QCoreApplication app(argc, argv);
      QTextStream out(stdout);
      QTextStream err(stderr);
      const CommandLine::Command command = CommandLine::parse(app.arguments().mid(1));
      if (command.kind != CommandLine::Command::Window)
        return CommandLine::run(command, out, err);
      // A file the window could not import, or a project it could not create, is said
      // here, where it was asked for
      const QString problem = CommandLine::windowProblem(command);
      if (!problem.isEmpty()) {
        err << "ryujin: " << QString(problem).replace('\n', "\nryujin: ") << "\n";
        return 2;
      }
    }
  }

  Application app(argc, argv);
  return app.run();
}
