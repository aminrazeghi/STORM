#include <gtest/gtest.h>

#include <QFile>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTextStream>

#include "cfdengine/GeometryConverter.h"
#include "cfdengine/StlFile.h"

#ifdef STORM_HAS_OCCT
#include <BRepAlgoAPI_Fuse.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <QElapsedTimer>
#include <STEPControl_Writer.hxx>
#include <TopTools_ListOfShape.hxx>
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

using namespace GeometryConverter;

namespace {

QString write(const QString &path, const QString &text) {
  QFile file(path);
  EXPECT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Text));
  file.write(text.toUtf8());
  return path;
}

struct Stl {
  QStringList solids;
  int facets = 0;
  double min[3] = {1e30, 1e30, 1e30};
  double max[3] = {-1e30, -1e30, -1e30};
};

Stl readStl(const QString &path) {
  Stl stl;
  QFile file(path);
  EXPECT_TRUE(file.open(QIODevice::ReadOnly | QIODevice::Text));
  QTextStream in(&file);
  while (!in.atEnd()) {
    const QStringList words = in.readLine().trimmed().split(QRegularExpression(QStringLiteral("\\s+")));
    if (words.first() == QLatin1String("solid"))
      stl.solids << words.value(1);
    else if (words.first() == QLatin1String("facet"))
      ++stl.facets;
    else if (words.first() == QLatin1String("vertex"))
      for (int k = 0; k < 3; ++k) {
        stl.min[k] = std::min(stl.min[k], words[k + 1].toDouble());
        stl.max[k] = std::max(stl.max[k], words[k + 1].toDouble());
      }
  }
  return stl;
}

} // namespace

TEST(GeometryConverterTest, KnowsWhatItConverts) {
  EXPECT_TRUE(convertible(QStringLiteral("/a/part.obj")));
  EXPECT_TRUE(convertible(QStringLiteral("/a/part.OBJ")));
  EXPECT_TRUE(convertible(QStringLiteral("/a/part.step")));
  EXPECT_TRUE(convertible(QStringLiteral("/a/part.STP")));
  EXPECT_FALSE(convertible(QStringLiteral("/a/part.stl")));
  EXPECT_TRUE(isStep(QStringLiteral("x.Stp")));
}

TEST(GeometryConverterTest, PartNamesAreOpenFoamWordsAndUnique) {
  QStringList taken;
  EXPECT_EQ(partName(QStringLiteral("Inlet pipe (1)"), taken), QStringLiteral("Inlet_pipe_1"));
  EXPECT_EQ(partName(QStringLiteral("Inlet pipe (1)"), taken), QStringLiteral("Inlet_pipe_1_2"));
  EXPECT_EQ(partName(QStringLiteral("3way"), taken), QStringLiteral("part_3way"));
  EXPECT_EQ(partName(QStringLiteral("  "), taken, QStringLiteral("valve")), QStringLiteral("valve"));
}

TEST(GeometryConverterTest, ObjGroupsBecomeSolidsAndPolygonsTriangles) {
  QTemporaryDir dir;
  const QString obj = write(dir.filePath(QStringLiteral("box.obj")),
                            QStringLiteral("# a quad and a triangle in two groups\n"
                                           "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nv 0 0 2\n"
                                           "vn 0 0 1\n"
                                           "g bottom face\n"
                                           "f 1/1/1 2/2/1 3/3/1 4/4/1\n"
                                           "o side\n"
                                           "f -5//1 -4//1 -1//1\n"
                                           "g bottom face\n"
                                           "f 1 3 4\n"));
  const QString stlPath = dir.filePath(QStringLiteral("box.stl"));
  const Result result = toStl(obj, stlPath);
  ASSERT_TRUE(result.error.isEmpty()) << result.error.toStdString();
  EXPECT_EQ(result.parts, (QStringList{QStringLiteral("bottom_face"), QStringLiteral("side")}));
  EXPECT_EQ(result.triangles, 4);
  EXPECT_FALSE(result.inMetres);
  const Stl stl = readStl(stlPath);
  EXPECT_EQ(stl.solids, result.parts);
  EXPECT_EQ(stl.facets, 4);
  EXPECT_DOUBLE_EQ(stl.max[2], 2);
}

