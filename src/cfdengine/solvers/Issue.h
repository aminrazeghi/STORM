#ifndef ISSUE_H
#define ISSUE_H

#include <QList>
#include <QString>

/**
 * Issue — one finding of validation or generation. An error stops a case from being
 * written; a warning and information do not. Passing validation says nothing about
 * convergence or physical correctness.
 */
struct Issue {
  enum class Severity { Info, Warning, Error };

  Severity severity = Severity::Error;
  QString message;
  // What it is about, if anything: a field ("U"), a patch ("patch:inlet"), or a path
  // in the registry ("solvers[3].modules")
  QString target;

  static Issue error(const QString &message, const QString &target = {}) { return {Severity::Error, message, target}; }
  static Issue warning(const QString &message, const QString &target = {}) { return {Severity::Warning, message, target}; }
  static Issue info(const QString &message, const QString &target = {}) { return {Severity::Info, message, target}; }
  // For a part of a family or module that cannot generate its files yet
  static Issue notImplemented(const QString &what) { return error(QStringLiteral("not implemented yet: %1").arg(what)); }
};

inline bool hasErrors(const QList<Issue> &issues) {
  for (const Issue &issue : issues) {
    if (issue.severity == Issue::Severity::Error)
      return true;
  }
  return false;
}

#endif // !ISSUE_H
