#include "FakeFoamInstall.h"
#include "SolverCases.h"

#include "cfdengine/CaseWriter.h"
#include "cfdengine/DictRenderer.h"
#include "cfdengine/FoamJobRunner.h"
#include "cfdengine/MonitorFiles.h"
#include "cfdengine/solvers/BlueprintInterpreter.h"
#include "cfdengine/solvers/SolverRegistry.h"
#include "cfdengine/solvers/catalog/Catalog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <gtest/gtest.h>

using namespace cases;

namespace {

// Trimmed copies of what pitzDaily's run wrote with each candidate function object, on
// v2606 and Foundation 12
QString fixture(const QString &path) { return QStringLiteral(STORM_TEST_MONITORS_DIR "/") + path; }

MonitorFiles::Series readFixture(const QString &fork, const QString &dir) {
  MonitorFiles::Reader reader;
  return reader.read(fixture(fork), {dir});
}

const MonitorFiles::Curve &curve(const MonitorFiles::Series &series, const QString &name) {
  static const MonitorFiles::Curve kNone;
  const MonitorFiles::Curve *found = series.curve(name);
  if (!found) {
    QStringList names;
    for (const MonitorFiles::Curve &each : series.curves)
      names << each.name;
    ADD_FAILURE() << "no curve " << name.toStdString() << " in " << names.join(QStringLiteral(", ")).toStdString();
    return kNone;
  }
  return *found;
}

void write(const QString &path, const QByteArray &text) {
  QDir().mkpath(QFileInfo(path).absolutePath());
  QFile file(path);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  file.write(text);
}

QString rendered(const DictBuilder &builder, const QString &path) {
  const DictFile *file = builder.find(path);
  return file ? QString::fromUtf8(renderFoamDictionary(*file)).simplified() : QString();
}

// pitzDaily with a monitor of every kind that applies to simpleFoam
CaseSetup withEveryMonitor() {
  CaseSetup setup = pitzDaily("kEpsilon");
  RegionScope &region = setup.tree.regions.first();
  const auto add = [&](const QString &addon, const QString &item, const QJsonObject &values = {}) {
    region.collections["addons." + addon] << item;
    for (auto it = values.begin(); it != values.end(); ++it)
      setup.values.set(QStringLiteral("regions/fluid/addons.%1/%2/%3").arg(addon, item, it.key()), it.value());
  };
  add("probes", "points", {{"points", QJsonArray{QJsonArray{0.1, 0, 0}}}});
  add("patchProbes", "outletProbe", {{"patch", "outlet"}, {"points", QJsonArray{QJsonArray{0.29, 0, 0}}}});
  add("forces", "wallForces", {{"patches", QJsonArray{"lowerWall"}}});
  add("forceCoeffs", "wallCoeffs", {{"patches", QJsonArray{"lowerWall"}}, {"magUInf", 10}, {"liftDir", QJsonArray{0, 1, 0}},
                                     {"pitchAxis", QJsonArray{0, 0, 1}}});
  add("volumeFlowRate", "outletFlow", {{"patch", "outlet"}});
  add("massFlowRate", "outletMass", {{"patch", "outlet"}, {"rhoInf", 1.2}});
  add("patchValue", "outletPressure", {{"patch", "outlet"}, {"field", "U"}, {"operation", "areaAverage"}});
  add("uniformity", "outletUniformity", {{"patch", "outlet"}, {"field", "U"}, {"weighting", "weightedUniformity"}});
  add("fieldMinMax", "velocityRange", {{"field", "U"}});
  add("volumeValue", "meanPressure", {{"field", "p"}});
  add("continuityError", "continuityError");
  add("wallShearStress", "shear", {{"patches", QJsonArray{"lowerWall", "upperWall"}}});
  add("yPlus", "yPlus");
  add("timeAverage", "means", {{"fields", QJsonArray{"U", "p"}}});
  add("monitorAverage", "meanUniformity", {{"monitor", "outletUniformity"}});
  return setup;
}

CaseSetup shortRun(CaseSetup setup, double end) {
  setup.values.set("case/time/endTime", end);
  setup.values.set("case/time/writeInterval", end);
  return setup;
}

CaseSetup damBreakWithCourant() {
  CaseSetup setup = damBreak();
  RegionScope &region = setup.tree.regions.first();
  region.collections["addons.courant"] = {"courant"};
  // Volume of fluid's own: the water's height over two points of the floor (y is up in
  // damBreak), the floor's force with the mixture's density, and the interface's Courant
  // number from the log
  region.collections["addons.interfaceHeight"] = {"gauges"};
  setup.values.set("regions/fluid/addons.interfaceHeight/gauges/points",
                   QJsonArray{QJsonArray{0.1, 0.001, 0.0073}, QJsonArray{0.4, 0.001, 0.0073}});
  region.collections["addons.forcesMixture"] = {"floorForce"};
  setup.values.set("regions/fluid/addons.forcesMixture/floorForce/patches", QJsonArray{"lowerWall"});
  region.collections["addons.interfaceCourant"] = {"interfaceCo"};
  return shortRun(setup, 0.005);
}

} // namespace

