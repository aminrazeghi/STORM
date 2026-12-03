#include "cfdengine/CaseModel.h"
#include "cfdengine/DictRenderer.h"
#include "cfdengine/MeshRegionReport.h"
#include "cfdengine/StlFile.h"

#include <QFile>
#include <QTemporaryDir>

#include <gtest/gtest.h>

namespace {

QString log(const QString &name) {
  QFile file(QStringLiteral(STORM_TEST_LOGS_DIR "/regions/") + name);
  return file.open(QIODevice::ReadOnly) ? QString::fromLocal8Bit(file.readAll()) : QString();
}

MeshRegion region(const QString &name, const QString &type) {
  MeshRegion made;
  made.name = name;
  made.type = type;
  made.hasLocation = true;
  return made;
}

// snappyMultiRegionHeater's five regions, as asked
QVector<MeshRegion> heaterRegions() {
  return {region("heater", "solid"), region("rightSolid", "solid"), region("leftSolid", "solid"), region("topAir", "fluid"),
          region("bottomAir", "fluid")};
}

BlockMeshSettings unitDomain() {
  BlockMeshSettings domain;
  domain.hasDomain = true;
  domain.min = {0, 0, 0};
  domain.max = {1, 1, 1};
  domain.cells = {10, 10, 10};
  return domain;
}

// An octahedron of half-width r around (x, y, z)
QByteArray octahedronAt(double r, double x, double y, double z) {
  const double corners[6][3] = {{x + r, y, z}, {x - r, y, z}, {x, y + r, z}, {x, y - r, z}, {x, y, z + r}, {x, y, z - r}};
  const int faces[8][3] = {{0, 2, 4}, {2, 1, 4}, {1, 3, 4}, {3, 0, 4}, {2, 0, 5}, {1, 2, 5}, {3, 1, 5}, {0, 3, 5}};
  QByteArray text = "solid part\n";
  for (const auto &face : faces) {
    text += " facet normal 0 0 0\n  outer loop\n";
    for (const int corner : face)
      text += QStringLiteral("   vertex %1 %2 %3\n").arg(corners[corner][0]).arg(corners[corner][1]).arg(corners[corner][2]).toLatin1();
    text += "  endloop\n endfacet\n";
  }
  return text + "endsolid part\n";
}

} // namespace

// v2606's snappyMultiRegionHeater, meshed and split: five regions, eight interfaces
// each with its two patches, every cell in a region, every part with a point
TEST(MeshRegionReportTest, TheHeatersRegionsAndInterfacesAreRead) {
  const MeshRegionReport report =
      MeshRegionReport::parse(log("heater-snappyHexMesh.log"), log("heater-splitMeshRegions.log"), heaterRegions(),
                              [](const QString &) { return true; });
  ASSERT_TRUE(report.complete);
  ASSERT_EQ(report.regions.size(), 5);
  EXPECT_EQ(report.regions[0].name, "bottomAir");
  EXPECT_EQ(report.regions[0].cells, 3952);
  EXPECT_EQ(report.regions[0].type, "fluid");
  EXPECT_EQ(report.regions[2].name, "heater");
  EXPECT_EQ(report.regions[2].cells, 640);
  EXPECT_EQ(report.totalCells, 9972); // checkMesh's count of the whole mesh
  EXPECT_EQ(report.unassignedCells, 0);
  EXPECT_EQ(report.parts, 5);
  EXPECT_EQ(report.reachedParts, 5);
  ASSERT_EQ(report.interfaces.size(), 8);
  EXPECT_EQ(report.interfaces[0].first, "bottomAir");
  EXPECT_EQ(report.interfaces[0].second, "rightSolid");
  EXPECT_EQ(report.interfaces[0].faces, 520);
  EXPECT_EQ(report.interfaces[0].patches, (QStringList{"bottomAir_to_rightSolid", "rightSolid_to_bottomAir"}));
  EXPECT_TRUE(report.issues.isEmpty());
  const QVariantMap map = report.toVariantMap();
  EXPECT_TRUE(map["ok"].toBool());
  // heater and topAir: a solid and a fluid
  const QVariantMap heaterTop = map["interfaces"].toList()[3].toMap();
  EXPECT_EQ(heaterTop["first"].toString(), "heater");
  EXPECT_EQ(heaterTop["kind"].toString(), "fluid-solid");
  EXPECT_EQ(map["interfaces"].toList()[4].toMap()["kind"].toString(), "solid-solid");
}