TEST(GeometryConverterTest, ObjFacesBeforeAnyGroupTakeTheFilesName) {
  QTemporaryDir dir;
  const QString obj = write(dir.filePath(QStringLiteral("my part.obj")), QStringLiteral("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"));
  const Result result = objToStl(obj, dir.filePath(QStringLiteral("out.stl")));
  ASSERT_TRUE(result.error.isEmpty());
  EXPECT_EQ(result.parts, QStringList{QStringLiteral("my_part")});
}

// A CAD tessellation leaves noise such as -2.1e-46 where a coordinate is 0 (a Windows
// user's STEP part): below the smallest float, it made VTK refuse the whole STL
TEST(GeometryConverterTest, NumbersTooSmallForAFloatAreWrittenAsZero) {
  QTemporaryDir dir;
  const QString obj = write(dir.filePath(QStringLiteral("tiny.obj")),
                            QStringLiteral("v -2.13479063e-46 0.169418919 6.16297582e-32\nv 1 0 1e-20\nv 0 1 0\nf 1 2 3\n"));
  const QString stlPath = dir.filePath(QStringLiteral("tiny.stl"));
  ASSERT_TRUE(objToStl(obj, stlPath).error.isEmpty());
  QFile file(stlPath);
  ASSERT_TRUE(file.open(QIODevice::ReadOnly));
  const QByteArray text = file.readAll();
  EXPECT_FALSE(text.contains("e-46")) << text.toStdString();
  EXPECT_FALSE(text.contains("e-32")) << text.toStdString();
  EXPECT_TRUE(text.contains("vertex 0 0.169418919 0\n")) << text.toStdString();
  // Small numbers a float holds stay
  EXPECT_TRUE(text.contains("1e-20")) << text.toStdString();
}

// A triangle with two corners at one point (OpenCASCADE leaves them at filleted corners)
// would be counted as open and non-manifold edges, so it is not written
TEST(GeometryConverterTest, ATriangleWithoutAreaIsNotWritten) {
  QTemporaryDir dir;
  const QString obj = write(dir.filePath(QStringLiteral("flat.obj")),
                            QStringLiteral("v 0 0 0\nv 1 0 0\nv 0 1 0\nv 1.0000000001 0 0\nf 1 2 3\nf 2 4 3\n"));
  const QString stlPath = dir.filePath(QStringLiteral("flat.stl"));
  ASSERT_TRUE(objToStl(obj, stlPath).error.isEmpty());
  QFile file(stlPath);
  ASSERT_TRUE(file.open(QIODevice::ReadOnly));
  EXPECT_EQ(file.readAll().count("facet normal"), 1);
}

TEST(GeometryConverterTest, ABrokenObjSaysWhereAndWritesNothing) {
  QTemporaryDir dir;
  const QString stl = dir.filePath(QStringLiteral("out.stl"));
  const Result missing = objToStl(write(dir.filePath(QStringLiteral("a.obj")), QStringLiteral("v 0 0 0\nf 1 2 3\n")), stl);
  EXPECT_TRUE(missing.error.contains(QStringLiteral("line 2"))) << missing.error.toStdString();
  const Result empty = objToStl(write(dir.filePath(QStringLiteral("b.obj")), QStringLiteral("v 0 0 0\n")), stl);
  EXPECT_TRUE(empty.error.contains(QStringLiteral("no faces")));
  EXPECT_FALSE(QFile::exists(stl));
}

