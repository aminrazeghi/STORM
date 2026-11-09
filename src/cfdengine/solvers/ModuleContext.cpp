#include "ModuleContext.h"

#include "ICaseLayout.h"

DictFile &ModuleContext::file(const QString &logical, const QString &foamClass) const {
  const QString path = layout.pathFor(logical, region.name);
  return builder.file(path, foamClass, CaseFile::location(logical));
}

DictFile &ModuleContext::caseFile(const QString &logical) const {
  return builder.file(layout.pathFor(logical), QStringLiteral("dictionary"), CaseFile::location(logical));
}

DictNode &ModuleContext::schemes() const { return file(CaseFile::fvSchemes()).root; }

DictNode &ModuleContext::solution() const { return file(CaseFile::fvSolution()).root; }

DictNode &ModuleContext::linearSolver(const QString &key) const { return solution().sub(QStringLiteral("solvers")).sub(key); }

QString ModuleContext::convectionScheme(const QString &scheme) const {
  return steady ? QStringLiteral("bounded ") + scheme : scheme;
}