// ── Reading what the function objects wrote ──

TEST(MonitorFilesTest, ATokenIsAWordOrAParenthesisedGroup) {
  EXPECT_EQ(MonitorFiles::tokens("1\tareaAverage(U)\t(7.49 -4.4e-04 0)"),
            (QStringList{"1", "areaAverage(U)", "(7.49 -4.4e-04 0)"}));
  EXPECT_EQ(MonitorFiles::tokens("0  ((0 0 0) (0 8e-08 0)) ((1 2 3) (4 5 6))"),
            (QStringList{"0", "((0 0 0) (0 8e-08 0))", "((1 2 3) (4 5 6))"}));
  EXPECT_EQ(MonitorFiles::tokens(" Time        forces(pressure viscous)\tmoments(pressure viscous)"),
            (QStringList{"Time", "forces(pressure viscous)", "moments(pressure viscous)"}));
}

TEST(MonitorFilesTest, ScalarsAndVectorsOfAPatchValueOnBothForks) {
  for (const QString fork : {"v2606", "foundation12"}) {
    const MonitorFiles::Series series = readFixture(fork, "avg1");
    // Five steps on v2606; Foundation writes time 0 too
    EXPECT_EQ(curve(series, "areaAverage(p)").points.size(), fork == "v2606" ? 5 : 8);
    // A vector is its magnitude, with its components hidden
    const MonitorFiles::Curve &magnitude = curve(series, "areaAverage(U) magnitude");
    EXPECT_FALSE(magnitude.secondary);
    EXPECT_TRUE(curve(series, "areaAverage(U) x").secondary);
    const QPointF first = fork == "v2606" ? magnitude.points.first() : magnitude.points.at(1);
    EXPECT_DOUBLE_EQ(first.x(), 1);
    EXPECT_NEAR(first.y(), 7.490758, 1e-5);
  }
  EXPECT_NEAR(curve(readFixture("v2606", "flow1"), "sum(phi)").points.first().y(), 2.566112e-04, 1e-10);
  EXPECT_NEAR(curve(readFixture("v2606", "uni1"), "uniformity(U)").points.first().y(), 0.882128, 1e-6);
  EXPECT_NEAR(curve(readFixture("v2606", "wuni1"), "weightedUniformity(U)").points.first().y(), 0.7405395, 1e-6);
  EXPECT_NEAR(curve(readFixture("v2606", "vol1"), "volAverage(p)").points.first().y(), 288.8548, 1e-3);
}

TEST(MonitorFilesTest, ForcesAreNamedByTheirFileOrTheirGroups) {
  // ESI: force.dat and moment.dat, a scalar column each
  const MonitorFiles::Series esi = readFixture("v2606", "forces1");
  EXPECT_NEAR(curve(esi, "force total_x").points.first().y(), -1.427476e-02, 1e-9);
  EXPECT_NEAR(curve(esi, "moment total_z").points.first().y(), -9.269799e-03, 1e-9);
  // Foundation: ((pressure) (viscous)) in one column
  const MonitorFiles::Series foundation = readFixture("foundation12", "forces1");
  EXPECT_NEAR(curve(foundation, "forces pressure y").points.at(1).y(), -1.071038e-01, 1e-9);
  EXPECT_NEAR(curve(foundation, "moments viscous z").points.at(1).y(), 1.515024e-06, 1e-12);
  EXPECT_FALSE(curve(foundation, "forces pressure magnitude").secondary);
  // Coefficients
  EXPECT_NEAR(curve(readFixture("v2606", "coeffs1"), "Cd").points.first().y(), -2.379127e-04, 1e-10);
  EXPECT_NEAR(curve(readFixture("foundation12", "coeffs1"), "Cl").points.at(1).y(), -1.785188e-03, 1e-9);
}

TEST(MonitorFilesTest, RowsOfAPatchOrFieldAreLabelledAndLocationsKept) {
  // fieldMinMax: a row per field, each with where its minimum and maximum are
  const MonitorFiles::Series minMax = readFixture("v2606", "minmax1");
  EXPECT_NEAR(curve(minMax, "mag(U) max").points.first().y(), 16.35071, 1e-4);
  EXPECT_NEAR(curve(minMax, "p max").points.first().y(), 746.5363, 1e-3);
  EXPECT_FALSE(curve(minMax, "p max").location.isEmpty());
  EXPECT_EQ(minMax.indexOf("p location(max) magnitude"), -1);
  // Foundation's volFieldValue with writeLocation: the cell number is left out
  const MonitorFiles::Series foundation = readFixture("foundation12", "volmaxU");
  EXPECT_NEAR(curve(foundation, "maxMag(U)").points.at(1).y(), 16.35071, 1e-4);
  // Where the latest maximum is
  EXPECT_EQ(MonitorFiles::tokens(curve(foundation, "maxMag(U)").location.mid(1).chopped(1)).size(), 3);
  EXPECT_EQ(foundation.indexOf("cell"), -1);
  // yPlus and wallShearStress: a row per wall
  const MonitorFiles::Series yPlus = readFixture("v2606", "yp1");
  EXPECT_NEAR(curve(yPlus, "lowerWall average").points.first().y(), 17.20842, 1e-4);
  EXPECT_NEAR(curve(yPlus, "upperWall max").points.first().y(), 13.58106, 1e-4);
  EXPECT_FALSE(curve(readFixture("foundation12", "wss1"), "lowerWall max magnitude").points.isEmpty());
  // continuityError's "# Time # Local # Global # Cumulative"
  const MonitorFiles::Series continuity = readFixture("v2606", "cont1");
  EXPECT_NEAR(curve(continuity, "Cumulative").points.at(1).y(), 0.2825403, 1e-6);
}

