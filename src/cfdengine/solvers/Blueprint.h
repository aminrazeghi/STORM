#ifndef BLUEPRINT_H
#define BLUEPRINT_H

#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

/**
 * Blueprint — the shape of a solver's case, from solvers.json: which regions it has and
 * the modules of each, collections such as phases, how regions couple, how the case is
 * initialised, how its files are laid out, and the run steps it adds. Holds no case
 * state; BlueprintInterpreter applies it to a CaseSetup.
 */
// TODO: species, Lagrangian clouds, dynamic mesh, and overset. Species and clouds (and
// their injectors) are collections; dynamic mesh and overset would be modules with a
// steps entry, such as moveDynamicMesh or overPimpleDyMFoam's setup. None needs a change
// here: what they need is catalog entries and, where they write dictionaries, a module.
struct Blueprint {
  // -1 for no limit
  static constexpr int kUnlimited = -1;

  struct RegionSpec {
    // "fluid" or "solid"
    QString type;
    int min = 1;
    int max = 1;
    QStringList modules;
    // A kind of materials.json; empty when the region has no material of its own
    QString materialKind;
  };

  struct CollectionSpec {
    QString name;
    // "region" or "case"
    QString scope = QStringLiteral("region");
    // Only regions of this type have it; empty for every region
    QString regionType;
    int min = 0;
    int max = kUnlimited;
    QString materialKind;
    // Names of fields.json fields ("alpha.${phase}"), or fields written out
    QJsonArray fieldTemplates;
    // "all", or "allButLast": two-phase VoF solves one fraction for two phases
    QString fieldsFor = QStringLiteral("all");
    // Of modules.json's pairOptions: settings of each pair of items
    QStringList pairOptions;
    // Of modules.json's itemSchemas
    QString itemSchemaRef;
    QJsonArray itemParams;
  };

  struct StepSpec {
    QString id;
    QString stage;
    QString command;
    QStringList arguments;
    bool perRegion = false;
    // Logical case files whose contents the step reads
    QStringList inputs;
  };

  QVector<RegionSpec> regions;
  // "single", or "cellZones" when the regions are the mesh's cell zones
  QString regionSource = QStringLiteral("single");
  QVector<CollectionSpec> collections;
  // Pairs of region types that couple, and the condition of each field on both sides
  QVector<QPair<QString, QString>> interfacePairs;
  QMap<QString, QString> interfaceBcs;
  QStringList initializationFields;
  // "uniform", "setFields", "potentialFoam", or "mapFields"
  QString initializationTool = QStringLiteral("uniform");
  // "singleRegion" or "multiRegion"
  QString layout = QStringLiteral("singleRegion");
  // Ids of modules.json's steps, or written out (id and stage at least)
  QVector<StepSpec> steps;

  const RegionSpec *region(const QString &type) const;
  const CollectionSpec *collection(const QString &name) const;
  // Every module of every region type, in order, once each
  QStringList allModules() const;

  // Reads a blueprint already merged with any overrides; step ids are left for the
  // registry to resolve against the catalog
  static Blueprint fromJson(const QJsonObject &obj);
};

/** RFC 7386: patch's objects merge into target's, recursively; anything else in patch
 *  replaces what target has; null removes it, so an override's "max": null leaves a
 *  collection with no limit, which is what a missing max means. */
QJsonObject mergePatch(const QJsonObject &target, const QJsonObject &patch);

#endif // !BLUEPRINT_H
