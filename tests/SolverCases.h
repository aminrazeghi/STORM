#pragma once

// Cases the solver tests share, shaped like OpenFOAM's tutorials, and helpers to look
// into what a solver generates.

#include "cfdengine/solvers/DictBuilder.h"
#include "cfdengine/solvers/ForkAdapter.h"
#include "cfdengine/solvers/scope/CaseSetup.h"
#include "cfdengine/solvers/scope/ScopePath.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

#include <array>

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

// damBreak4phase's tank (both forks' tutorial): water, oil, mercury, and air, each phase's
// fraction set by setFields boxes as the tutorial's setFieldsDict, and air flowing back in
// at the atmosphere
inline CaseSetup damBreak4phase() {
  CaseSetup setup = damBreak();
  RegionScope &region = setup.tree.regions.first();
  const QString name = region.name;
  const QStringList phases = {QStringLiteral("water"), QStringLiteral("oil"), QStringLiteral("mercury"), QStringLiteral("air")};
  region.collections.insert(QStringLiteral("phases"), phases);
  setup.materials.append({QStringLiteral("Oil"), QStringLiteral("incompressibleFluid"),
                          QJsonObject{{QStringLiteral("nu"), 1e-06}, {QStringLiteral("rho"), 500}}});
  setup.materials.append({QStringLiteral("Mercury"), QStringLiteral("incompressibleFluid"),
                          QJsonObject{{QStringLiteral("nu"), 1.125e-07}, {QStringLiteral("rho"), 13529}}});
  const QStringList materials = {QStringLiteral("Water"), QStringLiteral("Oil"), QStringLiteral("Mercury"), QStringLiteral("Air")};
  for (int i = 0; i < phases.size(); ++i)
    setup.values.set(ScopePath::item(name, QStringLiteral("phases"), phases[i]) + QStringLiteral("/material"), materials[i]);
  setup.values.set(ScopePath::region(name) + QStringLiteral("/initialFields/alpha.air"), 1);
  setup.values.set(ScopePath::patch(name, QStringLiteral("atmosphere")) + QStringLiteral("/alpha.air/inletValue"), 1);
  // The tutorial's three boxes, each giving every fraction
  setup.values.removeWithin(ScopePath::item(name, QStringLiteral("initialization"), QStringLiteral("damFill")));
  const struct {
    const char *item;
    const char *phase;
    QJsonArray min, max;
  } boxes[] = {{"waterColumn", "water", {0, 0, -1}, {0.1461, 0.292, 1}},
               {"oilColumn", "oil", {0.1461, 0, -1}, {0.2922, 0.292, 1}},
               {"mercuryPool", "mercury", {0, 0, -1}, {0.1461, 0.1, 1}}};
  QStringList items;
  for (const auto &box : boxes) {
    items << QLatin1String(box.item);
    const QString item = ScopePath::item(name, QStringLiteral("initialization"), QLatin1String(box.item));
    setup.values.set(item + QStringLiteral("/selector"),
                     QJsonObject{{QStringLiteral("type"), QStringLiteral("box")}, {QStringLiteral("min"), box.min}, {QStringLiteral("max"), box.max}});
    for (const QString &phase : phases)
      setup.values.set(item + QStringLiteral("/values/alpha.") + phase, phase == QLatin1String(box.phase) ? 1 : 0);
  }
  region.collections.insert(QStringLiteral("initialization"), items);
  return setup;
}

// A welcome screen example's setup, as its project file has it
inline CaseSetup example(const QString &id) {
  QFile file(QStringLiteral(STORM_EXAMPLES_DIR "/") + id + QStringLiteral("/project.json"));
  if (!file.open(QIODevice::ReadOnly))
    return {};
  return CaseSetup::fromJson(QJsonDocument::fromJson(file.readAll()).object().value("physics").toObject());
}

// A welcome screen example's solver, as its project file has it
inline QString exampleSolver(const QString &id) {
  QFile file(QStringLiteral(STORM_EXAMPLES_DIR "/") + id + QStringLiteral("/project.json"));
  if (!file.open(QIODevice::ReadOnly))
    return {};
  return QJsonDocument::fromJson(file.readAll()).object().value("solver").toString();
}

