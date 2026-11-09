#ifndef HISTORYFIXTURE_H
#define HISTORYFIXTURE_H

#include "FakeFoamInstall.h"
#include "ProjectManager.h"
#include "cfdengine/FoamJobRunner.h"
#include "cfdengine/MeshWorkflow.h"
#include "cfdengine/history/History.h"

#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include <gtest/gtest.h>

// A project with the undo history wired as Application wires it, and fake OpenFOAM
// programs that leave traces of what they did: each appends its name to case/ran,
// and the mesh says which program and snappyHexMesh stages made it
class HistoryFixture : public ::testing::Test {
public:
  static QByteArray readFile(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
  }
  static void writeFile(const QString &path, const QByteArray &contents) {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write(contents);
  }

  // An ASCII STL of one triangle per part; a marker in its text steers the fakes
  static QByteArray stl(const QStringList &parts = {"part"}, const QByteArray &marker = {}) {
    QByteArray text;
    for (const QString &part : parts) {
      const QByteArray name = part.toLatin1();
      text += "solid " + name + "\n facet normal 0 0 1\n  outer loop\n   vertex 0 0 0\n   vertex 1 0 0\n   vertex 0 1 0\n"
              "  endloop\n endfacet\nendsolid " + name + "\n";
    }
    return marker.isEmpty() ? text : text + marker + "\n";
  }

protected:
  void SetUp() override {
    ASSERT_TRUE(m_dir.isValid());
    m_install.addProgram("blockMesh", "test -f system/blockMeshDict && test -f system/controlDict || exit 3\n"
                                      "echo blockMesh >> ran\n"
                                      "rm -rf constant/polyMesh && mkdir -p constant/polyMesh\n"
                                      "echo block > constant/polyMesh/boundary\n");
    m_install.addProgram("checkMesh", "echo checkMesh >> ran\necho 'Mesh OK.'\n");
    m_install.addProgram("surfaceCheck", "echo surfaceCheck >> ran\necho 'Surface is closed. All edges connected to two faces.'\n");
    m_install.addProgram("surfaceFeatureExtract", "test -f system/surfaceFeatureExtractDict || exit 3\necho surfaceFeatureExtract >> ran\n");
    m_install.addProgram("snappyHexMesh",
                         "test -f system/snappyHexMeshDict || exit 3\n"
                         "stages=$(grep -E '^(castellatedMesh|snap|addLayers) +true;' system/snappyHexMeshDict | awk '{printf \"%s \", $1}' | sed 's/ $//')\n"
                         "echo \"snappyHexMesh $stages\" >> ran\n"
                         "grep -q fatal constant/triSurface/*.stl && exit 1\n"
                         "mkdir -p constant/polyMesh\n"
                         "echo \"$stages\" >> constant/polyMesh/stages\n"
                         "printf '2\\n(\\nxMin { type patch; nFaces 10; startFace 1; }\\npart\\n{\\n    type wall;\\n    nFaces 5;\\n}\\n)\\n' > constant/polyMesh/boundary\n"
                         "echo 'note \"nPoints:27  nCells:8  nFaces:36  nInternalFaces:12\";' > constant/polyMesh/owner\n");
    m_install.addProgram("surfaceTransformPoints", "echo surfaceTransformPoints >> ran\nfor out; do :; done\n"
                                                   "grep -q failtransform stlEditing.in.stl && exit 1\n"
                                                   "{ cat stlEditing.in.stl; echo transformed; } > \"$out\"\n");
    m_install.addProgram("surfaceFeatureEdges", "echo surfaceFeatureEdges >> ran\nfor out; do :; done\necho edges > \"$out\"\n");
    m_install.addProgram("checkSurfaceMesh", "echo checkSurfaceMesh >> ran\n");
    m_install.addProgram("FMSToVTK", "echo FMSToVTK >> ran\necho '<VTKFile/>' > \"$2.vtm\"\n");
    m_runner.setFoamBashrc(m_install.bashrc());
    m_workflow.setHistory(&m_history);
    m_project.setHistory(&m_history);
    m_history.setBlocker([this] { return m_workflow.isBusy() ? QStringLiteral("busy") : QString(); });
    QObject::connect(&m_history, &History::undone, &m_workflow, &MeshWorkflow::reloadAfterUndo);
    QObject::connect(&m_workflow, &MeshWorkflow::errorOccurred, [this](const QString &message) { m_errors << message; });
    QObject::connect(&m_history, &History::errorOccurred, [this](const QString &message) { m_errors << message; });
  }

  void createProject() { ASSERT_TRUE(m_project.newProject(m_dir.path(), "box", "simpleFoam")); }

  // Imported as the UI does, on the undo history
  void importStl(const QByteArray &contents = stl(), const QString &name = "part.stl") {
    const QString path = m_dir.filePath("sources/" + name);
    QDir().mkpath(m_dir.filePath("sources"));
    writeFile(path, contents);
    ASSERT_TRUE(m_project.importGeometry(path));
    m_workflow.setStlBounds({{QFileInfo(name).completeBaseName(), QVariantList{0, 1, 0, 1, 0, 1}}});
  }

  bool waitForJob() { return pumpUntil([&] { return !m_workflow.isBusy() && !m_runner.isRunning(); }); }

  QString casePath(const QString &path) const { return m_project.caseDirectory() + "/" + path; }
  QString projectPath(const QString &path) const { return m_project.projectDirectory() + "/" + path; }
  QStringList ran() const { return QString::fromUtf8(readFile(casePath("ran"))).split('\n', Qt::SkipEmptyParts); }

  QTemporaryDir m_dir;
  FakeFoamInstall m_install;
  ProjectManager m_project;
  FoamJobRunner m_runner;
  History m_history{&m_project, &m_runner};
  MeshWorkflow m_workflow{&m_project, &m_runner};
  QStringList m_errors;
};

#endif // !HISTORYFIXTURE_H
