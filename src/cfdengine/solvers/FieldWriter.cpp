#include "FieldWriter.h"

#include "DictTemplate.h"
#include "ForkAdapter.h"
#include "ICaseLayout.h"
#include "catalog/Catalog.h"

namespace FieldWriter {

QList<Issue> write(const EffectiveRegion &region, const Catalog &catalog, const ICaseLayout &layout,
                   const IForkAdapter &adapter, DictBuilder &builder) {
  QList<Issue> issues;
  for (const EffectiveField &field : region.fields) {
    const QString logical = CaseFile::field(field.name);
    DictFile &file = builder.file(layout.pathFor(logical, region.name), field.foamClass(), CaseFile::location(logical));
    file.root.set(QStringLiteral("dimensions"), field.dimensions());
    file.root.set(QStringLiteral("internalField"), DictTemplate::fieldValueText(field.internal));
    DictNode &boundary = file.root.sub(QStringLiteral("boundaryField"));
    for (const EffectivePatch &patch : region.patches) {
      const EffectiveBc bc = patch.bcs.value(field.name);
      if (bc.type.isEmpty()) {
        issues << Issue::error(QStringLiteral("%1 has no condition on %2.").arg(field.name, patch.name), field.name);
        continue;
      }
      const QJsonObject type = catalog.bcType(bc.type);
      if (type.isEmpty()) {
        issues << Issue::error(QStringLiteral("Unknown condition %1 on %2.").arg(bc.type, patch.name), field.name);
        continue;
      }
      DictNode &condition = boundary.sub(patch.name);
      for (Issue issue : DictTemplate::renderBoundaryCondition(bc, type, adapter, condition)) {
        issue.target = field.name;
        issues << issue;
      }
      // multiphaseInterFoam's contact angle names every phase, which only the region knows
      if (bc.type == QLatin1String("multiphaseContactAngle")) {
        const EffectiveCollection *phases = region.collection(QStringLiteral("phases"));
        if (phases)
          adapter.writeContactAngles(condition, field.item, phases->itemNames(), bc.params.value(QStringLiteral("theta0")).toDouble(90));
      }
    }
  }
  return issues;
}

} // namespace FieldWriter
