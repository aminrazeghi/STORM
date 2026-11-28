// PlaneSplit: an STL cut by a plane and closed by a cap; and a STEP file cut exactly
// (GeometryConverter::splitStep), where this build has OpenCASCADE
#include <gtest/gtest.h>

#include <QFile>
#include <QTemporaryDir>

#include "cfdengine/GeometryConverter.h"
#include "cfdengine/PlaneSplit.h"
#include "cfdengine/StlFile.h"

#ifdef STORM_HAS_OCCT
#include <BRepPrimAPI_MakeBox.hxx>
#include <BRepPrimAPI_MakeCylinder.hxx>
#include <STEPCAFControl_Writer.hxx>
#include <TDataStd_Name.hxx>
#include <TDocStd_Document.hxx>
#include <UnitsMethods_LengthUnit.hxx>
#include <XCAFApp_Application.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>
#include <gp_Ax2.hxx>
#endif

using namespace PlaneSplit;

namespace {

using Triangles = std::vector<Triangle>;

// The 12 triangles of a box, facing out (or in)
Triangles box(const Point &low, const Point &high, bool inward = false) {
  const auto corner = [&](int i) {
    return Point{i & 1 ? high[0] : low[0], i & 2 ? high[1] : low[1], i & 4 ? high[2] : low[2]};
  };
  // Each face's corners counter-clockwise seen from outside
  const int faces[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
  Triangles triangles;
  for (const auto &f : faces) {
    Triangle a{corner(f[0]), corner(f[1]), corner(f[2])};
    Triangle b{corner(f[0]), corner(f[2]), corner(f[3])};
    if (inward) {
      std::swap(a[1], a[2]);
      std::swap(b[1], b[2]);
    }
    triangles.push_back(a);
    triangles.push_back(b);
  }
  return triangles;
}

void writeStl(const QString &path, const std::vector<std::pair<QString, Triangles>> &solids) {
  QFile file(path);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  for (const auto &[name, triangles] : solids) {
    file.write("solid " + name.toUtf8() + "\n");
    for (const Triangle &t : triangles) {
      file.write("  facet normal 0 0 0\n    outer loop\n");
      for (const Point &p : t)
        file.write(QStringLiteral("      vertex %1 %2 %3\n").arg(p[0], 0, 'g', 17).arg(p[1], 0, 'g', 17).arg(p[2], 0, 'g', 17).toUtf8());
      file.write("    endloop\n  endfacet\n");
    }
    file.write("endsolid " + name.toUtf8() + "\n");
  }
}

// The volume a closed STL encloses, by the divergence theorem
double volume(const QString &path) {
  QFile file(path);
  EXPECT_TRUE(file.open(QIODevice::ReadOnly));
  std::vector<Point> corners;
  for (const QByteArray &line : file.readAll().split('\n')) {
    const QList<QByteArray> words = line.simplified().split(' ');
    if (words.size() == 4 && words[0] == "vertex")
      corners.push_back({words[1].toDouble(), words[2].toDouble(), words[3].toDouble()});
  }
  double sum = 0;
  for (size_t i = 0; i + 2 < corners.size(); i += 3) {
    const Point &a = corners[i], &b = corners[i + 1], &c = corners[i + 2];
    sum += a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) + a[2] * (b[0] * c[1] - b[1] * c[0]);
  }
  return sum / 6;
}

} // namespace