// A part whose point names no zone (none) stays, in no region: splitMeshRegions makes it
// domain4
TEST(MeshRegionReportTest, CellsInNoRegionAreCountedAndReported) {
  QVector<MeshRegion> asked = heaterRegions();
  asked.removeAt(3);
  const MeshRegionReport report = MeshRegionReport::parse(log("none-snappyHexMesh.log"), log("none-splitMeshRegions.log"), asked);
  ASSERT_EQ(report.regions.size(), 5);
  EXPECT_EQ(report.regions[4].name, "domain4");
  EXPECT_FALSE(report.regions[4].assigned);
  EXPECT_EQ(report.unassignedCells, 3300);
  EXPECT_EQ(report.totalCells, 9972);
  ASSERT_EQ(report.issues.size(), 1);
  EXPECT_EQ(report.issues[0].severity, "warning");
  EXPECT_TRUE(report.issues[0].message.contains("3300 cells are in no region (domain4)")) << report.issues[0].message.toStdString();
}

// A part without a point is removed by snappyHexMesh: four of five parts kept
TEST(MeshRegionReportTest, APartWithoutAPointIsReportedRemoved) {
  QVector<MeshRegion> asked = heaterRegions();
  asked.removeAt(3);
  const MeshRegionReport report = MeshRegionReport::parse(log("drop-snappyHexMesh.log"), log("drop-splitMeshRegions.log"), asked);
  EXPECT_EQ(report.parts, 5);
  EXPECT_EQ(report.reachedParts, 4);
  EXPECT_EQ(report.totalCells, 6672);
  EXPECT_EQ(report.regions.size(), 4);
  ASSERT_FALSE(report.issues.isEmpty());
  EXPECT_TRUE(report.issues.last().message.contains("1 of the 5 parts")) << report.issues.last().message.toStdString();
}

// Two points in one part: snappyHexMesh only warns, and one of the zones stays empty
TEST(MeshRegionReportTest, TwoPointsInOnePartAreAnError) {
  QVector<MeshRegion> asked = heaterRegions();
  asked << region("topAir2", "fluid");
  int parts = 0;
  const QMap<QString, int> zones = MeshRegionReport::pointParts(log("same-snappyHexMesh.log"), &parts);
  EXPECT_EQ(parts, 5);
  EXPECT_EQ(zones.value("topAir"), zones.value("topAir2"));
  const MeshRegionReport report = MeshRegionReport::parse(log("same-snappyHexMesh.log"), QString(), asked);
  ASSERT_EQ(report.sharedParts.size(), 1);
  EXPECT_EQ(report.sharedParts[0], (QStringList{"topAir", "topAir2"}));
  EXPECT_FALSE(report.toVariantMap()["ok"].toBool());
}

// A region asked for that has no mesh of its own is an error
TEST(MeshRegionReportTest, ARegionWithoutItsMeshIsReported) {
  const MeshRegionReport report = MeshRegionReport::parse(log("heater-snappyHexMesh.log"), log("heater-splitMeshRegions.log"),
                                                          heaterRegions(), [](const QString &name) { return name != "heater"; });
  EXPECT_EQ(report.missingRegions, QStringList{"heater"});
  EXPECT_FALSE(report.toVariantMap()["ok"].toBool());
}

// Regions are saved with the project, and the dictionary has a point per region
TEST(MeshRegionTest, RegionsAreSavedAndWrittenAsLocationsInMesh) {
  SnappySettings settings;
  settings.hasLocation = true;
  settings.location = {0.05, 0.05, 0.05};
  EXPECT_FALSE(settings.multiRegion());
  MeshRegion heater = region("heater", "solid");
  heater.location = {0.5, 0.5, 0.5};
  heater.geometry = "heater";
  settings.regions << heater;
  settings.defaultRegion = "air";

  const SnappySettings read = SnappySettings::fromJson(settings.toJson());
  ASSERT_EQ(read.regions.size(), 1);
  EXPECT_EQ(read.regions[0], heater);
  EXPECT_EQ(read.defaultRegion, "air");
  EXPECT_TRUE(read.defaultRegionKept);
  EXPECT_TRUE(read.validationError(unitDomain()).isEmpty()) << read.validationError(unitDomain()).toStdString();
  // One region has no entry at all
  EXPECT_FALSE(SnappySettings().toJson().contains("regions"));

  const QString dict = QString::fromUtf8(renderSnappyHexMeshDict(read, unitDomain(), {"heater"}));
  EXPECT_TRUE(dict.contains("locationsInMesh\n    (\n        ((0.05 0.05 0.05) air)\n        ((0.5 0.5 0.5) heater)\n    );"))
      << dict.toStdString();
  EXPECT_FALSE(dict.contains("locationInMesh "));
  EXPECT_TRUE(dict.contains("allowFreeStandingZoneFaces false;"));

  // The default left out: only the regions' points
  SnappySettings without = read;
  without.defaultRegionKept = false;
  EXPECT_FALSE(without.validationError(unitDomain()).isEmpty()); // one region is not several
  without.regions << region("block", "solid");
  without.regions.last().location = {0.8, 0.8, 0.8};
  EXPECT_TRUE(without.validationError(unitDomain()).isEmpty());
  EXPECT_FALSE(QString::fromUtf8(renderSnappyHexMeshDict(without, unitDomain(), {"heater"})).contains(") air)"));
}

