#include "InitializationWriter.h"

#include "DictTemplate.h"
#include "ICaseLayout.h"
#include "Selector.h"

#include <algorithm>

namespace {

QString valueLine(const EffectiveField &field, const QJsonValue &value) {
  const QString kind = field.kind() == QLatin1String("vector") ? QStringLiteral("volVectorFieldValue")
                                                               : QStringLiteral("volScalarFieldValue");
  return QStringLiteral("%1 %2 %3").arg(kind, field.name, DictTemplate::foamValue(DictTemplate::uniformValue(value)));
}

} // namespace

namespace InitializationWriter {

QList<Issue> writeSetFields(const EffectiveRegion &region, const ICaseLayout &layout, const IForkAdapter &adapter,
                            DictBuilder &builder) {
  if (region.initialization.isEmpty())
    return {};
  QList<Issue> issues;
  // Each field an item sets, at its internal value unless an item takes everything
  QStringList fields;
  QMap<QString, QJsonValue> defaults;
  for (const InitializationItem &item : region.initialization) {
    for (auto it = item.values.cbegin(); it != item.values.cend(); ++it) {
      if (!fields.contains(it.key())) {
        fields << it.key();
        defaults.insert(it.key(), region.field(it.key())->internal);
      }
      if (Selector::selectsEverything(item.selector))
        defaults.insert(it.key(), it.value());
    }
  }
  const QString path = layout.pathFor(CaseFile::setFieldsDict(), region.name);
  DictNode &root = builder.file(path, QStringLiteral("dictionary"), CaseFile::location(path)).root;
  QStringList defaultLines;
  for (const QString &field : fields)
    defaultLines << valueLine(*region.field(field), defaults.value(field));
  root.setList(QStringLiteral("defaultFieldValues"), defaultLines);
  root.setList(QStringLiteral("regions"), {});
  for (const InitializationItem &item : region.initialization) {
    if (Selector::selectsEverything(item.selector) || item.values.isEmpty())
      continue;
    DictNode coeffs;
    QString error;
    const QString source = Selector::writeCellSource(item.selector, adapter, coeffs, &error);
    if (source.isEmpty()) {
      issues << Issue::error(QStringLiteral("Initialization %1: %2").arg(item.name, error));
      continue;
    }
    DictNode &entry = root.listItem(QStringLiteral("regions"), source);
    for (const DictNode::Entry &coeff : coeffs.entries())
      entry.set(coeff.key, coeff.value);
    QStringList lines;
    for (auto it = item.values.cbegin(); it != item.values.cend(); ++it)
      lines << valueLine(*region.field(it.key()), it.value());
    entry.setList(QStringLiteral("fieldValues"), lines);
  }
  return issues;
}

bool needsTopoSet(const EffectiveRegion &region) {
  return std::any_of(region.addons.cbegin(), region.addons.cend(), [](const EffectiveAddon &addon) { return addon.zoneFromSelector; });
}

QList<Issue> writeTopoSet(const EffectiveCase &effective, const ICaseLayout &layout, const IForkAdapter &adapter,
                          DictBuilder &builder) {
  QList<Issue> issues;
  for (const EffectiveRegion &region : effective.regions) {
    if (!needsTopoSet(region))
      continue;
    // A multi-region case's are made in the region's own mesh
    const QString path = layout.pathFor(CaseFile::topoSetDict(), layout.multiRegion() ? region.name : QString());
    DictNode &root = builder.file(path, QStringLiteral("dictionary"), CaseFile::location(path)).root;
    for (const EffectiveAddon &addon : region.addons) {
      if (!addon.zoneFromSelector)
        continue;
      DictNode coeffs;
      QString error;
      const QString source = Selector::writeCellSource(addon.params.value(QStringLiteral("selector")).toObject(), adapter, coeffs, &error);
      if (source.isEmpty()) {
        issues << Issue::error(QStringLiteral("%1: %2").arg(addon.item, error));
        continue;
      }
      // As both forks' tutorials make a zone: a cell set, then a zone of it
      // (v2606 combustion/fireFoam/LES/compartmentFire, 12 multicomponentFluid/filter)
      const QString set = addon.item + QStringLiteral("CellSet");
      DictNode &cells = root.listItem(QStringLiteral("actions"), {});
      cells.set(QStringLiteral("name"), set)
          .set(QStringLiteral("type"), QStringLiteral("cellSet"))
          .set(QStringLiteral("action"), QStringLiteral("new"))
          .set(QStringLiteral("source"), source);
      for (const DictNode::Entry &coeff : coeffs.entries())
        cells.set(coeff.key, coeff.value);
      root.listItem(QStringLiteral("actions"), {})
          .set(QStringLiteral("name"), addon.item)
          .set(QStringLiteral("type"), QStringLiteral("cellZoneSet"))
          .set(QStringLiteral("action"), QStringLiteral("new"))
          .set(QStringLiteral("source"), QStringLiteral("setToCellZone"))
          .set(QStringLiteral("set"), set);
    }
  }
  return issues;
}

} // namespace InitializationWriter
