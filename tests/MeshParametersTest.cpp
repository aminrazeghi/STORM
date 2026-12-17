// Settings of meshing and materials given by the project's parameters: the numbers follow,
// the dictionaries refer to them, and a file edited by hand is taken in
#include "FakeFoamInstall.h"
#include "ProjectManager.h"
#include "cfdengine/FoamJobRunner.h"
#include "cfdengine/MeshWorkflow.h"
#include "cfdengine/PhysicsSetup.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <gtest/gtest.h>

namespace {

QByteArray readFile(const QString &path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void writeFile(const QString &path, const QByteArray &contents) {
  QFile file(path);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  file.write(contents);
}

// A closed cube from 0 to 1
QByteArray cubeStl() {
  static const int faces[12][3] = {{0, 2, 1}, {1, 2, 3}, {4, 5, 6}, {5, 7, 6}, {0, 1, 4}, {1, 5, 4},
                                   {2, 6, 3}, {3, 6, 7}, {0, 4, 2}, {2, 4, 6}, {1, 3, 5}, {3, 7, 5}};
  QByteArray stl = "solid wing\n";
  for (const auto &face : faces) {
    stl += "facet normal 0 0 0\nouter loop\n";
    for (const int corner : face)
      stl += QStringLiteral("vertex %1 %2 %3\n").arg(corner & 1).arg((corner >> 1) & 1).arg(corner >> 2).toLatin1();
    stl += "endloop\nendfacet\n";
  }
  return stl + "endsolid wing\n";
}

const QString kBlock = QStringLiteral("mesh/blockMesh");
const QString kSnappy = QStringLiteral("mesh/snappyHexMesh");
const QString kCfMesh = QStringLiteral("mesh/cfMesh");

} // namespace

class MeshParametersTest : public ::testing::Test {
protected:
  void SetUp() override {
    m_install.addProgram("blockMesh", "mkdir -p constant/polyMesh && touch constant/polyMesh/boundary\n"
                                      "echo 'note \"nPoints:27  nCells:8  nFaces:36  nInternalFaces:12\";' > constant/polyMesh/owner\n");
    m_install.addProgram("checkMesh", "echo 'Mesh OK.'\n");
    m_runner.setFoamBashrc(m_install.bashrc());
    start();
  }
  void start() {
    QObject::connect(&m_workflow, &MeshWorkflow::errorOccurred, [this](const QString &message) { m_errors << message; });
    QObject::connect(&m_workflow, &MeshWorkflow::overwriteConfirmationRequired,
                     [this](const QString &, const QString &change) { m_conflicts << change; });
    ASSERT_TRUE(m_project.newProject(m_dir.path(), "box", "simpleFoam"));
    const QString stl = m_dir.filePath("wing.stl");
    writeFile(stl, cubeStl());
    ASSERT_TRUE(m_project.addGeometry(stl));
    m_workflow.setStlBounds({{"wing", QVariantList{0, 1, 0, 1, 0, 1}}});
    ASSERT_EQ(m_setup.setParametersJson(R"([{"name": "L", "expression": "2", "unit": "m"},
                                            {"name": "N", "expression": "10"},
                                            {"name": "nu", "expression": "1e-5", "unit": "m²/s"}])"), QString());
  }
  // The parameters with one changed
  void change(const QString &name, const QString &expression) {
    QJsonArray rows;
    for (const Parameter &parameter : m_project.caseModel().setup.parameters) {
      QJsonObject row = parameter.toJson();
      row["was"] = parameter.name;
      if (parameter.name == name)
        row["expression"] = expression;
      rows.append(row);
    }
    ASSERT_EQ(m_setup.setParametersJson(QString::fromUtf8(QJsonDocument(rows).toJson())), QString());
  }
  QString expression(const QString &path, const QString &pointer) const {
    return m_setup.expressionAt(path, pointer).toMap().value("expression").toString();
  }
  QByteArray dictionary(const QString &name) const { return readFile(m_project.caseDirectory() + "/system/" + name); }
  bool wait(int milliseconds = 120000) {
    return pumpUntil([&] { return !m_workflow.isBusy(); }, milliseconds);
  }