TEST(PlaneSplitTest, AClosedStlIsCutAndItsCutClosedByACap) {
  QTemporaryDir dir;
  const QString source = dir.filePath("cube.stl");
  // A unit cube in two solids: its x = 0 face apart
  Triangles all = box({0, 0, 0}, {1, 1, 1});
  Triangles inlet(all.begin() + 8, all.begin() + 10);
  Triangles walls(all.begin(), all.begin() + 8);
  walls.insert(walls.end(), all.begin() + 10, all.end());
  writeStl(source, {{"walls", walls}, {"inlet", inlet}});
  ASSERT_TRUE(stlClosure(source).closed());

  const QString target = dir.filePath("half.stl");
  const Result result = splitStl(source, target, Plane{{0, 0.5, 0}, {0, 1, 0}}, "symmetry");
  ASSERT_TRUE(result.error.isEmpty()) << result.error.toStdString();
  EXPECT_EQ(result.cap, QStringLiteral("symmetry"));
  EXPECT_EQ(result.parts, QStringList({"walls", "inlet", "symmetry"}));
  EXPECT_GE(result.capTriangles, 2);
  const StlClosure closure = stlClosure(target);
  EXPECT_TRUE(closure.closed()) << "open " << closure.openEdges << " misoriented " << closure.misorientedEdges;
  EXPECT_NEAR(volume(target), 0.5, 1e-12);
  std::array<double, 3> low{}, high{};
  ASSERT_TRUE(stlBounds(target, low, high));
  EXPECT_NEAR(low[1], 0.5, 1e-12);
  EXPECT_NEAR(high[1], 1, 1e-12);

  // Flipped, the other half
  const Result other = splitStl(source, target, Plane{{0, 0.5, 0}, {0, -1, 0}}, "symmetry");
  ASSERT_TRUE(other.error.isEmpty()) << other.error.toStdString();
  ASSERT_TRUE(stlBounds(target, low, high));
  EXPECT_NEAR(high[1], 0.5, 1e-12);
  EXPECT_TRUE(stlClosure(target).closed());
  // A cap's name already taken by a solid is made unique
  EXPECT_EQ(splitStl(source, target, Plane{{0, 0.5, 0}, {0, 1, 0}}, "walls").cap, QStringLiteral("walls_2"));
}

TEST(PlaneSplitTest, AHollowShapesCapHasItsHole) {
  QTemporaryDir dir;
  const QString source = dir.filePath("shell.stl");
  Triangles shell = box({0, 0, 0}, {4, 4, 4});
  const Triangles inner = box({1, 1, 1}, {3, 3, 3}, true);
  shell.insert(shell.end(), inner.begin(), inner.end());
  writeStl(source, {{"shell", shell}});
  ASSERT_TRUE(stlClosure(source).closed());
  const QString target = dir.filePath("half.stl");
  // A tilted plane through the middle, so the cut is no simple square
  const Result result = splitStl(source, target, Plane{{2, 2, 2}, {0.3, 0.2, 1}}, "symmetry");
  ASSERT_TRUE(result.error.isEmpty()) << result.error.toStdString();
  const StlClosure closure = stlClosure(target);
  EXPECT_TRUE(closure.closed()) << "open " << closure.openEdges << " misoriented " << closure.misorientedEdges
                                << " non-manifold " << closure.nonManifoldEdges;
  // Symmetric about the middle: half of 64 - 8
  EXPECT_NEAR(volume(target), 28, 1e-9);
}

TEST(PlaneSplitTest, VerticesOnThePlaneAreCutCleanly) {
  QTemporaryDir dir;
  const QString source = dir.filePath("octahedron.stl");
  const Point px{1, 0, 0}, nx{-1, 0, 0}, py{0, 1, 0}, ny{0, -1, 0}, pz{0, 0, 1}, nz{0, 0, -1};
  const Triangles octahedron{{px, py, pz}, {py, nx, pz}, {nx, ny, pz}, {ny, px, pz},
                             {py, px, nz}, {nx, py, nz}, {ny, nx, nz}, {px, ny, nz}};
  writeStl(source, {{"octahedron", octahedron}});
  ASSERT_TRUE(stlClosure(source).closed());
  const QString target = dir.filePath("half.stl");
  // Four vertices lie in z = 0, and no face does
  const Result result = splitStl(source, target, Plane{{0, 0, 0}, {0, 0, 1}}, "symmetry");
  ASSERT_TRUE(result.error.isEmpty()) << result.error.toStdString();
  EXPECT_EQ(result.capTriangles, 2);
  EXPECT_EQ(result.triangles, 6);
  EXPECT_TRUE(stlClosure(target).closed());
  EXPECT_NEAR(volume(target), 4.0 / 6, 1e-12);
}

TEST(PlaneSplitTest, APlaneThatCutsNothingIsRefused) {
  QTemporaryDir dir;
  const QString source = dir.filePath("cube.stl");
  writeStl(source, {{"cube", box({0, 0, 0}, {1, 1, 1})}});
  const QString target = dir.filePath("half.stl");
  EXPECT_FALSE(splitStl(source, target, Plane{{0, 0, -1}, {0, 0, 1}}, "symmetry").error.isEmpty());
  EXPECT_FALSE(splitStl(source, target, Plane{{0, 0, 2}, {0, 0, 1}}, "symmetry").error.isEmpty());
  EXPECT_FALSE(QFile::exists(target));
  EXPECT_TRUE(keeps(Plane{{0, 0, 0}, {0, 0, 1}}, {0, 0, 1}));
  const Point mirror = mirrored(Plane{{0, 0, 1}, {0, 0, 2}}, {3, 4, 0});
  EXPECT_DOUBLE_EQ(mirror[2], 2);
  EXPECT_DOUBLE_EQ(mirror[0], 3);
}

