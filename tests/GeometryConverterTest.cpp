#include <gtest/gtest.h>

#include <QFile>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTextStream>

#include "cfdengine/GeometryConverter.h"
#include "cfdengine/StlFile.h"

#ifdef RYUJIN_HAS_OCCT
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

TEST(GeometryConverterTest, ABrokenObjSaysWhereAndWritesNothing) {
  QTemporaryDir dir;
  const QString stl = dir.filePath(QStringLiteral("out.stl"));
  const Result missing = objToStl(write(dir.filePath(QStringLiteral("a.obj")), QStringLiteral("v 0 0 0\nf 1 2 3\n")), stl);
  EXPECT_TRUE(missing.error.contains(QStringLiteral("line 2"))) << missing.error.toStdString();
  const Result empty = objToStl(write(dir.filePath(QStringLiteral("b.obj")), QStringLiteral("v 0 0 0\n")), stl);
  EXPECT_TRUE(empty.error.contains(QStringLiteral("no faces")));
  EXPECT_FALSE(QFile::exists(stl));
}

#ifdef RYUJIN_HAS_OCCT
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
