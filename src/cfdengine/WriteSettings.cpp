#include "WriteSettings.h"

#include "solvers/scope/ValueStore.h"

#include <QCoreApplication>
#include <QStringList>

namespace WriteSettings {

namespace {

QString tr(const char *text) { return QCoreApplication::translate("WriteSettings", text); }

QString text(const Setting &setting, const QJsonValue &value) {
  if (setting.type == QLatin1String("bool"))
    return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
  if (setting.type == QLatin1String("integer"))
    return QString::number(value.toInt());
  return value.toString();
}

} // namespace

const QList<Setting> &all() {
  static const QList<Setting> settings = {
      {QStringLiteral("writeFormat"), tr("Write format"), QStringLiteral("enum"), QStringLiteral("binary"),
       {QStringLiteral("binary"), QStringLiteral("ascii")}, 0, 0,
       tr("How the mesh and the fields are written. Binary is several times faster to read and write and about half the "
          "size; ASCII can be read and edited in a text editor. Headers stay text either way.")},
      {QStringLiteral("writePrecision"), tr("Write precision"), QStringLiteral("integer"), 6, {}, 1, 20,
       tr("Significant digits of the numbers written in ASCII. Binary files keep full precision whatever this is.")},
      {QStringLiteral("writeCompression"), tr("Write compression"), QStringLiteral("enum"), QStringLiteral("off"),
       {QStringLiteral("off"), QStringLiteral("on")}, 0, 0,
       tr("On writes each file gzipped (.gz): smaller, but slower to write and to read. OpenFOAM and ParaView read either.")},
      {QStringLiteral("timeFormat"), tr("Time format"), QStringLiteral("enum"), QStringLiteral("general"),
       {QStringLiteral("general"), QStringLiteral("fixed"), QStringLiteral("scientific")}, 0, 0,
       tr("How time directories are named: general (0.01, or 1e-05 when short), fixed (0.010000), or scientific (1.000000e-02).")},
      {QStringLiteral("timePrecision"), tr("Time precision"), QStringLiteral("integer"), 6, {}, 1, 20,
       tr("Significant digits of the time directories' names. Too few makes close times share a name; OpenFOAM raises it when needed.")},
      {QStringLiteral("purgeWrite"), tr("Keep latest times"), QStringLiteral("integer"), 0, {}, 0, 100000,
       tr("How many of the latest time directories a run keeps, deleting older ones as it writes; 0 keeps them all.")},
      {QStringLiteral("runTimeModifiable"), tr("Reread dictionaries while running"), QStringLiteral("bool"), true, {}, 0, 0,
       tr("A running solver rereads controlDict, fvSchemes, fvSolution, and the like when they change, so edits take effect without restarting.")},
  };
  return settings;
}

QString path(const QString &key) { return QStringLiteral("case/write/") + key; }

Lookup lookupIn(const ValueStore &values) {
  return [&values](const QString &path) { return values.value(path); };
}

QJsonValue value(const Lookup &lookup, const QString &key) {
  for (const Setting &setting : all()) {
    if (setting.key != key)
      continue;
    const QJsonValue stored = lookup(path(key));
    if (setting.type == QLatin1String("enum"))
      return stored.isString() && setting.choices.contains(stored.toString()) ? stored : setting.fallback;
    if (setting.type == QLatin1String("bool"))
      return stored.isBool() ? stored : setting.fallback;
    if (stored.isDouble())
      return qBound(setting.minimum, stored.toInt(), setting.maximum);
    return setting.fallback;
  }
  return {};
}

QList<QPair<QString, QString>> entries(const Lookup &lookup) {
  QList<QPair<QString, QString>> list;
  for (const Setting &setting : all())
    list.append({setting.key, text(setting, value(lookup, setting.key))});
  return list;
}

QString controlDictLines(const Lookup &lookup) {
  QString lines;
  for (const auto &[key, entry] : entries(lookup))
    lines += key.leftJustified(15) + QLatin1Char(' ') + entry + QStringLiteral(";\n");
  return lines;
}

QVariantList view(const Lookup &lookup) {
  QVariantList list;
  for (const Setting &setting : all()) {
    QVariantMap spec{{QStringLiteral("key"), setting.key},
                     {QStringLiteral("label"), setting.label},
                     {QStringLiteral("type"), setting.type},
                     {QStringLiteral("path"), path(setting.key)},
                     {QStringLiteral("description"), setting.description},
                     {QStringLiteral("default"), setting.fallback.toVariant()},
                     {QStringLiteral("value"), value(lookup, setting.key).toVariant()}};
    if (setting.type == QLatin1String("enum"))
      spec.insert(QStringLiteral("enum"), setting.choices);
    else if (setting.type == QLatin1String("integer"))
      spec.insert(QStringLiteral("min"), setting.minimum), spec.insert(QStringLiteral("max"), setting.maximum);
    list.append(spec);
  }
  return list;
}

void apply(ValueStore &values, const QVariantMap &settings) {
  for (const Setting &setting : all()) {
    if (settings.contains(setting.key))
      values.set(path(setting.key), QJsonValue::fromVariant(settings.value(setting.key)));
  }
}

} // namespace WriteSettings
