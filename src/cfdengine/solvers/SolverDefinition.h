#ifndef SOLVERDEFINITION_H
#define SOLVERDEFINITION_H

#include "Blueprint.h"

#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>

/**
 * SolverDefinition — one solver of solvers.json, as loaded. Solvers are data, not
 * classes: family picks the C++ class, and the blueprint the shape of its case,
 * including the physics modules of each region.
 */
struct SolverDefinition {
  // How one fork starts this solver: foamRun -solver incompressibleFluid
  struct Executable {
    QString command;
    QStringList arguments;
  };

  QString id;
  QString displayName;
  // "segregated", "densityBased", "multiRegion", "solid", or "init"
  QString family;
  // "simple", "piso", "pimple", "density-based", or empty
  QString algorithm;
  // The blueprint as solvers.json gives it, merged with the solver's overrides
  QJsonObject blueprintJson;
  // The shared blueprint it takes, if any
  QString blueprintRef;
  Blueprint blueprint;
  // Facet id → the tags it supports there. A facet that does not apply is missing.
  QMap<QString, QStringList> tags;
  // Facet id → tags supported only where the fork adapter confirms them (◐)
  QMap<QString, QStringList> limited;
  // "esi" or "foundation" → how that fork runs it
  QMap<QString, Executable> executables;
  // "main" or "init"
  QString role = QStringLiteral("main");
  int tier = 1;
  bool hidden = false;
  // A transient solver's time step: "fixed" or "adjustable"; empty is adjustable when
  // transient (solvers.json's timeStep)
  QString timeStep;

  bool isTransient() const { return tags.value(QStringLiteral("time")).contains(QStringLiteral("transient")); }
  bool isSteady() const { return tags.value(QStringLiteral("time")).contains(QStringLiteral("steady")); }
  // Whether controlDict's adjustTimeStep and maxCo set the time step: transient solvers
  // but those that keep deltaT throughout (icoFoam and pisoFoam read neither)
  bool adjustableTimeStep() const { return isTransient() && timeStep != QLatin1String("fixed"); }
  // The feature IForkAdapter::supports() answers for a ◐ tag
  QString limitedFeature(const QString &facet, const QString &tag) const { return id + QLatin1Char(':') + facet + QLatin1Char(':') + tag; }
  // Every module of the blueprint's regions, in order
  QStringList modules() const { return blueprint.allModules(); }

  // Reads what is there, taking blueprintRef from blueprints; SolverRegistry checks it
  static SolverDefinition fromJson(const QJsonObject &obj, const QJsonObject &blueprints = {});
};

#endif // !SOLVERDEFINITION_H
