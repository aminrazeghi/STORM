#ifndef SOLVERDEFINITION_H
#define SOLVERDEFINITION_H

#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>

/**
 * SolverDefinition — one solver of solvers.json, as loaded. Solvers are data, not
 * classes: family picks the C++ class, and modules the physics it composes.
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
  QStringList modules;
  // For a multi-region family: the modules of each region type, "fluid" and "solid"
  QMap<QString, QStringList> regionModules;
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

  bool isTransient() const { return tags.value(QStringLiteral("time")).contains(QStringLiteral("transient")); }
  bool isSteady() const { return tags.value(QStringLiteral("time")).contains(QStringLiteral("steady")); }
  // The feature IForkAdapter::supports() answers for a ◐ tag
  QString limitedFeature(const QString &facet, const QString &tag) const { return id + QLatin1Char(':') + facet + QLatin1Char(':') + tag; }

  // Reads what is there; SolverRegistry checks it
  static SolverDefinition fromJson(const QJsonObject &obj);
};

#endif // !SOLVERDEFINITION_H
