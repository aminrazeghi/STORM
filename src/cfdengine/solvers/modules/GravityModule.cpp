#include "GravityModule.h"

#include "../DictTemplate.h"
#include "../ICaseLayout.h"
#include "../scope/ScopePath.h"

#include <QJsonArray>

QList<Issue> GravityModule::validate(const EffectiveRegion &region) const {
  const QJsonArray g = region.option(id(), QStringLiteral("g")).toArray();
  double square = 0;
  for (const QJsonValue &component : g)
    square += component.toDouble() * component.toDouble();
  if (g.size() == 3 && square == 0)
    return {Issue::warning(QStringLiteral("Gravity is zero, so nothing drives buoyancy in %1.").arg(region.name),
                           ScopePath::moduleOption(region.name, id(), QStringLiteral("g")))};
  return {};
}

QList<Issue> GravityModule::contribute(const ModuleContext &context) const {
  // As damBreak has it in both forks
  // TODO(verify): ESI's multi-region tutorials keep g in constant/, not in each region
  DictNode &g = context.file(CaseFile::g(), QStringLiteral("uniformDimensionedVectorField")).root;
  g.set(QStringLiteral("dimensions"), QStringLiteral("[0 1 -2 0 0 0 0]"));
  g.set(QStringLiteral("value"), DictTemplate::foamValue(context.region.option(id(), QStringLiteral("g"))));
  return {};
}