TEST(MeshRegionTest, RegionsThatCannotBeMeshedAreRefused) {
  SnappySettings settings;
  settings.regions << region("heater", "solid");
  settings.regions[0].location = {0.5, 0.5, 0.5};
  const auto problem = [&settings] { return settings.validationError(unitDomain()); };
  EXPECT_TRUE(problem().isEmpty());
  settings.regions[0].name = "fluid";
  EXPECT_TRUE(problem().contains("Two regions are named fluid")) << problem().toStdString();
  settings.regions[0].name = "air_to_heater";
  EXPECT_TRUE(problem().contains("cannot name a region")) << problem().toStdString();
  settings.regions[0].name = "2nd";
  EXPECT_TRUE(problem().contains("cannot name a region"));
  settings.regions[0].name = "heater";
  settings.regions[0].type = "gas";
  EXPECT_TRUE(problem().contains("fluid or solid"));
  settings.regions[0].type = "solid";
  settings.regions[0].location = {1.5, 0.5, 0.5};
  EXPECT_TRUE(problem().contains("must be inside the domain")) << problem().toStdString();
  settings.regions[0].hasLocation = false;
  EXPECT_TRUE(problem().contains("has no point")) << problem().toStdString();
}

// A point well inside a closed surface, off its middle planes
TEST(MeshRegionTest, APointInsideAClosedStlIsFound) {
  QTemporaryDir dir;
  const QString path = dir.filePath("part.stl");
  QFile file(path);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  file.write(octahedronAt(0.4, 1, 2, 3));
  file.close();
  std::array<double, 3> point{};
  ASSERT_TRUE(stlInteriorPoint(path, point));
  EXPECT_TRUE(stlContains(path, point));
  // Near the middle, the farthest from the faces, and not on it
  EXPECT_LT(std::abs(point[0] - 1) + std::abs(point[1] - 2) + std::abs(point[2] - 3), 0.2);
  EXPECT_NE(point[0], 1.0);
  EXPECT_FALSE(stlInteriorPoint(dir.filePath("missing.stl"), point));
}

// A thin plate (10 × 10 × 0.2), which no point of a 7 × 7 × 7 grid over its box is in:
// the middle across it from one of its large faces is
TEST(MeshRegionTest, APointInsideAThinSolidIsFound) {
  QTemporaryDir dir;
  const QString path = dir.filePath("plate.stl");
  const double x = 10, y = 10, z = 0.2;
  const double v[8][3] = {{0, 0, 0}, {x, 0, 0}, {x, y, 0}, {0, y, 0}, {0, 0, z}, {x, 0, z}, {x, y, z}, {0, y, z}};
  const int quads[6][4] = {{0, 3, 2, 1}, {4, 5, 6, 7}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 4, 7, 3}, {1, 2, 6, 5}};
  QByteArray text = "solid plate\n";
  for (const auto &q : quads) {
    for (const auto &t : {std::array<int, 3>{q[0], q[1], q[2]}, std::array<int, 3>{q[0], q[2], q[3]}}) {
      text += " facet normal 0 0 0\n  outer loop\n";
      for (const int corner : t)
        text += QStringLiteral("   vertex %1 %2 %3\n").arg(v[corner][0]).arg(v[corner][1]).arg(v[corner][2]).toLatin1();
      text += "  endloop\n endfacet\n";
    }
  }
  QFile file(path);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  file.write(text + "endsolid plate\n");
  file.close();
  std::array<double, 3> point{};
  ASSERT_TRUE(stlInteriorPoint(path, point));
  EXPECT_TRUE(stlContains(path, point));
  // Halfway through its thickness
  EXPECT_NEAR(point[2], z / 2, 1e-6);
  // How thin it is: across its large faces, not its sides
  EXPECT_NEAR(stlThickness(path), z, 1e-9);
  EXPECT_EQ(stlThickness(dir.filePath("missing.stl")), 0);
}
