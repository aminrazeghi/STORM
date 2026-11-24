#ifndef COMMAND_H
#define COMMAND_H

#include <QString>
#include <QStringList>

/**
 * Command — one run step of a case, shaped for FoamJobRunner::run: OpenFOAM programs
 * go through FoamJobRunner, never ShellRunner.
 */
struct Command {
  // Not an OpenFOAM program: the run copies 0.orig to 0 itself, replacing 0, before the
  // steps that rewrite the starting fields, as OpenFOAM's restore0Dir does; an exported
  // Allrun does it with rm and cp
  static QString restoreInitialFields() { return QStringLiteral("restore0Dir"); }
  bool restoresInitialFields() const { return program == restoreInitialFields(); }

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