TEST(MonitorFilesTest, ProbesAreAFileForEachField) {
  for (const QString fork : {"v2606", "foundation12"}) {
    const MonitorFiles::Series series = readFixture(fork, "probes1");
    EXPECT_FALSE(curve(series, "p probe 1").points.isEmpty()) << fork.toStdString();
    EXPECT_FALSE(curve(series, "U probe 0 magnitude").points.isEmpty());
    EXPECT_TRUE(curve(series, "U probe 0 y").secondary);
  }
  // Foundation pads a vector's first component: "(            7.2637 0.00772683 0)"
  EXPECT_NEAR(curve(readFixture("foundation12", "patchProbes1"), "U probe 0 x").points.at(1).y(), 7.2637, 1e-6);
}

TEST(MonitorFilesTest, AContinuedRunReplacesWhatCameAfterItsStart) {
  QTemporaryDir dir;
  write(dir.filePath("postProcessing/flow/0/surfaceFieldValue.dat"), "# Time\tsum(phi)\n1\t1\n2\t2\n3\t3\n");
  write(dir.filePath("postProcessing/flow/2/surfaceFieldValue.dat"), "# Time\tsum(phi)\n3\t30\n4\t40\n");
  MonitorFiles::Reader reader;
  const MonitorFiles::Series series = reader.read(dir.path(), {"flow"});
  QVector<QPointF> expected = {{1, 1}, {2, 2}, {3, 30}, {4, 40}};
  EXPECT_EQ(curve(series, "sum(phi)").points, expected);
  // A file that grows is read again; others are not
  write(dir.filePath("postProcessing/flow/2/surfaceFieldValue.dat"), "# Time\tsum(phi)\n3\t30\n4\t40\n5\t50\n");
  EXPECT_EQ(curve(reader.read(dir.path(), {"flow"}), "sum(phi)").points.size(), 5);
  // Deleted results leave nothing
  QDir(dir.filePath("postProcessing")).removeRecursively();
  EXPECT_TRUE(reader.read(dir.path(), {"flow"}).isEmpty());
}

TEST(MonitorFilesTest, EachLocationsColumnsAreNamedApart) {
  // interfaceHeight's height.dat, the same on v2606 and 12: hB hL for each location
  const MonitorFiles::Series series = MonitorFiles::parse(
      "# Location 0  : (1.000000e-01 0.000000e+00 7.300000e-03)\n"
      "# Location 1  : (4.000000e-01 0.000000e+00 7.300000e-03)\n"
      "# hB          : Interface height above the boundary\n"
      "# hL          : Interface height above the location\n"
      "# Location    0                             1                             \n"
      "# Time        hB             hL             hB             hL             \n"
      "0.00119048\t2.904756e-01   2.904756e-01   0.000000e+00   0.000000e+00   \n"
      "0.00262605\t2.904584e-01   2.904584e-01   9.379753e-67   9.379753e-67   \n");
  ASSERT_EQ(series.curves.size(), 4);
  EXPECT_DOUBLE_EQ(curve(series, "hB 0").points.last().y(), 0.2904584);
  EXPECT_DOUBLE_EQ(curve(series, "hL 1").points.last().y(), 9.379753e-67);
  // Only the files asked for: not position.dat
  QTemporaryDir dir;
  write(dir.filePath("postProcessing/gauge/0/height.dat"), "# Location 0\n# Time hB hL\n1 0.3 0.2\n");
  write(dir.filePath("postProcessing/gauge/0/position.dat"), "# Location 0\n# Time p\n1 (0.1 0.3 0)\n");
  MonitorFiles::Reader reader;
  const MonitorFiles::Series height = reader.read(dir.path(), {"gauge"}, std::numeric_limits<double>::infinity(), {"height.dat"});
  QStringList names;
  for (const MonitorFiles::Curve &each : height.curves)
    names << each.name;
  EXPECT_EQ(names, (QStringList{"hB 0", "hL 0"}));
}