#ifdef STORM_HAS_OCCT
// An assembly in millimetres: a 100 mm box and a named cylinder placed beside it, twice
TEST(GeometryConverterTest, StepBodiesBecomeNamedSolidsInMetresAndClosed) {
  QTemporaryDir dir;
  const QString step = dir.filePath(QStringLiteral("assembly.step"));
  {
    Handle(TDocStd_Document) document;
    XCAFApp_Application::GetApplication()->NewDocument("MDTV-XCAF", document);
    XCAFDoc_DocumentTool::SetLengthUnit(document, 1.0, UnitsMethods_LengthUnit_Millimeter);
    Handle(XCAFDoc_ShapeTool) tool = XCAFDoc_DocumentTool::ShapeTool(document->Main());
    const TDF_Label assembly = tool->NewShape();
    TDataStd_Name::Set(assembly, "valve");
    const TDF_Label body = tool->AddShape(BRepPrimAPI_MakeBox(100, 100, 100).Shape(), false);
    TDataStd_Name::Set(body, "Body");
    const TDF_Label pin = tool->AddShape(BRepPrimAPI_MakeCylinder(gp_Ax2(), 10, 50).Shape(), false);
    TDataStd_Name::Set(pin, "Pin (M10)");
    tool->AddComponent(assembly, body, TopLoc_Location());
    gp_Trsf away;
    away.SetTranslation(gp_Vec(200, 0, 0));
    tool->AddComponent(assembly, pin, TopLoc_Location(away));
    away.SetTranslation(gp_Vec(300, 0, 0));
    tool->AddComponent(assembly, pin, TopLoc_Location(away));
    tool->UpdateAssemblies();
    STEPCAFControl_Writer writer;
    ASSERT_TRUE(writer.Transfer(document));
    ASSERT_EQ(writer.Write(step.toLocal8Bit().constData()), IFSelect_RetDone);
    // The application keeps a document until it is closed
    XCAFApp_Application::GetApplication()->Close(document);
  }

  const QString stlPath = dir.filePath(QStringLiteral("assembly.stl"));
  const Result result = toStl(step, stlPath);
  ASSERT_TRUE(result.error.isEmpty()) << result.error.toStdString();
  EXPECT_TRUE(result.inMetres);
  ASSERT_EQ(result.parts.size(), 3) << result.parts.join(QLatin1Char(' ')).toStdString();
  EXPECT_EQ(result.parts[0], QStringLiteral("Body"));
  EXPECT_TRUE(result.parts[1].startsWith(QStringLiteral("Pin_M10")));
  EXPECT_NE(result.parts[1], result.parts[2]);

  const Stl stl = readStl(stlPath);
  EXPECT_EQ(stl.solids, result.parts);
  EXPECT_NEAR(stl.min[0], 0, 1e-9);
  // 100 mm box to the second pin's far side at 300 + 10 mm, in metres
  EXPECT_NEAR(stl.max[0], 0.31, 1e-6);
  EXPECT_NEAR(stl.max[2], 0.1, 1e-6);
  // A facetted circle reaches its radius only at its corners
  EXPECT_NEAR(stl.min[1], -0.01, 1e-4);

  const auto closure = stlClosure(stlPath);
  EXPECT_TRUE(closure.closed()) << "open " << closure.openEdges << " non-manifold " << closure.nonManifoldEdges;
}

// A pin-fin plate, as a water block's cold plate: the plate's top is one flat face with a
// loop round each of its 400 pins, which is cut into pieces to be meshed (here 1.6 s whole,
// 0.8 s cut; a real cold plate, whose loops have loose tolerances, 48 s whole and 1 s cut).
// It stays closed.
TEST(GeometryConverterTest, AFlatFaceOfManyLoopsIsMeshedQuicklyAndStaysClosed) {
  QTemporaryDir dir;
  const QString step = dir.filePath(QStringLiteral("pins.step"));
  {
    TopTools_ListOfShape plate, pins;
    plate.Append(BRepPrimAPI_MakeBox(gp_Pnt(0, 0, 0), 60, 60, 2).Shape());
    for (int i = 0; i < 20; ++i)
      for (int j = 0; j < 20; ++j)
        pins.Append(BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(1.5 + 3 * i, 1.5 + 3 * j, 2), gp_Dir(0, 0, 1)), 0.6, 4).Shape());
    BRepAlgoAPI_Fuse fuse;
    fuse.SetArguments(plate);
    fuse.SetTools(pins);
    fuse.SetRunParallel(true);
    fuse.Build();
    ASSERT_TRUE(fuse.IsDone());
    STEPControl_Writer writer;
    ASSERT_EQ(writer.Transfer(fuse.Shape(), STEPControl_AsIs), IFSelect_RetDone);
    ASSERT_EQ(writer.Write(step.toLocal8Bit().constData()), IFSelect_RetDone);
  }
  const QString stlPath = dir.filePath(QStringLiteral("pins.stl"));
  QElapsedTimer timer;
  timer.start();
  const Result result = toStl(step, stlPath);
  const qint64 elapsed = timer.elapsed();
  ASSERT_TRUE(result.error.isEmpty()) << result.error.toStdString();
  EXPECT_LT(elapsed, 8000);
  const auto closure = stlClosure(stlPath);
  EXPECT_TRUE(closure.closed()) << "open " << closure.openEdges << " non-manifold " << closure.nonManifoldEdges
                                << " misoriented " << closure.misorientedEdges;
  const Stl stl = readStl(stlPath);
  EXPECT_NEAR(stl.max[2], 0.006, 1e-9);
  EXPECT_NEAR(stl.max[0], 0.06, 1e-9);
}

