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

const Parameter *CaseSetup::parameter(const QString &name) const {
  for (const Parameter &parameter : parameters) {
    if (parameter.name == name)
      return &parameter;
  }
  return nullptr;
}

QJsonObject Parameter::toJson() const {
  QJsonObject obj{{QStringLiteral("name"), name}, {QStringLiteral("expression"), expression}};
  if (!unit.isEmpty())
    obj.insert(QStringLiteral("unit"), unit);
  if (!comment.isEmpty())
    obj.insert(QStringLiteral("comment"), comment);
  if (key)
    obj.insert(QStringLiteral("key"), true);
  return obj;
}

Parameter Parameter::fromJson(const QJsonObject &obj) {
  Parameter parameter;
  parameter.name = obj.value(QStringLiteral("name")).toString();
  // A number written as a number reads as its text
  const QJsonValue expression = obj.value(QStringLiteral("expression"));
  parameter.expression = expression.isDouble() ? QString::number(expression.toDouble(), 'g', 17) : expression.toString();
  parameter.unit = obj.value(QStringLiteral("unit")).toString();
  parameter.comment = obj.value(QStringLiteral("comment")).toString();
  parameter.key = obj.value(QStringLiteral("key")).toBool();
  return parameter;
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
  QJsonObject obj{{QStringLiteral("format"), kFormat},
                  {QStringLiteral("tree"), tree.toJson()},
                  {QStringLiteral("values"), values.toJson()},
                  {QStringLiteral("materials"), materialArray},
                  {QStringLiteral("pipeline"), pipelineObj}};
  // Only where there are any, so a project without them reads as before
  if (!parameters.isEmpty()) {
    QJsonArray parameterArray;
    for (const Parameter &parameter : parameters)
      parameterArray.append(parameter.toJson());
    obj.insert(QStringLiteral("parameters"), parameterArray);
  }
  const QJsonObject expressions = values.expressionsToJson();
  if (!expressions.isEmpty())
    obj.insert(QStringLiteral("expressions"), expressions);
  return obj;
}

// Before format 3 an inlet's U, k, ε, and ω defaulted to fixedValue; they now default to
// surfaceNormalFixedValue and the turbulent inlets. An older inlet keeps the type it had,
// so its case is written as before.
static void pinFormat2InletTypes(CaseSetup &setup) {
  for (const RegionScope &region : setup.tree.regions)
    for (const QString &patch : region.patches) {
      const QString base = QStringLiteral("regions/%1/patches/%2/").arg(region.name, patch);
      if (setup.values.value(base + QStringLiteral("role")).toString() != QLatin1String("inlet"))
        continue;
      for (const char *field : {"U", "k", "epsilon", "omega"}) {
        const QString type = base + QLatin1String(field) + QStringLiteral("/type");
        if (!setup.values.contains(type))
          setup.values.set(type, QStringLiteral("fixedValue"));
      }
    }
}

CaseSetup CaseSetup::fromJson(const QJsonObject &physics) {
  CaseSetup setup;
  const int format = physics.value(QStringLiteral("format")).toInt();
  if (format < 2) {
    migrateFormat1(physics, setup);
    pinFormat2InletTypes(setup);
    return setup;
  }
  setup.tree = ScopeTree::fromJson(physics.value(QStringLiteral("tree")).toObject());
  setup.values = ValueStore::fromJson(physics.value(QStringLiteral("values")).toObject());
  setup.values.setExpressionsFromJson(physics.value(QStringLiteral("expressions")).toObject());
  for (const QJsonValue &entry : physics.value(QStringLiteral("parameters")).toArray())
    setup.parameters.append(Parameter::fromJson(entry.toObject()));
  for (const QJsonValue &entry : physics.value(QStringLiteral("materials")).toArray()) {
    const QJsonObject obj = entry.toObject();
    setup.materials.append({obj.value(QStringLiteral("name")).toString(), obj.value(QStringLiteral("kind")).toString(),
                            obj.value(QStringLiteral("properties")).toObject()});
  }
  const QJsonObject pipelineObj = physics.value(QStringLiteral("pipeline")).toObject();
  for (auto it = pipelineObj.begin(); it != pipelineObj.end(); ++it)
    setup.pipeline.insert(it.key(), it.value().toString());
  if (format < 3)
    pinFormat2InletTypes(setup);
  return setup;
}
