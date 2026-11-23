#ifndef EFFECTIVECASE_H
#define EFFECTIVECASE_H

#include "Issue.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

struct SolverDefinition;

/** A field of a region's 0/ directory. */
struct EffectiveField {
  // Its id in fields.json, or its name for a field a blueprint writes out
  QString id;
  // As in 0/: "U", "alpha.water"
  QString name;
  // The catalog's entry, with name filled in
  QJsonObject spec;
  // The collection item or addon instance it belongs to, if any
  QString item;
  // The uniform internal value: the region's initialFields, or the catalog's default
  QJsonValue internal;

  QString kind() const { return spec.value(QStringLiteral("kind")).toString(); }
  QString foamClass() const { return spec.value(QStringLiteral("class")).toString(); }
  QString dimensions() const { return spec.value(QStringLiteral("dimensions")).toString(); }
};

/** The condition of one field on one patch. */
struct EffectiveBc {
  QString type;
  // Every parameter of the type, set or defaulted
  QJsonObject params;
  // What the patch's role allows for the field; empty when it is fixed
  QStringList allowed;
  bool editable = true;
  // "value", "gradient", "mixed", or "none", from bcTypes.json
  QString constrains;
};

struct EffectivePatch {
  QString name;
  // inlet, outlet, opening, wall, interface, or a constraint type (empty, symmetry,
  // symmetryPlane, wedge, cyclic); empty when unassigned
  QString role;
  // The region across an interface
  QString neighbour;
  // By field name
  QMap<QString, EffectiveBc> bcs;
};

struct EffectiveItem {
  QString name;
  // Its settings, set or defaulted
  QJsonObject values;
  QString materialName;
  QJsonObject material;
};

struct EffectiveCollection {
  QString name;
  QVector<EffectiveItem> items;
  // Pair key ("air+water") → its options, set or defaulted
  QMap<QString, QJsonObject> pairs;

  QStringList itemNames() const;
};

struct EffectiveAddon {
  QString addon;
  QString item;
  QJsonObject params;
  // A zone topoSet makes from params' selector before the run
  bool zoneFromSelector = false;
};

struct InitializationItem {
  QString name;
  QJsonObject selector;
  // Field name → value inside the selection
  QMap<QString, QJsonValue> values;
};

struct EffectiveRegion {
  QString name;
  QString type;
  QStringList modules;
  // "<module>/<option>" → its value, set or defaulted
  QMap<QString, QJsonValue> options;
  // Facet → the tag the options choose there, such as turbulence → rans
  QMap<QString, QString> facets;
  QString materialKind;
  QString materialName;
  QJsonObject material;
  QVector<EffectiveCollection> collections;
  QVector<EffectiveAddon> addons;
  QVector<EffectiveField> fields;
  QVector<EffectivePatch> patches;
  QVector<InitializationItem> initialization;
  // Overrides of generated dictionary entries: "<file>/<dict path>/<key>" → value,
  // null to remove it (regions/<r>/numerics/...; see NumericsOverrides)
  QMap<QString, QJsonValue> numerics;
  // Operating conditions as set: pRefCell, pRefPoint, pRefValue (regions/<r>/operating/...)
  QMap<QString, QJsonValue> operating;

  const EffectiveField *field(const QString &name) const;
  bool hasField(const QString &name) const { return field(name) != nullptr; }
  QStringList fieldNames() const;
  const EffectiveCollection *collection(const QString &name) const;
  QJsonValue option(const QString &module, const QString &key) const {
    return options.value(module + QLatin1Char('/') + key);
  }
  bool hasModule(const QString &module) const { return modules.contains(module); }
  // Whether a patch's condition on p or p_rgh fixes the pressure's value
  bool fixesPressure() const;
  // The equation a field is solved as, by its name in fvSolution and the log: T is the
  // enthalpy h where the energy module solves it; empty for a field no equation of its
  // own solves, such as a buoyant solver's p, which it computes from p_rgh
  QString equationOf(const QString &field) const;
  // The pressure's level at the reference cell when none is set: a buoyant solver's
  // absolute p (its initial value), as v2606's buoyantPimpleFoam sets p there to
  // pRefValue; 0 for a kinematic p or an incompressible p_rgh
  double defaultPRefValue() const;
};

struct EffectiveInterface {
  // "<first>_to_<second>"
  QString name;
  QString first;
  QString second;
};

/**
 * EffectiveCase — what a solver's blueprint makes of a CaseSetup: the regions it
 * uses, each with its modules, settings, collections, addons, fields, and the condition
 * of every field on every patch; the interfaces between regions; and what is wrong.
 * Values the solver has no place for are left out, and applies() says which paths of
 * the ValueStore are used: the others are dormant.
 */
struct EffectiveCase {
  const SolverDefinition *solver = nullptr;
  // "singleRegion" or "multiRegion"
  QString layout = QStringLiteral("singleRegion");
  QVector<EffectiveRegion> regions;
  QVector<EffectiveInterface> interfaces;
  // "uniform", "setFields", "potentialFoam", or "mapFields"
  QString initializationTool;
  // "case/..." values as set, by their path
  QMap<QString, QJsonValue> caseValues;
  QList<Issue> issues;

  bool multiRegion() const { return layout == QLatin1String("multiRegion"); }
  const EffectiveRegion *region(const QString &name) const;
  // A case-wide value, such as caseValue("time/endTime", 1)
  QJsonValue caseValue(const QString &key, const QJsonValue &fallback = {}) const;

  // Whether a value at this path is used by the solver; false means dormant
  bool applies(const QString &path) const;
  // For the interpreter: paths that apply, and prefixes everything below applies
  QSet<QString> applicablePaths;
  QStringList applicablePrefixes;
};

#endif // !EFFECTIVECASE_H