TEST(MonitorFilesTest, ALogsValuesBelongToTheNextTime) {
  // As interFoam prints them (v2606; 12's time has its unit), before the step's time
  const QRegularExpression pattern(R"(^Interface Courant Number mean: ([-+0-9.eE]+) max: ([-+0-9.eE]+))");
  const QByteArray first = "Time   : 11:23:41\n"
                           "Courant Number mean: 0 max: 0\n"
                           "Interface Courant Number mean: 0 max: 0\n"
                           "Time = 0.001\n"
                           "Interface Courant Number mean: 0.1 max: 0.5\n"
                           "Time = 0.002s\n"
                           "Interface Courant Number mean: 0.2 max: 0.6\n"
                           "Time = 0.003\n"
                           "Interface Courant Number mean: 0.9 max: 0.9\n";
  const MonitorFiles::Series series = MonitorFiles::parseLog(QString::fromUtf8(first), pattern, {"mean", "max"});
  const QVector<QPointF> max = {{0.001, 0}, {0.002, 0.5}, {0.003, 0.6}};
  EXPECT_EQ(curve(series, "max").points, max);
  // Continued from 0.002: the later run replaces what came after; a -postProcess run's
  // log, of the same program, without the lines, changes nothing
  QTemporaryDir dir;
  write(dir.filePath("logs/interFoam-20261211-100000.log"), first);
  write(dir.filePath("logs/interFoam-20261211-110000.log"), "Interface Courant Number mean: 0.3 max: 0.7\nTime = 0.003\n");
  write(dir.filePath("logs/interFoam-20261211-120000.log"), "Time = 0\nTime = 0.003\n");
  write(dir.filePath("logs/setFields-20261211-100000.log"), "Interface Courant Number mean: 5 max: 5\nTime = 9\n");
  MonitorFiles::Reader reader;
  const QVector<QPointF> continued = {{0.001, 0}, {0.002, 0.5}, {0.003, 0.7}};
  EXPECT_EQ(curve(reader.readLogs(dir.path(), "interFoam", pattern, {"mean", "max"}), "max").points, continued);
}

// ── Writing them ──

TEST(MonitorsTest, EveryMonitorIsAFunctionObjectInEachForksWords) {
  SolverRegistry registry;
  for (const auto &adapter : {esi(), foundation()}) {
    const bool onEsi = adapter->forkKey() == QLatin1String("esi");
    const auto solver = registry.createSolver("simpleFoam", *adapter);
    const EffectiveCase effective = solver->interpret(withEveryMonitor());
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(effective, builder);
    ASSERT_FALSE(hasErrors(issues)) << issues.first().message.toStdString();
    const auto get = [&](const QString &item, const QString &key) { return entry(builder, "system/controlDict", {"functions", item}, key); };
    EXPECT_EQ(get("outletProbe", onEsi ? "patches" : "patchName"), onEsi ? QStringLiteral("(outlet)") : QStringLiteral("outlet"));
    EXPECT_EQ(get("wallCoeffs", "type"), QStringLiteral("forceCoeffs"));
    EXPECT_EQ(get("wallCoeffs", "liftDir"), QStringLiteral("(0 1 0)"));
    EXPECT_EQ(get("outletFlow", "operation"), QStringLiteral("sum"));
    EXPECT_EQ(get("outletFlow", "fields"), QStringLiteral("(phi)"));
    EXPECT_EQ(get("outletMass", "scaleFactor"), QStringLiteral("1.2"));
    EXPECT_EQ(get("outletPressure", "name"), QStringLiteral("outlet"));
    EXPECT_EQ(get("meanPressure", onEsi ? "regionType" : "select"), QStringLiteral("all"));
    EXPECT_EQ(get("shear", "patches"), QStringLiteral("(lowerWall upperWall)"));
    EXPECT_EQ(get("yPlus", "type"), QStringLiteral("yPlus"));
    EXPECT_TRUE(rendered(builder, "system/controlDict").contains("fields ( U { base time; mean on; prime2Mean no; } p {"))
        << rendered(builder, "system/controlDict").toStdString();
    if (onEsi) {
      EXPECT_EQ(get("outletUniformity", "operation"), QStringLiteral("weightedUniformity"));
      EXPECT_EQ(get("velocityRange", "type"), QStringLiteral("fieldMinMax"));
      EXPECT_EQ(get("continuityError", "type"), QStringLiteral("continuityError"));
      // After the monitor it averages, as function objects run in their order
      EXPECT_EQ(get("meanUniformity", "fields"), QStringLiteral("(weightedUniformity(outlet,U))"));
      const QString control = rendered(builder, "system/controlDict");
      EXPECT_LT(control.indexOf("outletUniformity {"), control.indexOf("meanUniformity {"));
    } else {
      // Foundation has no uniformity, continuityError, or valueAverage: not written, and said
      for (const char *item : {"outletUniformity", "continuityError", "meanUniformity"}) {
        EXPECT_EQ(node(builder, "system/controlDict", {"functions", item}), nullptr) << item;
        EXPECT_TRUE(std::any_of(issues.cbegin(), issues.cend(), [&](const Issue &issue) {
          return issue.severity == Issue::Severity::Warning && issue.message.contains(item);
        })) << item;
      }
      // Its minimum and maximum of a vector are of the magnitude, with their locations
      EXPECT_EQ(get("velocityRange", "operation"), QStringLiteral("maxMag"));
      EXPECT_EQ(get("velocityRange_min", "operation"), QStringLiteral("minMag"));
      EXPECT_EQ(get("velocityRange", "writeLocation"), QStringLiteral("yes"));
    }
  }
}

