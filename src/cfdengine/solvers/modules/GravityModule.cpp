#include "GravityModule.h"

#include "../DictTemplate.h"
#include "../ICaseLayout.h"

QList<Issue> GravityModule::contribute(const ModuleContext &context) const {
  // As damBreak has it in both forks
  // TODO(verify): ESI's multi-region tutorials keep g in constant/, not in each region
  DictNode &g = context.file(CaseFile::g(), QStringLiteral("uniformDimensionedVectorField")).root;
  g.set(QStringLiteral("dimensions"), QStringLiteral("[0 1 -2 0 0 0 0]"));
  g.set(QStringLiteral("value"), DictTemplate::foamValue(context.region.option(id(), QStringLiteral("g"))));
  return {};
}