// A closed box as an ASCII STL, its faces outward
inline bool writeBoxStl(const QString &path, const std::array<double, 3> &low, const std::array<double, 3> &high) {
  const auto corner = [&](int i) { return std::array<double, 3>{i & 1 ? high[0] : low[0], i & 2 ? high[1] : low[1], i & 4 ? high[2] : low[2]}; };
  // Each face as two triangles, counter-clockwise seen from outside
  const int faces[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
  QByteArray text = "solid box\n";
  const auto vertex = [&](int i) {
    const auto p = corner(i);
    text += QStringLiteral("      vertex %1 %2 %3\n").arg(p[0]).arg(p[1]).arg(p[2]).toUtf8();
  };
  for (const auto &face : faces) {
    for (const auto &triangle : {std::array<int, 3>{face[0], face[1], face[2]}, std::array<int, 3>{face[0], face[2], face[3]}}) {
      text += "  facet normal 0 0 0\n    outer loop\n";
      for (const int i : triangle)
        vertex(i);
      text += "    endloop\n  endfacet\n";
    }
  }
  text += "endsolid box\n";
  QFile file(path);
  return file.open(QIODevice::WriteOnly) && file.write(text) == text.size();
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

// A power-law fluid through a pipe of radius 10 mm at a mean speed of 10 mm/s, on the
// 5° wedge of tests/benchmarks/powerLawPipe: K 1 Pa sⁿ, n 0.5, ρ 1000 (Re about 0.45),
// laminar and steady, run until converged and written in ASCII for its profile to be read
constexpr double kPipeRadius = 0.01;
constexpr double kPipeSpeed = 0.01;
constexpr double kPipeK = 1;
constexpr double kPipeN = 0.5;
constexpr double kPipeRho = 1000;

inline CaseSetup powerLawPipe(const QString &model = QStringLiteral("powerLaw")) {
  CaseSetup setup;
  RegionScope &region = setup.tree.regions.first();
  const QString name = region.name;
  region.patches = {QStringLiteral("inlet"), QStringLiteral("outlet"), QStringLiteral("wall"), QStringLiteral("front"),
                    QStringLiteral("back"), QStringLiteral("axis")};
  setRole(setup, name, QStringLiteral("inlet"), QStringLiteral("inlet"));
  setRole(setup, name, QStringLiteral("outlet"), QStringLiteral("outlet"));
  setRole(setup, name, QStringLiteral("wall"), QStringLiteral("wall"));
  setRole(setup, name, QStringLiteral("front"), QStringLiteral("wedge"));
  setRole(setup, name, QStringLiteral("back"), QStringLiteral("wedge"));
  setRole(setup, name, QStringLiteral("axis"), QStringLiteral("empty"));
  const QString inlet = ScopePath::patch(name, QStringLiteral("inlet"));
  setup.values.set(inlet + QStringLiteral("/U/type"), QStringLiteral("fixedValue"));
  setup.values.set(inlet + QStringLiteral("/U/value"), QJsonArray{kPipeSpeed, 0, 0});
  // Bounds far outside the shear rates of the flow but at the axis
  setup.materials.append({QStringLiteral("Melt"), QStringLiteral("incompressibleFluid"),
                          QJsonObject{{QStringLiteral("nu"), 1e-3},
                                      {QStringLiteral("rho"), kPipeRho},
                                      {QStringLiteral("K"), kPipeK},
                                      {QStringLiteral("n"), kPipeN},
                                      {QStringLiteral("etaMin"), 1e-3},
                                      {QStringLiteral("etaMax"), 1e3},
                                      {QStringLiteral("eta0"), 100},
                                      {QStringLiteral("etaInf"), 0},
                                      {QStringLiteral("lambda"), 100}}});
  setup.values.set(ScopePath::region(name) + QStringLiteral("/material"), QStringLiteral("Melt"));
  setup.values.set(ScopePath::moduleOption(name, QStringLiteral("turbulence"), QStringLiteral("model")), QStringLiteral("laminar"));
  setup.values.set(ScopePath::moduleOption(name, QStringLiteral("rheology"), QStringLiteral("model")), model);
  const QString residuals = ScopePath::region(name) + QStringLiteral("/numerics/fvSolution/SIMPLE/residualControl/");
  setup.values.set(residuals + QStringLiteral("p"), 1e-7);
  setup.values.set(residuals + QStringLiteral("U"), 1e-8);
  setup.values.set(QStringLiteral("case/time/endTime"), 4000);
  setup.values.set(QStringLiteral("case/time/writeInterval"), 4000);
  setup.values.set(QStringLiteral("case/write/writeFormat"), QStringLiteral("ascii"));
  setup.values.set(QStringLiteral("case/write/writePrecision"), 10);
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