TEST(MonitorsTest, VolumeOfFluidHasItsOwnMonitors) {
  SolverRegistry registry;
  for (const auto &adapter : {esi(), foundation()}) {
    const auto solver = registry.createSolver("interFoam", *adapter);
    const EffectiveCase effective = solver->interpret(damBreakWithCourant());
    DictBuilder builder;
    const QList<Issue> issues = solver->generate(effective, builder);
    ASSERT_FALSE(hasErrors(issues)) << issues.first().message.toStdString();
    const auto get = [&](const QString &item, const QString &key) { return entry(builder, "system/controlDict", {"functions", item}, key); };
    EXPECT_EQ(get("gauges", "type"), QStringLiteral("interfaceHeight"));
    // The first phase's fraction by default
    EXPECT_EQ(get("gauges", "alpha"), QStringLiteral("alpha.water"));
    EXPECT_EQ(get("gauges", "locations"), QStringLiteral("((0.1 0.001 0.0073) (0.4 0.001 0.0073))"));
    // The mixture's density field, not a constant
    EXPECT_EQ(get("floorForce", "rho"), QStringLiteral("rho"));
    EXPECT_EQ(get("floorForce", "rhoInf"), QString());
    // Read from the log: nothing written, and nothing to warn of
    EXPECT_EQ(node(builder, "system/controlDict", {"functions", "interfaceCo"}), nullptr);
    for (const Issue &issue : issues)
      EXPECT_FALSE(issue.message.contains("interfaceCo")) << issue.message.toStdString();
  }
  // Single-phase flow has the other forces monitor, scaled by a density
  // Held: the solver keeps a reference to its adapter
  const auto onEsi = esi();
  const auto solver = registry.createSolver("interFoam", *onEsi);
  EXPECT_FALSE(BlueprintInterpreter::addonUnavailableReason(registry.catalog(), registry.catalog().addon("forces"), *registry.definition("interFoam"),
                                                            solver->interpret(damBreak()).regions.first(), esi().get())
                   .isEmpty());
}

TEST(MonitorsTest, AProbesDefaultFieldsAreThoseTheCaseHas) {
  SolverRegistry registry;
  const auto adapter = esi();
  const auto solver = registry.createSolver("interFoam", *adapter);
  CaseSetup setup = damBreak();
  RegionScope &region = setup.tree.regions.first();
  region.collections["addons.probes"] = {"aboveBubble", "chosen"};
  setup.values.set("regions/fluid/addons.probes/aboveBubble/points", QJsonArray{QJsonArray{0.1, 0.1, 0.0073}});
  setup.values.set("regions/fluid/addons.probes/chosen/points", QJsonArray{QJsonArray{0.1, 0.1, 0.0073}});
  setup.values.set("regions/fluid/addons.probes/chosen/fields", QJsonArray{"p", "U"});
  const EffectiveCase effective = solver->interpret(setup);
  // The default p and U: interFoam has no p, so U alone, and no error
  const auto params = [&](const QString &item) {
    for (const EffectiveAddon &addon : effective.regions.first().addons) {
      if (addon.item == item)
        return addon.params;
    }
    return QJsonObject();
  };
  EXPECT_EQ(params("aboveBubble").value("fields").toArray(), (QJsonArray{"U"}));
  const auto errorAbout = [&](const QString &item) {
    return std::any_of(effective.issues.cbegin(), effective.issues.cend(), [&](const Issue &issue) {
      return issue.severity == Issue::Severity::Error && issue.target.contains("/" + item + "/");
    });
  };
  EXPECT_FALSE(errorAbout("aboveBubble"));
  // Chosen by the user: kept, and said to be wrong
  EXPECT_EQ(params("chosen").value("fields").toArray(), (QJsonArray{"p", "U"}));
  EXPECT_TRUE(errorAbout("chosen"));
}

TEST(MonitorsTest, AMonitorSaysWhyItCannotBeUsed) {
  SolverRegistry registry;
  const Catalog &catalog = registry.catalog();
  const auto held = esi();
  const auto reason = [&](const QString &solverId, const CaseSetup &setup, const QString &addon, const IForkAdapter *adapter) {
    // Held: the solver keeps a reference to its adapter
    const auto solver = registry.createSolver(solverId, *held);
    const EffectiveCase effective = solver->interpret(setup);
    return BlueprintInterpreter::addonUnavailableReason(catalog, catalog.addon(addon), *registry.definition(solverId),
                                                        effective.regions.first(), adapter);
  };
  const auto onEsi = esi();
  const auto onFoundation = foundation();
  // Courant's number only for a transient solver
  EXPECT_TRUE(reason("simpleFoam", pitzDaily(), "courant", onEsi.get()).contains("transient"));
  EXPECT_TRUE(reason("interFoam", damBreak(), "courant", onEsi.get()).isEmpty());
  // y+ by the model chosen, not only the solver
  EXPECT_TRUE(reason("simpleFoam", pitzDaily("kEpsilon"), "yPlus", onEsi.get()).isEmpty());
  EXPECT_EQ(reason("simpleFoam", pitzDaily("laminar"), "yPlus", onEsi.get()),
            QStringLiteral("only with RANS or LES turbulence; this case's is laminar."));
  // Heat only with energy
  EXPECT_TRUE(reason("simpleFoam", pitzDaily(), "wallHeatFlux", onEsi.get()).contains("energy"));
  // The uniformity index by what the OpenFOAM offers
  EXPECT_TRUE(reason("simpleFoam", pitzDaily(), "uniformity", onEsi.get()).isEmpty());
  EXPECT_EQ(reason("simpleFoam", pitzDaily(), "uniformity", onFoundation.get()),
            QStringLiteral("OpenFOAM 12's surfaceFieldValue has no uniformity operation."));
  EXPECT_TRUE(reason("simpleFoam", pitzDaily(), "uniformity", IForkAdapter::create(FoamEnvironment::Variant::Esi, QVersionNumber(2212)).get())
                  .contains("v2306"));
}

