#include "MeshParameters.h"

#include "solvers/ParameterReferences.h"
#include "solvers/scope/Parameters.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>

#include <cmath>

namespace MeshParameters {

namespace {

const QString kBlockMesh = QStringLiteral("blockMesh");
const QString kSnappy = QStringLiteral("snappyHexMesh");
const QString kCfMesh = QStringLiteral("cfMesh");
const QString kPatchMesh = QStringLiteral("patchMesh/");

QString groupOf(const QString &key) { return ValueStore::keyPath(key).mid(Parameters::kMeshPrefix.size()); }

QJsonObject settingsOf(const CaseModel &model, const QString &group) {
  if (group == kBlockMesh)
    return model.blockMesh.hasDomain ? model.blockMesh.toJson() : QJsonObject();
  if (group == kSnappy)
    return model.snappy.toJson();
  if (group == kCfMesh)
    return model.cfMesh.toJson();
  return {};
}

// A patch's own levels or layers: {patch, which}, or empty
QStringList patchSetting(const QString &key) {
  const QString pointer = ValueStore::keyPointer(key);
  if (groupOf(key) != kSnappy || !pointer.startsWith(kPatchMesh))
    return {};
  const QString rest = pointer.mid(kPatchMesh.size());
  return {rest.section(QLatin1Char('/'), 0, -2), rest.section(QLatin1Char('/'), -1)};
}

// A level within its limits, unless it marks where the setting is written
void setPatchNumber(CaseModel &model, const QStringList &setting, int value, bool bounded) {
  PatchMeshSettings &patch = model.snappy.patchMesh[setting[0]];
  if (setting[1] == QLatin1String("layers")) {
    patch.layers = value;
    return;
  }
  if (!patch.refine) {
    patch.refine = true;
    patch.levelMin = model.snappy.surfaceLevelMin;
    patch.levelMax = model.snappy.surfaceLevelMax;
  }
  (setting[1] == QLatin1String("levelMin") ? patch.levelMin : patch.levelMax) = bounded ? qBound(0, value, 10) : value;
}

QMap<QString, QString> expressionsOf(const CaseModel &model, const QString &group = {}) {
  QMap<QString, QString> found;
  const QMap<QString, QString> expressions = model.setup.values.expressions();
  for (auto it = expressions.lowerBound(Parameters::kMeshPrefix); it != expressions.cend() && Parameters::isMeshKey(it.key()); ++it) {
    if (group.isEmpty() || groupOf(it.key()) == group)
      found.insert(it.key(), it.value());
  }
  return found;
}

bool same(double a, double b) { return std::abs(a - b) <= 1e-11 * std::max(std::abs(a), std::abs(b)); }

} // namespace

bool any(const CaseModel &model) { return !expressionsOf(model).isEmpty(); }

QJsonValue number(const CaseModel &model, const QString &key) {
  if (const QStringList setting = patchSetting(key); !setting.isEmpty()) {
    const auto patch = model.snappy.patchMesh.constFind(setting[0]);
    if (patch == model.snappy.patchMesh.cend())
      return QJsonValue(QJsonValue::Undefined);
    if (setting[1] == QLatin1String("layers"))
      return patch->layers >= 0 ? QJsonValue(patch->layers) : QJsonValue(QJsonValue::Undefined);
    if (!patch->refine)
      return QJsonValue(QJsonValue::Undefined);
    return setting[1] == QLatin1String("levelMin") ? patch->levelMin : patch->levelMax;
  }
  return ValueStore::numberAt(settingsOf(model, groupOf(key)), ValueStore::keyPointer(key));
}

void setNumber(CaseModel &model, const QString &key, double value) {
  const QString group = groupOf(key);
  if (const QStringList setting = patchSetting(key); !setting.isEmpty()) {
    setPatchNumber(model, setting, int(std::lround(value)), true);
    return;
  }
  const QString pointer = ValueStore::keyPointer(key);
  // The other two coordinates stay where they appear to be
  if (group == kSnappy && pointer.startsWith(QLatin1String("location/")) && !model.snappy.hasLocation) {
    model.snappy.location = model.snappy.effectiveLocation(model.blockMesh);
    model.snappy.hasLocation = true;
  }
  QJsonObject settings = settingsOf(model, group);
  // cfMesh's quality limits are kept only once set
  static const QString kQuality = QStringLiteral("qualityLimits");
  if (const QString limit = pointer.section(QLatin1Char('/'), 1); group == kCfMesh && pointer.startsWith(kQuality + QLatin1Char('/')) &&
                                                                  CfMeshSettings::qualityKeywords().contains(limit)) {
    QJsonObject limits = settings.value(kQuality).toObject();
    if (!limits.contains(limit))
      limits.insert(limit, 0);
    settings.insert(kQuality, limits);
  }
  // A setting whose item is gone is not brought back
  if (settings.isEmpty() || !ValueStore::numberAt(settings, pointer).isDouble())
    return;
  const QJsonObject changed = ValueStore::withNumberAt(settings, pointer, value).toObject();
  if (group == kBlockMesh)
    model.blockMesh = BlockMeshSettings::fromJson(changed);
  else if (group == kSnappy)
    model.snappy = SnappySettings::fromJson(changed);
  else if (group == kCfMesh)
    model.cfMesh = CfMeshSettings::fromJson(changed);
}

bool resolve(CaseModel &model) {
  const QMap<QString, QString> expressions = expressionsOf(model);
  if (expressions.isEmpty())
    return false;
  const Parameters::Table table(model.setup.parameters);
  bool changed = false;
  for (auto it = expressions.cbegin(); it != expressions.cend(); ++it) {
    const Parameters::Evaluated evaluated = table.evaluate(it.value());
    const QJsonValue now = number(model, it.key());
    if (!evaluated.value || (now.isDouble() && now.toDouble() == *evaluated.value))
      continue;
    setNumber(model, it.key(), *evaluated.value);
    changed = changed || number(model, it.key()) != now;
  }
  return changed;
}

bool follow(CaseModel &model, const CaseModel &before) {
  const QMap<QString, QString> expressions = expressionsOf(model);
  QMap<QString, QString> kept;
  QHash<QString, std::pair<QJsonObject, QJsonObject>> settings;
  for (auto it = expressions.cbegin(); it != expressions.cend(); ++it) {
    const QString group = groupOf(it.key());
    if (!settings.contains(group))
      settings.insert(group, {settingsOf(before, group), settingsOf(model, group)});
    const auto &[was, now] = settings[group];
    const std::optional<QString> pointer = was == now ? ValueStore::keyPointer(it.key())
                                                       : ValueStore::movedPointer(was, now, ValueStore::keyPointer(it.key()));
    if (!pointer)
      continue;
    const QString key = ValueStore::expressionKey(ValueStore::keyPath(it.key()), *pointer);
    const QJsonValue value = number(model, key);
    if (value.isDouble() && value == number(before, it.key()))
      kept.insert(key, it.value());
  }
  if (kept == expressions)
    return false;
  for (const QString &key : expressions.keys())
    model.setup.values.setExpression(key, QString());
  for (auto it = kept.cbegin(); it != kept.cend(); ++it)
    model.setup.values.setExpression(it.key(), it.value());
  return true;
}

bool reconcile(CaseModel &model) {
  const Parameters::Table table(model.setup.parameters);
  const QMap<QString, QString> expressions = expressionsOf(model);
  bool changed = false;
  for (auto it = expressions.cbegin(); it != expressions.cend(); ++it) {
    const QJsonValue now = number(model, it.key());
    const Parameters::Evaluated evaluated = table.evaluate(it.value());
    if (now.isDouble() && (!evaluated.value || same(now.toDouble(), *evaluated.value)))
      continue;
    model.setup.values.setExpression(it.key(), QString());
    changed = true;
  }
  return changed;
}

QString problem(const CaseModel &model, const QString &group) {
  const Parameters::Table table(model.setup.parameters);
  const QMap<QString, QString> expressions = expressionsOf(model, group);
  for (auto it = expressions.cbegin(); it != expressions.cend(); ++it) {
    const Parameters::Evaluated evaluated = table.evaluate(it.value());
    if (!evaluated.value)
      return QObject::tr("%1 = %2 has no value: %3").arg(Parameters::label(it.key()), it.value(), evaluated.error);
    const QJsonValue now = number(model, it.key());
    if (now.isDouble() && !same(now.toDouble(), *evaluated.value))
      return QObject::tr("%1 = %2 is %3, which this setting cannot be").arg(Parameters::label(it.key()), it.value()).arg(*evaluated.value);
  }
  return {};
}

QString unit(const QString &key) {
  const QString group = groupOf(key);
  QStringList parts = ValueStore::keyPointer(key).split(QLatin1Char('/'), Qt::SkipEmptyParts);
  bool index = false;
  if (parts.size() > 1 && (parts.last().toInt(&index), index))
    parts.removeLast();
  const QString name = parts.isEmpty() ? QString() : parts.last();
  if (name == QLatin1String("featureAngle"))
    return QStringLiteral("°");
  static const QStringList blockMesh{"min", "max"};
  static const QStringList snappy{"regionMin", "regionMax", "location", "featureMinLength"};
  static const QStringList cfMesh{"maxCellSize", "boundaryCellSize", "boundaryCellSizeRefinementThickness", "minCellSize",
                                  "cellSize", "refinementThickness", "centre", "p0", "p1", "lengths", "radius", "radius0",
                                  "radius1", "radius0Inner", "radius0Outer", "radius1Inner", "radius1Outer", "origin",
                                  "scalingDistance", "maxFirstLayerThickness"};
  const QStringList &lengths = group == kBlockMesh ? blockMesh : group == kSnappy ? snappy : cfMesh;
  return lengths.contains(name) ? QStringLiteral("m") : QString();
}

QString unitWarning(const CaseModel &model, const QString &key) {
  const QString expected = unit(key);
  const Parameters::Evaluated evaluated = Parameters::Table(model.setup.parameters).evaluate(model.setup.values.expression(key));
  if (!evaluated.unitWarning.isEmpty())
    return evaluated.unitWarning;
  if (expected.isEmpty() || !evaluated.unit.isKnown() || evaluated.unit.sameAs(Unit::parse(expected)))
    return {};
  return QObject::tr("Not in %1, the setting's unit: the number is used as it is").arg(expected);
}

QByteArray referring(const CaseModel &model, const std::function<QByteArray(const CaseModel &)> &render, Expression::Syntax syntax) {
  const QByteArray text = render(model);
  QMap<QString, QString> following = ParameterReferences::followers(model.setup);
  for (auto it = following.begin(); it != following.end();)
    it = Parameters::isMeshKey(it.key()) ? std::next(it) : following.erase(it);
  if (following.isEmpty())
    return text;
  const QHash<qint64, QString> marks = ParameterReferences::sentinels(following.keys());
  CaseModel marked = model;
  // The patches' own last: reading the settings from JSON keeps a level within its limits
  for (const bool patches : {false, true}) {
    for (auto it = marks.cbegin(); it != marks.cend(); ++it) {
      const QStringList patch = patchSetting(it.value());
      if (patch.isEmpty() == patches || !number(model, it.value()).isDouble())
        continue;
      if (patches)
        setPatchNumber(marked, patch, int(it.key()), false);
      else
        setNumber(marked, it.value(), double(it.key()));
    }
  }
  const auto valueOf = [&model](const QString &key) -> std::optional<double> {
    const QJsonValue value = number(model, key);
    return value.isDouble() ? std::optional<double>(value.toDouble()) : std::nullopt;
  };
  return ParameterReferences::withReferences(text, render(marked), following, marks, valueOf, syntax);
}

} // namespace MeshParameters
