#include "CaseSetup.h"

#include "ScopePath.h"

#include <QJsonArray>
#include <QRegularExpression>

namespace {

// The role of a format-1 patch type: inlet, outlet, and wall stay; constraint types
// are their own role; "patch" has none
QString roleOfOldType(const QString &type) {
  static const QStringList kRoles = {QStringLiteral("inlet"), QStringLiteral("outlet"), QStringLiteral("wall"),
                                     QStringLiteral("symmetry"), QStringLiteral("empty")};
  return kRoles.contains(type) ? type : QString();
}

// "(10 0 0)" → [10, 0, 0]; anything else stays text
QJsonValue vectorFromText(const QString &text) {
  static const QRegularExpression kVector(QStringLiteral(R"(^\s*\(\s*(\S+)\s+(\S+)\s+(\S+)\s*\)\s*$)"));
  const QRegularExpressionMatch match = kVector.match(text);
  if (!match.hasMatch())
    return text;
  QJsonArray array;
  for (int i = 1; i <= 3; ++i) {
    bool ok = false;
    const double component = match.captured(i).toDouble(&ok);
    if (!ok)
      return text;
    array.append(component);
  }
  return array;
}

void migrateFormat1(const QJsonObject &physics, CaseSetup &setup) {
  const QJsonArray regionArray = physics.value(QStringLiteral("regions")).toArray();
  if (!regionArray.isEmpty())
    setup.tree.regions.clear();
  bool fluidMaterial = false;
  double nu = 1e-05;
  for (const QJsonValue &entry : regionArray) {
    const QJsonObject old = entry.toObject();
    RegionScope region;
    // Format 1's default name, kept so paths and dictionaries stay where they were
    region.name = old.value(QStringLiteral("name")).toString(QStringLiteral("region0"));
    region.type = old.value(QStringLiteral("type")).toString(QStringLiteral("fluid"));
    QStringList inlets;
    for (const QJsonValue &patchValue : old.value(QStringLiteral("patches")).toArray()) {
      const QJsonObject patch = patchValue.toObject();
      const QString name = patch.value(QStringLiteral("name")).toString();
      region.patches << name;
      const QString role = roleOfOldType(patch.value(QStringLiteral("type")).toString());
      if (!role.isEmpty())
        setup.values.set(ScopePath::patch(region.name, name) + QStringLiteral("/role"), role);
      if (role == QLatin1String("inlet"))
        inlets << name;
    }
    const QJsonObject values = old.value(QStringLiteral("values")).toObject();
    for (auto it = values.begin(); it != values.end(); ++it) {
      const QString module = it.key().section(QLatin1Char('.'), 0, 0);
      const QString setting = it.key().section(QLatin1Char('.'), 1);
      if (it.key() == QLatin1String("incompressibleFlow.nu")) {
        nu = it.value().toDouble(nu);
      } else if (it.key() == QLatin1String("incompressibleFlow.inletVelocity")) {
        const QJsonValue velocity = vectorFromText(it.value().toString());
        for (const QString &inlet : inlets)
          setup.values.set(ScopePath::patch(region.name, inlet) + QStringLiteral("/U/value"),
                           QJsonObject{{QStringLiteral("kind"), QStringLiteral("uniform")}, {QStringLiteral("value"), velocity}});
      } else if (module == QLatin1String("turbulence") && setting != QLatin1String("model")) {
        // The inlet and initial value of k, epsilon, omega, or nuTilda
        setup.values.set(ScopePath::region(region.name) + QStringLiteral("/initialFields/") + setting, it.value());
      } else if (it.key() == QLatin1String("vof.phases") || it.key() == QLatin1String("multiphaseEuler.phases")) {
        QStringList phases;
        for (const QJsonValue &phase : it.value().toArray())
          phases << phase.toString();
        region.collections.insert(QStringLiteral("phases"), phases);
      } else if (!setting.isEmpty()) {
        setup.values.set(ScopePath::moduleOption(region.name, module, setting), it.value());
      }
    }
    if (region.type == QLatin1String("fluid")) {
      setup.values.set(ScopePath::region(region.name) + QStringLiteral("/material"), QStringLiteral("Fluid"));
      fluidMaterial = true;
    }
    setup.tree.regions.append(region);
  }
  // nu was a setting of the flow; it is now a property of the region's material, with
  // the value the case was generated with
  if (fluidMaterial)
    setup.materials.append({QStringLiteral("Fluid"), QStringLiteral("incompressibleFluid"),
                            QJsonObject{{QStringLiteral("nu"), nu}, {QStringLiteral("rho"), 1}}});

  static const QStringList kTime = {QStringLiteral("endTime"), QStringLiteral("deltaT"), QStringLiteral("writeInterval"),
                                    QStringLiteral("maxCo")};
  const QJsonObject controls = physics.value(QStringLiteral("controls")).toObject();
  for (auto it = controls.begin(); it != controls.end(); ++it)
    setup.values.set((kTime.contains(it.key()) ? QStringLiteral("case/time/") : QStringLiteral("case/run/")) + it.key(),
                     it.value());
}

} // namespace

const Material *CaseSetup::material(const QString &name) const {
  for (const Material &material : materials) {
    if (material.name == name)
      return &material;
  }
  return nullptr;
}

QJsonObject CaseSetup::toJson() const {
  QJsonArray materialArray;
  for (const Material &material : materials)
    materialArray.append(QJsonObject{{QStringLiteral("name"), material.name},
                                     {QStringLiteral("kind"), material.kind},
                                     {QStringLiteral("properties"), material.properties}});
  QJsonObject pipelineObj;
  for (auto it = pipeline.cbegin(); it != pipeline.cend(); ++it)
    pipelineObj.insert(it.key(), it.value());
  return {{QStringLiteral("format"), kFormat},
          {QStringLiteral("tree"), tree.toJson()},
          {QStringLiteral("values"), values.toJson()},
          {QStringLiteral("materials"), materialArray},
          {QStringLiteral("pipeline"), pipelineObj}};
}

CaseSetup CaseSetup::fromJson(const QJsonObject &physics) {
  CaseSetup setup;
  if (physics.value(QStringLiteral("format")).toInt() < kFormat) {
    migrateFormat1(physics, setup);
    return setup;
  }
  setup.tree = ScopeTree::fromJson(physics.value(QStringLiteral("tree")).toObject());
  setup.values = ValueStore::fromJson(physics.value(QStringLiteral("values")).toObject());
  for (const QJsonValue &entry : physics.value(QStringLiteral("materials")).toArray()) {
    const QJsonObject obj = entry.toObject();
    setup.materials.append({obj.value(QStringLiteral("name")).toString(), obj.value(QStringLiteral("kind")).toString(),
                            obj.value(QStringLiteral("properties")).toObject()});
  }
  const QJsonObject pipelineObj = physics.value(QStringLiteral("pipeline")).toObject();
  for (auto it = pipelineObj.begin(); it != pipelineObj.end(); ++it)
    setup.pipeline.insert(it.key(), it.value().toString());
  return setup;
}