TEST(MonitorsTest, ItsInputsAreChecked) {
  SolverRegistry registry;
  const auto adapter = esi();
  const auto solver = registry.createSolver("simpleFoam", *adapter);
  CaseSetup setup = pitzDaily();
  RegionScope &region = setup.tree.regions.first();
  region.collections["addons.uniformity"] = {"noPatch"};
  region.collections["addons.patchValue"] = {"wrongField"};
  region.collections["addons.volumeFlowRate"] = {"gone"};
  region.collections["addons.forces"] = {"gone2"};
  region.collections["addons.probes"] = {"wrongField"};
  setup.values.set("regions/fluid/addons.patchValue/wrongField/patch", "outlet");
  setup.values.set("regions/fluid/addons.patchValue/wrongField/field", "T");
  setup.values.set("regions/fluid/addons.volumeFlowRate/gone/patch", "nowhere");
  setup.values.set("regions/fluid/addons.forces/gone2/patches", QJsonArray{"lowerWall"});
  const QList<Issue> issues = solver->interpret(setup).issues;
  const auto has = [&](const QString &text, const QString &target) {
    return std::any_of(issues.cbegin(), issues.cend(), [&](const Issue &issue) {
      return issue.severity == Issue::Severity::Error && issue.message.contains(text) && issue.target == target;
    });
  };
  EXPECT_TRUE(has("Uniformity index noPatch: choose its patch.", "regions/fluid/addons.uniformity/noPatch/patch"));
  EXPECT_TRUE(has("this case has no field T", "regions/fluid/addons.patchValue/wrongField/field"));
  EXPECT_TRUE(has("the mesh has no patch nowhere", "regions/fluid/addons.volumeFlowRate/gone/patch"));
  // Two function objects of one name
  EXPECT_TRUE(has("would be named wrongField", "regions/fluid/addons.probes/wrongField"));
}

namespace {

// Runs pitzDaily (and damBreak, for the Courant number) with every monitor, and reads
// back what each wrote
void runWithMonitors(const QString &bashrc, FoamEnvironment::Variant variant, const QString &solverId, CaseSetup setup,
                     const QString &tutorial) {
  FoamEnvironment environment(bashrc);
  ASSERT_TRUE(environment.found()) << environment.error().toStdString();
  ASSERT_EQ(environment.variant(), variant);
  const auto adapter = IForkAdapter::create(variant, environment.version());
  SolverRegistry registry;
  const auto solver = registry.createSolver(solverId, *adapter);
  const EffectiveCase effective = solver->interpret(setup);
  DictBuilder builder;
  const QList<Issue> issues = solver->generate(effective, builder);
  ASSERT_FALSE(hasErrors(issues)) << issues.first().message.toStdString();

  QTemporaryDir dir;
  QString error;
  ASSERT_TRUE(writeDictionaries(dir.path(), builder, &error)) << error.toStdString();
  const QString blockMeshDict = QDir(environment.root()).filePath("tutorials/" + tutorial + "/system/blockMeshDict");
  ASSERT_TRUE(QFile::copy(blockMeshDict, dir.filePath("system/blockMeshDict"))) << blockMeshDict.toStdString();
  FoamJobRunner runner;
  runner.setFoamBashrc(bashrc);
  QList<Command> steps = {{"blockMesh", {}, {}, false}};
  steps += solver->runSteps(effective);
  for (const Command &step : steps) {
    // STORM's own step: 0 from 0.orig, where setFields or potentialFoam rewrites it
    if (step.restoresInitialFields()) {
      ASSERT_TRUE(restoreInitialFields(dir.path(), &error)) << error.toStdString();
      continue;
    }
    ASSERT_TRUE(runner.run(step.program, step.arguments, dir.path()));
    ASSERT_TRUE(pumpUntil([&] { return !runner.isRunning(); }, 300000));
    ASSERT_EQ(runner.state(), FoamJobRunner::State::Completed)
        << step.program.toStdString() << ": " << readFile(runner.logFilePath()).right(3000).toStdString();
  }
  // Each monitor written wrote a series, or the fields it averages
  for (const EffectiveAddon &instance : effective.regions.first().addons) {
    const QJsonObject spec = registry.catalog().addon(instance.addon).value("monitor").toObject();
    if (spec.value("output").toString() != QLatin1String("series"))
      continue;
    MonitorFiles::Reader reader;
    QStringList files;
    for (const QJsonValue &file : spec.value("files").toArray())
      files << file.toString();
    const QJsonObject log = spec.value("log").toObject();
    QStringList curves;
    for (const QJsonValue &name : log.value("curves").toArray())
      curves << name.toString();
    const MonitorFiles::Series series =
        log.isEmpty() ? reader.read(dir.path(), MonitorFiles::directories(spec, instance.item), std::numeric_limits<double>::infinity(), files)
                      : reader.readLogs(dir.path(), adapter->solverCommand(*effective.solver).program,
                                        QRegularExpression(log.value("pattern").toString()), curves);
    EXPECT_FALSE(series.isEmpty()) << instance.item.toStdString() << " wrote nothing in "
                                   << QDir(dir.filePath("postProcessing")).entryList().join(' ').toStdString();
  }
  if (setup.tree.regions.first().collections.contains("addons.timeAverage"))
    EXPECT_TRUE(QFileInfo::exists(dir.filePath("5/UMean")));
  // The water's depth over the first gauge, the dam's own 0.292 m, falling as it breaks
  if (setup.tree.regions.first().collections.contains("addons.interfaceHeight")) {
    MonitorFiles::Reader reader;
    const MonitorFiles::Series height = reader.read(dir.path(), {"gauges"}, std::numeric_limits<double>::infinity(), {"height.dat"});
    ASSERT_FALSE(curve(height, "hB 0").points.isEmpty());
    EXPECT_NEAR(curve(height, "hB 0").points.first().y(), 0.292, 0.01);
    EXPECT_NEAR(curve(height, "hB 1").points.first().y(), 0, 0.001);
  }
}

} // namespace

