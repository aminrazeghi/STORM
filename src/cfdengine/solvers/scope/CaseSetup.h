#ifndef CASESETUP_H
#define CASESETUP_H

#include "ScopeTree.h"
#include "ValueStore.h"

#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QVector>

/**
 * Material — a material the user defined in this project, beside the catalog's
 * database (fluids.json, solids.json). properties follow the kind's schema in materials.json.
 */
struct Material {
  QString name;
  // "incompressibleFluid", "thermoFluid", or "solid"
  QString kind;
  QJsonObject properties;

  bool operator==(const Material &other) const {
    return name == other.name && kind == other.kind && properties == other.properties;
  }
};

/**
 * Parameter — a named value of the project, given by an expression of numbers and other
 * parameters ("0.2", "2*Uin"), which settings can use (ValueStore's expressions). Written
 * into the case as system/caseParameters, which the case's files include.
 */
struct Parameter {
  QString name;
  QString expression;
  // As the catalogs write units ("m/s"), or empty for none given
  QString unit;
  QString comment;
  // Pinned with the star: listed first, and in the project tree
  bool key = false;

  QJsonObject toJson() const;
  static Parameter fromJson(const QJsonObject &obj);
  bool operator==(const Parameter &other) const {
    return name == other.name && expression == other.expression && unit == other.unit && comment == other.comment && key == other.key;
  }
};

/**
 * CaseSetup — the physics of a project: the scope tree, every value set in it (dormant
 * ones included), the user's materials, and the hash each run step had when it last
 * completed. Saved as the "physics" object of the project file, format 3. Solvers,
 * modules, and catalogs hold no case state: they read this.
 */
struct CaseSetup {
  static constexpr int kFormat = 3;

  ScopeTree tree;
  ValueStore values;
  QVector<Material> materials;
  // In the order the user put them
  QVector<Parameter> parameters;
  // Step id → hash of its inputs when it last completed (StepPipeline)
  QMap<QString, QString> pipeline;

  const Material *material(const QString &name) const;
  const Parameter *parameter(const QString &name) const;

  QJsonObject toJson() const;
  // Reads format 2, and migrates format 1 (regions with "<module>.<setting>" values,
  // and run controls) and files without physics, which get one fluid region
  static CaseSetup fromJson(const QJsonObject &physics);

  bool operator==(const CaseSetup &other) const {
    return tree == other.tree && values == other.values && materials == other.materials &&
           parameters == other.parameters && pipeline == other.pipeline;
  }
};

#endif // !CASESETUP_H
