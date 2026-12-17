#include "ParameterFile.h"

#include "../Logger.h"
#include "../ProjectManager.h"
#include "CaseWriter.h"
#include "solvers/ParameterReferences.h"

#include <QDir>
#include <QFile>
#include <QObject>

namespace ParameterFile {

bool adoptEdits(ProjectManager &project, QStringList *changes) {
  const QString recorded = project.caseModel().generatedFiles.value(ParameterReferences::kFile);
  QFile file(QDir(project.caseDirectory()).filePath(ParameterReferences::kFile));
  if (recorded.isEmpty() || !file.open(QIODevice::ReadOnly))
    return true;
  const QByteArray text = file.readAll();
  if (contentHash(text) == recorded)
    return true;
  QStringList problems;
  CaseSetup setup = project.caseModel().setup;
  const QStringList found = ParameterReferences::adopt(setup, ParameterReferences::read(text, &problems));
  if (!problems.isEmpty())
    Logger::warning(QObject::tr("%1 has lines STORM cannot read, which stay until it is written again: %2")
                        .arg(ParameterReferences::kFile, problems.join(QStringLiteral(" | "))));
  if (!found.isEmpty()) {
    project.setSetup(setup);
    project.saveProject();
    Logger::info(QObject::tr("Took the parameters edited in %1: %2").arg(ParameterReferences::kFile, found.join(QStringLiteral(", "))));
    emit project.expressionsChanged();
  }
  if (changes)
    *changes = found;
  return problems.isEmpty();
}

} // namespace ParameterFile
