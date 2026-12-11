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
  // Step id → hash of its inputs when it last completed (StepPipeline)
  QMap<QString, QString> pipeline;

  const Material *material(const QString &name) const;

  QJsonObject toJson() const;
  // Reads format 2, and migrates format 1 (regions with "<module>.<setting>" values,
  // and run controls) and files without physics, which get one fluid region
  static CaseSetup fromJson(const QJsonObject &physics);

  bool operator==(const CaseSetup &other) const {
    return tree == other.tree && values == other.values && materials == other.materials && pipeline == other.pipeline;
  }
};

#endif // !CASESETUP_H