TEST(PlaneSplitTest, LoopsWithHolesAreTriangulatedOverTheirArea) {
  // A square with a square hole, and a separate triangle
  const std::vector<std::vector<std::array<double, 2>>> loops{
      {{0, 0}, {4, 0}, {4, 4}, {0, 4}}, {{1, 1}, {1, 3}, {3, 3}, {3, 1}}, {{10, 0}, {12, 0}, {10, 2}}};
  std::vector<std::array<double, 2>> points;
  for (const auto &loop : loops)
    points.insert(points.end(), loop.begin(), loop.end());
  const auto triangles = triangulateLoops(loops);
  double area = 0;
  for (const auto &t : triangles) {
    const auto &a = points[size_t(t[0])], &b = points[size_t(t[1])], &c = points[size_t(t[2])];
    const double twice = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
    EXPECT_GT(twice, 0);
    area += twice / 2;
  }
  EXPECT_NEAR(area, 16 - 4 + 2, 1e-12);
}

#ifdef STORM_HAS_OCCT
TEST(PlaneSplitTest, AStepFileIsCutExactlyWithItsCapAndAPointInside) {
  QTemporaryDir dir;
  const QString step = dir.filePath("assembly.step");
  {
    Handle(TDocStd_Document) document;
    XCAFApp_Application::GetApplication()->NewDocument("MDTV-XCAF", document);
    XCAFDoc_DocumentTool::SetLengthUnit(document, 1.0, UnitsMethods_LengthUnit_Millimeter);
    Handle(XCAFDoc_ShapeTool) tool = XCAFDoc_DocumentTool::ShapeTool(document->Main());
    TDataStd_Name::Set(tool->AddShape(BRepPrimAPI_MakeBox(100, 100, 100).Shape(), false), "Body");
    TDataStd_Name::Set(tool->AddShape(BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(-50, 50, 0), gp_Dir(0, 0, 1)), 10, 50).Shape(), false),
                       "Pin");
    STEPCAFControl_Writer writer;
    ASSERT_TRUE(writer.Transfer(document));
    ASSERT_EQ(writer.Write(step.toLocal8Bit().constData()), IFSelect_RetDone);
    XCAFApp_Application::GetApplication()->Close(document);
  }
  const QString half = dir.filePath("half.step");
  const QString cap = dir.filePath("symmetry.step");
  // x = 0.03 m, keeping +x: the pin, at x -60 to -40 mm, goes; a point on the removed side
  // is mirrored into the box
  const std::array<double, 3> location{0.01, 0.05, 0.05};
  const GeometryConverter::StepSplit split =
      GeometryConverter::splitStep(step, half, Plane{{0.03, 0, 0}, {1, 0, 0}}, cap, &location);
  ASSERT_TRUE(split.error.isEmpty()) << split.error.toStdString();
  EXPECT_EQ(split.bodies, QStringList({"Body"}));
  EXPECT_EQ(split.cut, 1);
  EXPECT_EQ(split.removed, 1);
  EXPECT_TRUE(split.hasCap);
  ASSERT_TRUE(split.hasLocation);
  EXPECT_NEAR(split.location[0], 0.05, 1e-12);

  // In metres when read back, and closed
  const QString stl = dir.filePath("half.stl");
  const GeometryConverter::Result converted = GeometryConverter::stepToStl(half, stl);
  ASSERT_TRUE(converted.error.isEmpty()) << converted.error.toStdString();
  EXPECT_EQ(converted.parts, QStringList({"Body"}));
  std::array<double, 3> low{}, high{};
  ASSERT_TRUE(stlBounds(stl, low, high));
  EXPECT_NEAR(low[0], 0.03, 1e-6);
  EXPECT_NEAR(high[0], 0.1, 1e-6);
  EXPECT_TRUE(stlClosure(stl).closed());

  // As a fluid with its cut as a port: the cut faces are their own solid
  const QString fluid = dir.filePath("fluid.stl");
  const GeometryConverter::Result ported = GeometryConverter::fluidToStl(half, {cap}, fluid);
  ASSERT_TRUE(ported.error.isEmpty()) << ported.error.toStdString();
  EXPECT_EQ(ported.parts, QStringList({"walls", "symmetry"}));
  EXPECT_TRUE(stlClosure(fluid).closed());
}
#endif
