#pragma once

// Cases the solver tests share, shaped like OpenFOAM's tutorials, and helpers to look
// into what a solver generates.

#include "cfdengine/solvers/DictBuilder.h"
#include "cfdengine/solvers/ForkAdapter.h"
#include "cfdengine/solvers/scope/CaseSetup.h"
#include "cfdengine/solvers/scope/ScopePath.h"

#include <QFile>
#include <QJsonArray>

#include <memory>

namespace cases {

inline std::unique_ptr<IForkAdapter> esi() { return IForkAdapter::create(FoamEnvironment::Variant::Esi, QVersionNumber(2606)); }
inline std::unique_ptr<IForkAdapter> foundation() {
  return IForkAdapter::create(FoamEnvironment::Variant::Foundation, QVersionNumber(12));
}

inline QByteArray readFile(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

inline void setRole(CaseSetup &setup, const QString &region, const QString &patch, const QString &role) {
  setup.values.set(ScopePath::patch(region, patch) + QStringLiteral("/role"), role);
}

// pitzDaily's patches, with the kinematic viscosity it is generated with
inline CaseSetup pitzDaily(const QString &turbulence = QStringLiteral("kEpsilon")) {
  CaseSetup setup;
  RegionScope &region = setup.tree.regions.first();
  region.patches = {QStringLiteral("inlet"), QStringLiteral("outlet"), QStringLiteral("upperWall"),
                    QStringLiteral("lowerWall"), QStringLiteral("frontAndBack")};
  setRole(setup, region.name, QStringLiteral("inlet"), QStringLiteral("inlet"));
  setRole(setup, region.name, QStringLiteral("outlet"), QStringLiteral("outlet"));
  setRole(setup, region.name, QStringLiteral("upperWall"), QStringLiteral("wall"));
  setRole(setup, region.name, QStringLiteral("lowerWall"), QStringLiteral("wall"));
  setRole(setup, region.name, QStringLiteral("frontAndBack"), QStringLiteral("empty"));
  // The tutorial's inlet fixes U and the model's fields, which are not the inlet's defaults
  QStringList fixed{QStringLiteral("U")};
  if (turbulence != QLatin1String("laminar"))
    fixed << QStringLiteral("k");
  if (turbulence.contains(QLatin1String("Epsilon")))
    fixed << QStringLiteral("epsilon");
  if (turbulence.contains(QLatin1String("Omega")))
    fixed << QStringLiteral("omega");
  for (const QString &field : fixed)
    setup.values.set(ScopePath::patch(region.name, QStringLiteral("inlet")) + QLatin1Char('/') + field + QStringLiteral("/type"),
                     QStringLiteral("fixedValue"));
  setup.materials.append({QStringLiteral("Fluid"), QStringLiteral("incompressibleFluid"),
                          QJsonObject{{QStringLiteral("nu"), 1e-05}, {QStringLiteral("rho"), 1}}});
  setup.values.set(ScopePath::region(region.name) + QStringLiteral("/material"), QStringLiteral("Fluid"));
  setup.values.set(ScopePath::moduleOption(region.name, QStringLiteral("turbulence"), QStringLiteral("model")), turbulence);
  return setup;
}

// damBreak's patches, water and air from the starter materials, and the column of
// water a box selector fills
inline CaseSetup damBreak() {
  CaseSetup setup;
  RegionScope &region = setup.tree.regions.first();
  const QString name = region.name;
  region.patches = {QStringLiteral("leftWall"), QStringLiteral("rightWall"), QStringLiteral("lowerWall"),
                    QStringLiteral("atmosphere"), QStringLiteral("defaultFaces")};
  for (const QString &wall : {QStringLiteral("leftWall"), QStringLiteral("rightWall"), QStringLiteral("lowerWall")})
    setRole(setup, name, wall, QStringLiteral("wall"));
  setRole(setup, name, QStringLiteral("atmosphere"), QStringLiteral("opening"));
  setRole(setup, name, QStringLiteral("defaultFaces"), QStringLiteral("empty"));
  region.collections.insert(QStringLiteral("phases"), {QStringLiteral("water"), QStringLiteral("air")});
  setup.values.set(ScopePath::item(name, QStringLiteral("phases"), QStringLiteral("water")) + QStringLiteral("/material"),
                   QStringLiteral("Water"));
  setup.values.set(ScopePath::item(name, QStringLiteral("phases"), QStringLiteral("air")) + QStringLiteral("/material"),
                   QStringLiteral("Air"));
  setup.values.set(ScopePath::pair(name, QStringLiteral("phases"), QStringLiteral("water"), QStringLiteral("air")) +
                       QStringLiteral("/sigma"),
                   0.07);
  // damBreak's y is up
  setup.values.set(ScopePath::moduleOption(name, QStringLiteral("gravity"), QStringLiteral("g")), QJsonArray{0, -9.81, 0});
  setup.values.set(ScopePath::moduleOption(name, QStringLiteral("turbulence"), QStringLiteral("model")), QStringLiteral("laminar"));
  region.collections.insert(QStringLiteral("initialization"), {QStringLiteral("damFill")});
  const QString item = ScopePath::item(name, QStringLiteral("initialization"), QStringLiteral("damFill"));
  setup.values.set(item + QStringLiteral("/selector"),
                   QJsonObject{{QStringLiteral("type"), QStringLiteral("box")},
                               {QStringLiteral("min"), QJsonArray{0, 0, -1}},
                               {QStringLiteral("max"), QJsonArray{0.1461, 0.292, 1}}});
  setup.values.set(item + QStringLiteral("/values/alpha.water"), 1);
  setup.values.set(QStringLiteral("case/time/endTime"), 1);
  return setup;
}

// icoFoam/cavity's lid-driven cavity: a closed box whose lid moves at 1 m/s, ν 0.01, and
// the tutorial's time step, five steps of it
inline CaseSetup cavity() {
  CaseSetup setup;
  RegionScope &region = setup.tree.regions.first();
  const QString name = region.name;
  region.patches = {QStringLiteral("movingWall"), QStringLiteral("fixedWalls"), QStringLiteral("frontAndBack")};
  setRole(setup, name, QStringLiteral("movingWall"), QStringLiteral("wall"));
  setRole(setup, name, QStringLiteral("fixedWalls"), QStringLiteral("wall"));
  setRole(setup, name, QStringLiteral("frontAndBack"), QStringLiteral("empty"));
  const QString lid = ScopePath::patch(name, QStringLiteral("movingWall"));
  setup.values.set(lid + QStringLiteral("/U/type"), QStringLiteral("fixedValue"));
  setup.values.set(lid + QStringLiteral("/U/value"), QJsonArray{1, 0, 0});
  setup.materials.append({QStringLiteral("Fluid"), QStringLiteral("incompressibleFluid"),
                          QJsonObject{{QStringLiteral("nu"), 0.01}, {QStringLiteral("rho"), 1}}});
  setup.values.set(ScopePath::region(name) + QStringLiteral("/material"), QStringLiteral("Fluid"));
  setup.values.set(ScopePath::moduleOption(name, QStringLiteral("turbulence"), QStringLiteral("model")), QStringLiteral("laminar"));
  setup.values.set(QStringLiteral("case/time/deltaT"), 0.005);
  setup.values.set(QStringLiteral("case/time/endTime"), 0.025);
  setup.values.set(QStringLiteral("case/time/writeInterval"), 0.025);
  return setup;
}

// buoyantCavity's closed box of air (both forks' tutorial): a hot and a cold side wall,
// the others adiabatic, y up, and the tutorial's temperatures
inline CaseSetup buoyantCavity(const QString &turbulence = QStringLiteral("kOmegaSST")) {
  CaseSetup setup;
  RegionScope &region = setup.tree.regions.first();
  const QString name = region.name;
  region.patches = {QStringLiteral("frontAndBack"), QStringLiteral("topAndBottom"), QStringLiteral("hot"), QStringLiteral("cold")};
  for (const QString &patch : region.patches)
    setRole(setup, name, patch, QStringLiteral("wall"));
  setup.values.set(ScopePath::patch(name, QStringLiteral("hot")) + QStringLiteral("/T/type"), QStringLiteral("fixedValue"));
  setup.values.set(ScopePath::patch(name, QStringLiteral("hot")) + QStringLiteral("/T/value"), 307.75);
  setup.values.set(ScopePath::patch(name, QStringLiteral("cold")) + QStringLiteral("/T/type"), QStringLiteral("fixedValue"));
  setup.values.set(ScopePath::patch(name, QStringLiteral("cold")) + QStringLiteral("/T/value"), 288.15);
  setup.values.set(ScopePath::region(name) + QStringLiteral("/initialFields/T"), 293);
  setup.values.set(ScopePath::region(name) + QStringLiteral("/material"), QStringLiteral("Air"));
  setup.values.set(ScopePath::moduleOption(name, QStringLiteral("gravity"), QStringLiteral("g")), QJsonArray{0, -9.81, 0});
  setup.values.set(ScopePath::moduleOption(name, QStringLiteral("turbulence"), QStringLiteral("model")), turbulence);
  return setup;
}

// hotRoom's room (both forks' tutorial), heated from the floor and cooled at the ceiling
// rather than by its heater box, with a short run of the transient solver
inline CaseSetup hotRoom(const QString &turbulence = QStringLiteral("kEpsilon")) {
  CaseSetup setup;
  RegionScope &region = setup.tree.regions.first();
  const QString name = region.name;
  region.patches = {QStringLiteral("floor"), QStringLiteral("ceiling"), QStringLiteral("fixedWalls")};
  for (const QString &patch : region.patches)
    setRole(setup, name, patch, QStringLiteral("wall"));
  setup.values.set(ScopePath::patch(name, QStringLiteral("floor")) + QStringLiteral("/T/type"), QStringLiteral("fixedValue"));
  setup.values.set(ScopePath::patch(name, QStringLiteral("floor")) + QStringLiteral("/T/value"), 310);
  setup.values.set(ScopePath::patch(name, QStringLiteral("ceiling")) + QStringLiteral("/T/type"), QStringLiteral("fixedValue"));
  setup.values.set(ScopePath::patch(name, QStringLiteral("ceiling")) + QStringLiteral("/T/value"), 300);
  setup.values.set(ScopePath::region(name) + QStringLiteral("/material"), QStringLiteral("Air"));
  setup.values.set(ScopePath::moduleOption(name, QStringLiteral("gravity"), QStringLiteral("g")), QJsonArray{0, -9.81, 0});
  setup.values.set(ScopePath::moduleOption(name, QStringLiteral("turbulence"), QStringLiteral("model")), turbulence);
  setup.values.set(QStringLiteral("case/time/deltaT"), 1);
  setup.values.set(QStringLiteral("case/time/endTime"), 4);
  setup.values.set(QStringLiteral("case/time/writeInterval"), 4);
  return setup;
}

// A fluid and a solid region, as splitMeshRegions would name their shared patches
inline CaseSetup heatedPipe() {
  CaseSetup setup;
  setup.tree.regions = {
      RegionScope{QStringLiteral("fluid"), QStringLiteral("fluid"),
                  {QStringLiteral("inlet"), QStringLiteral("outlet"), QStringLiteral("fluid_to_solid")}, {}},
      RegionScope{QStringLiteral("solid"), QStringLiteral("solid"), {QStringLiteral("outerWall"), QStringLiteral("solid_to_fluid")}, {}}};
  setRole(setup, QStringLiteral("fluid"), QStringLiteral("inlet"), QStringLiteral("inlet"));
  setRole(setup, QStringLiteral("fluid"), QStringLiteral("outlet"), QStringLiteral("outlet"));
  setRole(setup, QStringLiteral("solid"), QStringLiteral("outerWall"), QStringLiteral("wall"));
  setup.values.set(QStringLiteral("regions/fluid/material"), QStringLiteral("Air"));
  setup.values.set(QStringLiteral("regions/solid/material"), QStringLiteral("Steel"));
  return setup;
}

inline const DictNode *node(const DictBuilder &builder, const QString &file, const QStringList &keys) {
  const DictFile *found = builder.find(file);
  const DictNode *current = found ? &found->root : nullptr;
  for (const QString &key : keys)
    current = current ? current->child(key) : nullptr;
  return current;
}

inline QString entry(const DictBuilder &builder, const QString &file, const QStringList &keys, const QString &key) {
  const DictNode *found = node(builder, file, keys);
  return found ? found->value(key) : QString();
}

inline QStringList sorted(QStringList list) {
  list.sort();
  return list;
}

} // namespace cases