// A box 100 × 20 × 50 mm modelled y up: turned, its 20 mm lie along z and its 50 mm along -y,
// and the file written is Open CASCADE's, so it is not turned again
TEST(GeometryConverterTest, AStepFileIsTurnedSoItsUpIsZ) {
  QTemporaryDir dir;
  const QString step = dir.filePath(QStringLiteral("box.step"));
  {
    STEPControl_Writer writer;
    writer.Transfer(BRepPrimAPI_MakeBox(100, 20, 50).Shape(), STEPControl_AsIs);
    ASSERT_EQ(writer.Write(step.toLocal8Bit().constData()), IFSelect_RetDone);
  }
  const QString turned = dir.filePath(QStringLiteral("turned.step"));
  const QString error = turnStep(step, turned, CadOrientation::turnToZ(QStringLiteral("+y")));
  ASSERT_TRUE(error.isEmpty()) << error.toStdString();
  const QString stlPath = dir.filePath(QStringLiteral("turned.stl"));
  ASSERT_TRUE(toStl(turned, stlPath).error.isEmpty());
  const Stl stl = readStl(stlPath);
  EXPECT_NEAR(stl.min[0], 0, 1e-9);
  EXPECT_NEAR(stl.max[0], 0.1, 1e-9);
  EXPECT_NEAR(stl.min[1], -0.05, 1e-9);
  EXPECT_NEAR(stl.max[1], 0, 1e-9);
  EXPECT_NEAR(stl.min[2], 0, 1e-9);
  EXPECT_NEAR(stl.max[2], 0.02, 1e-9);
  const CadOrientation::Origin origin = CadOrientation::detect(turned);
  EXPECT_TRUE(origin.up.isEmpty() || origin.up == QLatin1String("+z")) << origin.software.toStdString();

  // Read with the turn instead, as a build without fluidx imports it
  StepOptions options;
  options.rotation = CadOrientation::turnToZ(QStringLiteral("+x"));
  ASSERT_TRUE(toStl(step, stlPath, options).error.isEmpty());
  const Stl onX = readStl(stlPath);
  EXPECT_NEAR(onX.max[2] - onX.min[2], 0.1, 1e-9);
  EXPECT_NEAR(onX.max[1] - onX.min[1], 0.02, 1e-9);
  EXPECT_NEAR(onX.max[0] - onX.min[0], 0.05, 1e-9);
  EXPECT_FALSE(turnStep(dir.filePath(QStringLiteral("none.step")), turned, CadOrientation::identity()).isEmpty());
}

TEST(GeometryConverterTest, AFileThatIsNotStepIsRefused) {
  QTemporaryDir dir;
  const Result result = stepToStl(write(dir.filePath(QStringLiteral("x.stp")), QStringLiteral("not a step file\n")),
                                  dir.filePath(QStringLiteral("x.stl")));
  EXPECT_FALSE(result.error.isEmpty());
}
#else
TEST(GeometryConverterTest, WithoutOpenCascadeStepIsRefusedClearly) {
  EXPECT_FALSE(stepSupported());
  EXPECT_TRUE(stepToStl(QStringLiteral("a.step"), QStringLiteral("a.stl")).error.contains(QStringLiteral("OpenCASCADE")));
}
#endif
