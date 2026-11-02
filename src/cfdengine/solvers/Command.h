#ifndef COMMAND_H
#define COMMAND_H

#include <QString>
#include <QStringList>

/**
 * Command — one run step of a case, shaped for FoamJobRunner::run: OpenFOAM programs
 * go through FoamJobRunner, never ShellRunner.
 */
struct Command {
  QString program;
  QStringList arguments;
  // Relative to the case directory; empty for the case itself
  QString workingDirectory;
  // Whether it runs on every process of a decomposed case, with -parallel
  bool parallelizable = false;

  bool operator==(const Command &other) const {
    return program == other.program && arguments == other.arguments && workingDirectory == other.workingDirectory &&
           parallelizable == other.parallelizable;
  }
};

#endif // !COMMAND_H