// Set STORM_TEST_BASHRC to an installed ESI OpenFOAM's etc/bashrc to run this
TEST(MonitorsInstallTest, EveryMonitorRecordsOnEsi) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  runWithMonitors(bashrc, FoamEnvironment::Variant::Esi, "simpleFoam", shortRun(withEveryMonitor(), 5), "incompressible/simpleFoam/pitzDaily");
  runWithMonitors(bashrc, FoamEnvironment::Variant::Esi, "interFoam", damBreakWithCourant(), "multiphase/interFoam/laminar/damBreak/damBreak");
}

// Set STORM_TEST_FOUNDATION_BASHRC to an installed Foundation OpenFOAM (11 or later)'s
// etc/bashrc to run this
TEST(MonitorsInstallTest, EveryMonitorRecordsOnFoundation) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_FOUNDATION_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_FOUNDATION_BASHRC is not set";
  runWithMonitors(bashrc, FoamEnvironment::Variant::Foundation, "simpleFoam", shortRun(withEveryMonitor(), 5), "incompressibleFluid/pitzDailySteady");
  runWithMonitors(bashrc, FoamEnvironment::Variant::Foundation, "interFoam", damBreakWithCourant(), "incompressibleVoF/damBreakLaminar");
}

// ── What the graphs panel is given ──

#include "ProjectManager.h"
#include "cfdengine/MonitorView.h"
#include "cfdengine/PhysicsSetup.h"

class MonitorViewTest : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_TRUE(m_project.newProject(m_dir.path(), "pipe", ""));
    ASSERT_TRUE(m_physics.setSolver("simpleFoam"));
    m_physics.syncPatches({"inlet", "outlet", "walls"}, {{"inlet", "inlet"}, {"outlet", "outlet"}, {"walls", "wall"}});
  }
  void add(const QString &addon, const QString &item, const QVariantMap &values = {}) {
    ASSERT_TRUE(m_physics.addItem("regions/fluid/addons." + addon, item));
    for (auto it = values.cbegin(); it != values.cend(); ++it)
      ASSERT_TRUE(m_physics.setValueJson(QStringLiteral("regions/fluid/addons.%1/%2/%3").arg(addon, item, it.key()), it.value().toString()));
  }
  QString caseFile(const QString &path) const { return QDir(m_project.caseDirectory()).filePath(path); }

  QTemporaryDir m_dir;
  ProjectManager m_project;
  PhysicsSetup m_physics{&m_project};
  MonitorView m_view{&m_project, &m_physics, nullptr};
};

