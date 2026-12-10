#include <gtest/gtest.h>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

namespace {

QString readSource(const QString &relative) {
  QFile file(QStringLiteral(STORM_SOURCE_DIR "/") + relative);
  EXPECT_TRUE(file.open(QIODevice::ReadOnly)) << relative.toStdString();
  return QString::fromUtf8(file.readAll());
}

// The words of a list in a packaging script: bash's NAME=(a b c), PowerShell's $Name = 'a', 'b'
QSet<QString> listed(const QString &text, const QRegularExpression &start, const QRegularExpression &word) {
  QSet<QString> names;
  const QRegularExpressionMatch begin = start.match(text);
  EXPECT_TRUE(begin.hasMatch()) << start.pattern().toStdString();
  if (!begin.hasMatch())
    return names;
  QString body = text.mid(begin.capturedEnd());
  // To the list's end: bash's ")", PowerShell's first line not ending in a comma
  if (start.pattern().contains(QLatin1Char('(')))
    body = body.left(body.indexOf(QLatin1Char(')')));
  else {
    QStringList lines;
    for (const QString &line : body.split(QLatin1Char('\n'))) {
      lines << line;
      if (!line.trimmed().endsWith(QLatin1Char(',')))
        break;
    }
    body = lines.join(QLatin1Char('\n'));
  }
  for (auto it = word.globalMatch(body); it.hasNext();)
    names.insert(it.next().captured(1));
  return names;
}

// Every OpenFOAM program STORM starts with the OpenFOAM a package ships (OpenCFD's): the
// solvers it writes complete cases for, the pipeline's steps, and meshing's and the case's
// utilities
QSet<QString> programsStormRuns() {
  QSet<QString> programs = {
      // Meshing (MeshWorkflow) and the case's preparation (SimulationRunner)
      QStringLiteral("blockMesh"), QStringLiteral("checkMesh"), QStringLiteral("snappyHexMesh"), QStringLiteral("surfaceFeatureExtract"),
      QStringLiteral("surfaceCheck"), QStringLiteral("surfaceTransformPoints"), QStringLiteral("surfaceConvert"),
      QStringLiteral("surfacePatch"), QStringLiteral("surfaceClean"), QStringLiteral("surfaceSubset"), QStringLiteral("decomposePar"),
      QStringLiteral("reconstructPar"), QStringLiteral("reconstructParMesh"), QStringLiteral("renumberMesh"),
      QStringLiteral("splitMeshRegions"), QStringLiteral("createPatch"), QStringLiteral("foamDictionary"),
      QStringLiteral("potentialFoam"), QStringLiteral("fluentMeshToFoam")};
  // The pipeline's steps; mapFields is not run yet (its source case is not modelled)
  const QJsonObject steps = QJsonDocument::fromJson(readSource("src/cfdengine/solvers/catalog/modules.json").toUtf8())
                                .object()
                                .value(QStringLiteral("steps"))
                                .toObject();
  for (auto it = steps.begin(); it != steps.end(); ++it) {
    const QString command = it.value().toObject().value(QStringLiteral("command")).toString();
    if (command != QLatin1String("mapFields"))
      programs.insert(command);
  }
  // The solvers whose cases STORM writes: all but those that stop at "not implemented yet".
  // Take one out of this list as its case is written, and the packages must ship it.
  static const QSet<QString> kNotWritten = {QStringLiteral("rhoSimpleFoam"),         QStringLiteral("rhoPimpleFoam"),
                                            QStringLiteral("rhoCentralFoam"),        QStringLiteral("compressibleInterFoam"),
                                            QStringLiteral("driftFluxFoam"),         QStringLiteral("multiphaseEulerFoam")};
  const QJsonArray solvers =
      QJsonDocument::fromJson(readSource("src/cfdengine/solvers/solvers.json").toUtf8()).object().value(QStringLiteral("solvers")).toArray();
  EXPECT_FALSE(solvers.isEmpty());
  for (const QJsonValue &solver : solvers) {
    const QJsonObject definition = solver.toObject();
    const QString command = definition.value(QStringLiteral("executable")).toObject().value(QStringLiteral("esi")).toObject().value(QStringLiteral("cmd")).toString();
    if (!command.isEmpty() && !kNotWritten.contains(definition.value(QStringLiteral("id")).toString()))
      programs.insert(command);
  }
  return programs;
}

QStringList missing(const QSet<QString> &required, const QSet<QString> &shipped) {
  QStringList list;
  for (const QString &program : required) {
    if (!shipped.contains(program))
      list << program;
  }
  list.sort();
  return list;
}

} // namespace

// A program missing from a package fails only there ("Could not start splitMeshRegions:
// execve: No such file or directory" in the AppImage), never in a developer build, which
// runs an installed OpenFOAM: so each list is checked here
TEST(PackagingTest, ThePackagesShipEveryOpenFoamProgramStormRuns) {
  const QSet<QString> required = programsStormRuns();
  ASSERT_TRUE(required.contains(QStringLiteral("splitMeshRegions")));
  ASSERT_TRUE(required.contains(QStringLiteral("chtMultiRegionSimpleFoam")));
  ASSERT_FALSE(required.contains(QStringLiteral("rhoSimpleFoam")));

  const QSet<QString> onLinux = listed(readSource("packaging/package-linux.sh"), QRegularExpression(QStringLiteral(R"(\nOPENFOAM_PROGRAMS=\()")),
                                     QRegularExpression(QStringLiteral(R"(([A-Za-z0-9_]+))")));
  const QStringList fromLinux = missing(required, onLinux);
  EXPECT_TRUE(fromLinux.isEmpty()) << "add to OPENFOAM_PROGRAMS in packaging/package-linux.sh: " << fromLinux.join(' ').toStdString();

  const QString windowsScript = readSource("packaging/package-windows.ps1");
  const QRegularExpression quoted(QStringLiteral(R"('([A-Za-z0-9_]+)')"));
  QSet<QString> windows = listed(windowsScript, QRegularExpression(QStringLiteral(R"(\n\$OpenFoamPrograms\s*=\s*)")), quoted);
  // Import Mesh's converters are copied where the Windows build has them
  windows += listed(windowsScript, QRegularExpression(QStringLiteral(R"(\n\$OptionalOpenFoamPrograms\s*=\s*)")), quoted);
  const QStringList fromWindows = missing(required, windows);
  EXPECT_TRUE(fromWindows.isEmpty()) << "add to $OpenFoamPrograms in packaging/package-windows.ps1: " << fromWindows.join(' ').toStdString();
}