  QTemporaryDir m_dir;
  FakeFoamInstall m_install;
  ProjectManager m_project;
  PhysicsSetup m_setup{&m_project};
  FoamJobRunner m_runner;
  MeshWorkflow m_workflow{&m_project, &m_runner};
  QStringList m_errors;
  QStringList m_conflicts;
};

TEST_F(MeshParametersTest, TheDomainFollowsItsParametersUntilANumberIsGiven) {
  ASSERT_EQ(m_setup.setValueExpression(kBlock, "max/0", "3*L"), QString());
  ASSERT_EQ(m_setup.setValueExpression(kBlock, "cells/0", "N", "", true, 1), QString());
  EXPECT_EQ(m_project.caseModel().blockMesh.max[0], 6);
  EXPECT_EQ(m_project.caseModel().blockMesh.cells[0], 10);
  EXPECT_EQ(expression(kBlock, "cells/0"), "round(N)");
  // A count is whole, and at least what the field takes
  EXPECT_NE(m_setup.setValueExpression(kBlock, "cells/1", "N/4", "", true, 1), QString());
  EXPECT_NE(m_setup.setValueExpression(kBlock, "cells/1", "N - 10", "", true, 1), QString());

  change("L", "4");
  change("N", "16");
  EXPECT_EQ(m_project.caseModel().blockMesh.max[0], 12);
  EXPECT_EQ(m_project.caseModel().blockMesh.cells[0], 16);

  // Kept with the project
  ASSERT_TRUE(m_project.saveProject());
  ProjectManager reopened;
  ASSERT_TRUE(reopened.openProject(m_project.filePath()));
  EXPECT_EQ(reopened.caseModel().setup.values.expression("mesh/blockMesh#max/0"), "3*L");

  // An arrow dragged, or a number typed, is a number again; the other stays
  m_workflow.setDomainValue("max", 0, 5);
  EXPECT_EQ(expression(kBlock, "max/0"), QString());
  EXPECT_EQ(expression(kBlock, "cells/0"), "round(N)");
  change("L", "1");
  EXPECT_EQ(m_project.caseModel().blockMesh.max[0], 5);

  // One that puts the domain inside out blocks generation, as a number would
  ASSERT_EQ(m_setup.setValueExpression(kBlock, "max/0", "-3*L"), QString());
  EXPECT_FALSE(m_workflow.domainError().isEmpty());
}

TEST_F(MeshParametersTest, AParameterIsMadeOfTheNumberShown) {
  EXPECT_EQ(m_setup.settingUnit(kBlock, "max/0"), "m");
  EXPECT_EQ(m_setup.suggestParameterName(kBlock, "max/0"), "max_x");
  // Automatic, which cfMesh's settings keep as 0: what it comes to now
  ASSERT_EQ(m_setup.makeParameter("h", kCfMesh, "maxCellSize", "m", "0.05"), QString());
  EXPECT_EQ(m_project.caseModel().setup.parameter("h")->expression, "0.05");
  EXPECT_EQ(m_project.caseModel().cfMesh.maxCellSize, 0.05);
  ASSERT_EQ(m_setup.makeParameter("level", kSnappy, "surfaceLevelMax", "", "3", true), QString());
  EXPECT_EQ(expression(kSnappy, "surfaceLevelMax"), "round(level)");
  EXPECT_EQ(m_project.caseModel().snappy.surfaceLevelMax, 3);
  // A limit not set yet
  ASSERT_EQ(m_setup.setValueExpression(kCfMesh, "qualityLimits/maxNonOrthogonality", "7*N"), QString());
  EXPECT_EQ(m_project.caseModel().cfMesh.qualityLimits.value("maxNonOrthogonality"), 70);
  // The location while it is automatic: the other coordinates stay
  const auto before = m_project.caseModel().snappy.effectiveLocation(m_project.caseModel().blockMesh);
  ASSERT_EQ(m_setup.setValueExpression(kSnappy, "location/0", "-L/100"), QString());
  EXPECT_TRUE(m_project.caseModel().snappy.hasLocation);
  EXPECT_EQ(m_project.caseModel().snappy.location[0], -0.02);
  EXPECT_EQ(m_project.caseModel().snappy.location[1], before[1]);
}

TEST_F(MeshParametersTest, APatchsLevelsFollowAndALevelItCannotHaveBlocksGeneration) {
  ASSERT_EQ(m_setup.setValueExpression(kSnappy, "patchMesh/wing/levelMax", "N/2", "", true, 0), QString());
  EXPECT_EQ(m_project.caseModel().snappy.patchMesh["wing"].levelMax, 5);
  EXPECT_TRUE(m_project.caseModel().snappy.patchMesh["wing"].refine);
  EXPECT_EQ(m_workflow.snappyBlockedReason(), QString());
  change("N", "40");
  EXPECT_TRUE(m_workflow.snappyBlockedReason().contains("levelMax")) << m_workflow.snappyBlockedReason().toStdString();
  // The project's levels again: nothing left to follow
  m_workflow.resetPatchLevels("wing");
  EXPECT_EQ(expression(kSnappy, "patchMesh/wing/levelMax"), QString());
  EXPECT_EQ(m_workflow.snappyBlockedReason(), QString());
}

TEST_F(MeshParametersTest, AListsEntriesKeepTheirExpressionsWhenOneBeforeThemGoes) {
  m_workflow.setCfMeshJson("localRefinement", R"([{"name": "a", "cellSize": 0.1}, {"name": "b", "cellSize": 0.2}])");
  ASSERT_EQ(m_setup.setValueExpression(kCfMesh, "localRefinement/1/cellSize", "L/8"), QString());
  m_workflow.setCfMeshJson("localRefinement", R"([{"name": "b", "cellSize": 0.25}])");
  EXPECT_EQ(expression(kCfMesh, "localRefinement/0/cellSize"), "L/8");
  change("L", "1");
  EXPECT_EQ(m_project.caseModel().cfMesh.localRefinement[0].cellSize, 0.125);
}

TEST_F(MeshParametersTest, BlockMeshDictRefersToTheParametersAndTheirFileEditedByHandIsTakenIn) {
  ASSERT_EQ(m_setup.setValueExpression(kBlock, "max/0", "3*L"), QString());
  ASSERT_EQ(m_setup.setValueExpression(kBlock, "cells/0", "N", "", true, 1), QString());
  m_workflow.generateMesh();
  ASSERT_TRUE(wait());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  const QByteArray block = dictionary("blockMeshDict");
  EXPECT_TRUE(block.contains("#include \"$FOAM_CASE/system/caseParameters\"")) << block.toStdString();
  EXPECT_TRUE(block.contains("#eval \"3*$L\"")) << block.toStdString();
  EXPECT_TRUE(block.contains("#eval \"round($N)\"")) << block.toStdString();
  EXPECT_TRUE(dictionary("caseParameters").contains("\nL "));

  // Again: nothing to ask
  m_workflow.generateMesh();
  ASSERT_TRUE(wait());
  EXPECT_TRUE(m_conflicts.isEmpty()) << m_conflicts.join('\n').toStdString();

  QString text = QString::fromUtf8(dictionary("caseParameters"));
  text.replace(QRegularExpression("\\nL +2;"), "\nL 5;");
  writeFile(m_project.caseDirectory() + "/system/caseParameters", text.toUtf8());
  m_workflow.generateMesh();
  ASSERT_TRUE(wait());
  EXPECT_TRUE(m_conflicts.isEmpty()) << m_conflicts.join('\n').toStdString();
  EXPECT_EQ(m_project.caseModel().blockMesh.max[0], 15);
}

TEST_F(MeshParametersTest, MaterialsAndPresetsFollowParameters) {
  m_setup.syncPatches({"inlet", "outlet"}, {{"inlet", "inlet"}, {"outlet", "outlet"}});
  const auto material = [this] {
    const CaseSetup &setup = m_project.caseModel().setup;
    const QString name = setup.values.value("regions/fluid/material").toString();
    for (const Material &candidate : setup.materials) {
      if (candidate.name == name)
        return candidate.properties;
    }
    return QJsonObject();
  };
  // The database's material becomes the project's own, which follows
  const QString nu = "regions/fluid/material/nu";
  ASSERT_EQ(m_setup.setValueExpression(nu, "", "nu"), QString());
  EXPECT_DOUBLE_EQ(material().value("nu").toDouble(), 1e-5);
  EXPECT_EQ(expression(nu, ""), "nu");
  change("nu", "2e-5");
  EXPECT_DOUBLE_EQ(material().value("nu").toDouble(), 2e-5);
  // A number typed there ends it
  ASSERT_TRUE(m_setup.setMaterialProperty("regions/fluid", "nu", 3e-5));
  EXPECT_EQ(expression(nu, ""), QString());
  change("nu", "4e-5");
  EXPECT_DOUBLE_EQ(material().value("nu").toDouble(), 3e-5);

  // A preset given an expression: the conditions it makes follow
  ASSERT_TRUE(m_setup.applyPresetJson("regions/fluid/patches/inlet", "velocityInlet", R"({"amount": 20})", R"({"amount": "N*2"})"));
  const auto given = [this](const QString &wanted) {
    for (const QVariant &row : m_setup.expressionSettings()) {
      if (row.toMap().value("expression").toString() == wanted)
        return row.toMap().value("value").toDouble();
    }
    return -1.0;
  };
  EXPECT_EQ(given("N*2"), 20);
  change("N", "3");
  EXPECT_EQ(given("N*2"), 6);
}

// Real tools read the references, and the mesh follows the file edited by hand
TEST_F(MeshParametersTest, RealMeshersFollowTheParameters) {
  const QString bashrc = qEnvironmentVariable("STORM_TEST_BASHRC");
  if (bashrc.isEmpty())
    GTEST_SKIP() << "STORM_TEST_BASHRC is not set";
  m_runner.setFoamBashrc(bashrc);
  // 12 cells along x over 3*L = 3 m from -1
  ASSERT_EQ(m_setup.setParametersJson(R"([{"name": "L", "expression": "1", "unit": "m"}, {"name": "N", "expression": "12"}])"), QString());
  for (int axis = 0; axis < 3; ++axis) {
    ASSERT_EQ(m_setup.setValueExpression(kBlock, QStringLiteral("min/%1").arg(axis), "-L"), QString());
    ASSERT_EQ(m_setup.setValueExpression(kBlock, QStringLiteral("max/%1").arg(axis), "2*L"), QString());
    ASSERT_EQ(m_setup.setValueExpression(kBlock, QStringLiteral("cells/%1").arg(axis), "N", "", true, 1), QString());
    ASSERT_EQ(m_setup.setValueExpression(kSnappy, QStringLiteral("location/%1").arg(axis), "-0.9613*L"), QString());
  }
  ASSERT_EQ(m_setup.setValueExpression(kSnappy, "surfaceLevelMax", "N/12", "", true, 0), QString());
  ASSERT_EQ(m_setup.setValueExpression(kSnappy, "surfaceLevelMin", "N/12", "", true, 0), QString());
  ASSERT_EQ(m_setup.setValueExpression(kSnappy, "patchMesh/wing/levelMax", "N/12", "", true, 0), QString());
  m_workflow.generateSnappyMesh();
  ASSERT_TRUE(wait());
  ASSERT_TRUE(m_errors.isEmpty()) << m_errors.join('\n').toStdString();
  const QByteArray snappy = dictionary("snappyHexMeshDict");
  EXPECT_TRUE(snappy.contains("#eval \"-0.9613*$L\"")) << snappy.toStdString();
  EXPECT_TRUE(snappy.contains("#eval \"round($N/12)\"")) << snappy.toStdString();
  EXPECT_TRUE(m_workflow.checkReport()["ok"].toBool());
  EXPECT_EQ(m_workflow.checkReport()["boundingBox"].toString(), "(-1 -1 -1) (2 2 2)");
  const qint64 cells = m_workflow.checkReport()["cells"].toLongLong();
  EXPECT_GT(cells, 12 * 12 * 12);

  // cfMesh reads its own sizes the same way
  ASSERT_EQ(m_setup.setValueExpression(kCfMesh, "maxCellSize", "L/N*2"), QString());
  m_workflow.generateCfMesh();
  pumpUntil([&] { return m_workflow.isBusy(); }, 5000);
  ASSERT_TRUE(wait());
  if (m_errors.isEmpty()) {
    const QByteArray meshDict = dictionary("meshDict");
    EXPECT_TRUE(meshDict.contains("#eval \"$L/$N*2\"")) << meshDict.toStdString();
    EXPECT_GT(m_workflow.checkReport()["cells"].toLongLong(), 100);
  } else {
    ADD_FAILURE() << m_errors.join('\n').toStdString();
  }
}