TEST_F(MonitorViewTest, EachMonitorHasItsStateUnitAndCurves) {
  add("uniformity", "outletUniformity", {{"patch", "\"outlet\""}});
  add("patchValue", "outletPressure", {{"patch", "\"outlet\""}, {"operation", "\"areaIntegrate\""}});
  add("probes", "probes1");
  add("uniformity", "noPatch");
  add("courant", "courant");
  add("slice", "midPlane");
  // In the order of what they watch, points, patches, then the rest, and as added
  EXPECT_EQ(m_view.names(), (QStringList{"probes1", "outletPressure", "outletUniformity", "noPatch", "midPlane", "courant"}));

  QVariantMap uniformity = m_view.monitor("outletUniformity");
  EXPECT_EQ(uniformity.value("label").toString(), QStringLiteral("Uniformity index"));
  EXPECT_EQ(uniformity.value("state").toString(), QStringLiteral("pending"));
  EXPECT_EQ(uniformity.value("explain").toString(),
            QStringLiteral("Uniformity index of U on outlet: 1 means the same value on every face, lower values a less even one."));
  // Kinematic pressure, integrated over the area
  EXPECT_EQ(m_view.monitor("outletPressure").value("unit").toString(), QStringLiteral("m²/s²·m²"));
  EXPECT_EQ(m_view.monitor("noPatch").value("state").toString(), QStringLiteral("invalid"));
  EXPECT_EQ(m_view.monitor("courant").value("state").toString(), QStringLiteral("unavailable"));
  EXPECT_TRUE(m_view.monitor("courant").value("message").toString().contains("transient"));
  EXPECT_EQ(m_view.monitor("midPlane").value("state").toString(), QStringLiteral("files"));

  // What the run wrote
  write(caseFile("postProcessing/outletUniformity/0/surfaceFieldValue.dat"),
        "# Region type : patch outlet\n# Time        \tuniformity(U)\n1\t0.88\n2\t0.92\n");
  write(caseFile("postProcessing/probes1/0/U"), "# Probe 0 (0 0 0)\n# Time        0\n1             (3 4 0)\n");
  m_view.refresh();
  uniformity = m_view.monitor("outletUniformity");
  EXPECT_EQ(uniformity.value("state").toString(), QStringLiteral("recorded"));
  const QVariantList curves = uniformity.value("curves").toList();
  ASSERT_EQ(curves.size(), 1);
  EXPECT_EQ(curves.first().toMap().value("name").toString(), QStringLiteral("uniformity(U)"));
  EXPECT_DOUBLE_EQ(curves.first().toMap().value("latest").toDouble(), 0.92);
  EXPECT_TRUE(curves.first().toMap().value("shown").toBool());
  // A probe's curves by their field, the components hidden
  QStringList shown;
  for (const QVariant &curve : m_view.monitor("probes1").value("curves").toList()) {
    if (curve.toMap().value("shown").toBool())
      shown << curve.toMap().value("name").toString() + " " + curve.toMap().value("unit").toString();
  }
  EXPECT_EQ(shown, QStringList{"U probe 0 magnitude m/s"});
  EXPECT_DOUBLE_EQ(m_view.series("probes1")->curve("U probe 0 magnitude")->points.first().y(), 5);
}

TEST_F(MonitorViewTest, WhatTheOpenFoamInUseLacksIsNotAvailable) {
  add("uniformity", "outletUniformity", {{"patch", "\"outlet\""}});
  const QString foundation = m_dir.filePath("OpenFOAM-12/etc/bashrc");
  write(foundation, "export WM_PROJECT=OpenFOAM\nexport WM_PROJECT_VERSION=12\n");
  m_physics.setInstallation(foundation);
  EXPECT_EQ(m_physics.openFoamRelease(), QStringLiteral("OpenFOAM 12"));
  EXPECT_EQ(m_view.monitor("outletUniformity").value("state").toString(), QStringLiteral("unavailable"));
  const QVariantMap addons = m_physics.regionView().value("addons").toMap();
  EXPECT_FALSE(addons.value("uniformity").toMap().value("available").toBool());
  EXPECT_EQ(addons.value("uniformity").toMap().value("dormant").toStringList(), QStringList{"outletUniformity"});
  EXPECT_TRUE(addons.value("patchValue").toMap().value("available").toBool());
  // Back on an ESI release
  const QString esi = m_dir.filePath("openfoam2606/etc/bashrc");
  write(esi, "export WM_PROJECT_VERSION=v2606\n");
  m_physics.setInstallation(esi);
  EXPECT_EQ(m_physics.openFoamRelease(), QStringLiteral("OpenFOAM v2606"));
  EXPECT_EQ(m_view.monitor("outletUniformity").value("state").toString(), QStringLiteral("pending"));
}

TEST_F(MonitorViewTest, APatchOrFieldSettingOffersTheCasesOwn) {
  add("patchValue", "outletPressure");
  const QVariantMap addons = m_physics.regionView().value("addons").toMap();
  const QVariantList instances = addons.value("patchValue").toMap().value("instances").toList();
  ASSERT_EQ(instances.size(), 1);
  QStringList patches;
  QStringList fields;
  for (const QVariant &param : instances.first().toMap().value("params").toList()) {
    const QVariantMap map = param.toMap();
    for (const QVariant &choice : map.value("choices").toList())
      (map.value("key") == "patch" ? patches : fields) << choice.toMap().value("value").toString();
  }
  EXPECT_EQ(patches, (QStringList{"inlet", "outlet", "walls"}));
  EXPECT_TRUE(fields.contains("p") && fields.contains("U")) << fields.join(' ').toStdString();
}
