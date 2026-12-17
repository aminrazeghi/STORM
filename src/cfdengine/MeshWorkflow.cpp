#include "WriteSettings.h"
#include "MeshWorkflow.h"
#include "PolyMeshFiles.h"
#include "PlaneSplit.h"

#include "CaseWriter.h"
#include "DictRenderer.h"
#include "CadOrientation.h"
#include "GeometryConverter.h"
#include "FoamEnvironment.h"
#include "FoamJobRunner.h"
#include "MeshParameters.h"
#include "ParameterFile.h"
#include "solvers/ParameterReferences.h"
#include "MeshImport.h"
#include "MeshRegionReport.h"
#include "../Logger.h"
#include "solvers/ForkAdapter.h"
#include "ProjectManager.h"
#include "StlFile.h"
#include "VtmReader.h"
#include "history/History.h"
#include "history/Operations.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QLocale>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QRegularExpression>

#include <atomic>
#include <thread>
#include <QSet>
#include <QTemporaryDir>
#include <QThread>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <utility>

namespace {

// Names in a sentence, at most `shown` of them and how many more: 42 parts by name crowd a
// checklist or a dialog, and the project tree lists them all
QString shortList(const QStringList &names, int shown = 5) {
  if (names.size() <= shown + 1)
    return names.join(QStringLiteral(", "));
  return QCoreApplication::translate("MeshWorkflow", "%1, and %2 more").arg(names.mid(0, shown).join(QStringLiteral(", "))).arg(names.size() - shown);
}


const QString kBlockMeshDict = QStringLiteral("system/blockMeshDict");
const QString kSnappyHexMeshDict = QStringLiteral("system/snappyHexMeshDict");
const QString kTriSurface = QStringLiteral("constant/triSurface");
const QString kMethodBlockMesh = QStringLiteral("blockMesh");
const QString kMethodSnappy = QStringLiteral("snappyHexMesh");
const QString kMethodCfMesh = QStringLiteral("cfMesh");
const QString kCfMeshDict = QStringLiteral("system/meshDict");
// The one surface cartesianMesh reads: every STL's surface, as ASCII
const QString kCfMeshSurface = QStringLiteral("constant/triSurface/cfMeshSurface.stl");
// Feature edges of each STL, as surfaceFeatureEdges and FMSToVTK write them
const QString kFeatureEdges = QStringLiteral("featureEdges");
const QString kPolyMesh = QStringLiteral("constant/polyMesh");
const QString kPolyMeshBackup = QStringLiteral("constant/polyMesh.beforeImport");
// A source file whose path OpenFOAM cannot read is converted from this copy
// A mesh file whose path OpenFOAM cannot read is converted from copies in the case
// of this name, with each file's extension: importing.msh, or importing.vrt and
// importing.cel of a STAR-CD set
const QString kImportCopy = QStringLiteral("importing");

void removeImportCopies(const QDir &caseDirectory) {
  for (const QString &copy : caseDirectory.entryList({kImportCopy, kImportCopy + QStringLiteral(".*")}, QDir::Files))
    QFile::remove(caseDirectory.filePath(copy));
}

// The converters' and utilities' names and options of OpenCFD's newest, until told which
// OpenFOAM is in use
const IForkAdapter &defaultFoamAdapter() {
  static const std::unique_ptr<IForkAdapter> adapter = IForkAdapter::create(FoamEnvironment::Variant::Esi);
  return *adapter;
}
// An STL's path may hold what OpenFOAM cannot read, so tools get these in the case
const QString kStlEditInput = QStringLiteral("stlEditing.in.stl");
const QString kStlEditOutput = QStringLiteral("stlEditing.out.stl");
const QString kStlBinaryInput = QStringLiteral("stlEditing.in.stlb");
// surfacePatch only reads constant/triSurface, and writes <name>_patched.stl beside it
const QString kStlSplitInput = QStringLiteral("constant/triSurface/stlEditing.stl");
const QString kStlSplitOutput = QStringLiteral("constant/triSurface/stlEditing_patched.stl");
// Its own name, so a surfacePatchDict the user keeps in the case is left alone
const QString kStlSplitDict = QStringLiteral("system/stlEditingSurfacePatchDict");
// surfaceSubset takes its dictionary as an argument; also named so a user's stays
const QString kStlSubsetDict = QStringLiteral("system/stlEditingSurfaceSubsetDict");
const QString kDecomposeParDict = QStringLiteral("system/decomposeParDict");
// Copies of the mesh each step left, each a small case the viewport can read
const QString kMeshSteps = QStringLiteral("meshSteps");
const QString kStepBlock = QStringLiteral("block");
const QString kViewCurrent = QStringLiteral("current");
const QStringList kSteps = {kStepBlock, QStringLiteral("castellated"), QStringLiteral("snapped"), QStringLiteral("layers")};

template <typename T> QVariantList toList(const std::array<T, 3> &values) {
  return {values[0], values[1], values[2]};
}

// From the note OpenFOAM writes in the owner file's header, which is plain text
// whatever the mesh's format
qint64 meshCells(const QString &caseDirectory) {
  QFile owner(QDir(caseDirectory).filePath(kPolyMesh + QStringLiteral("/owner")));
  if (!owner.open(QIODevice::ReadOnly))
    return 0;
  static const QRegularExpression note(QStringLiteral(R"(nCells:\s*(\d+))"));
  return note.match(QString::fromLatin1(owner.read(4096))).captured(1).toLongLong();
}

QStringList processorDirectories(const QString &caseDirectory) {
  return QDir(caseDirectory).entryList({QStringLiteral("processor*")}, QDir::Dirs | QDir::NoDotAndDotDot);
}

bool hasSerialMesh(const QString &caseDirectory) {
  return QFile::exists(QDir(caseDirectory).filePath(kPolyMesh + QStringLiteral("/boundary")));
}

// Where the case's mesh is, relative to the case: in constant, or only in processor*
QStringList meshDirectories(const QString &caseDirectory) {
  if (hasSerialMesh(caseDirectory))
    return {kPolyMesh};
  QStringList directories;
  for (const QString &processor : processorDirectories(caseDirectory)) {
    const QString directory = processor + QLatin1Char('/') + kPolyMesh;
    if (QFile::exists(QDir(caseDirectory).filePath(directory + QStringLiteral("/boundary"))))
      directories << directory;
  }
  return directories;
}

qint64 totalMeshCells(const QString &caseDirectory) {
  qint64 cells = 0;
  static const QRegularExpression note(QStringLiteral(R"(nCells:\s*(\d+))"));
  for (const QString &directory : meshDirectories(caseDirectory)) {
    QFile owner(QDir(caseDirectory).filePath(directory + QStringLiteral("/owner")));
    if (owner.open(QIODevice::ReadOnly))
      cells += note.match(QString::fromLatin1(owner.read(4096))).captured(1).toLongLong();
  }
  return cells;
}

// A split mesh's region's polyMesh directories: constant/<region>/polyMesh, or each
// processor's while decomposed
QStringList regionMeshDirectories(const QString &caseDirectory, const QString &region) {
  const QDir directory(caseDirectory);
  const QString serial = QStringLiteral("constant/") + region + QStringLiteral("/polyMesh");
  if (directory.exists(serial + QStringLiteral("/boundary")))
    return {serial};
  QStringList directories;
  for (const QString &processor : directory.entryList({QStringLiteral("processor*")}, QDir::Dirs | QDir::NoDotAndDotDot)) {
    const QString path = processor + QLatin1Char('/') + serial;
    if (directory.exists(path + QStringLiteral("/boundary")))
      directories << path;
  }
  return directories;
}

// The faces of each patch in the mesh's boundary files, or nothing if there are none
QMap<QString, qint64> meshPatches(const QString &caseDirectory) {
  QMap<QString, qint64> patches;
  static const QRegularExpression patch(QStringLiteral(R"(^\s*(\S+)\s*\{[^{}]*?\bnFaces\s+(\d+)\s*;)"),
                                        QRegularExpression::MultilineOption);
  for (const QString &directory : meshDirectories(caseDirectory)) {
    QFile file(QDir(caseDirectory).filePath(directory + QStringLiteral("/boundary")));
    if (!file.open(QIODevice::ReadOnly))
      continue;
    const QString text = QString::fromLatin1(file.readAll());
    for (auto it = patch.globalMatch(text); it.hasNext();) {
      const QRegularExpressionMatch match = it.next();
      patches[match.captured(1)] += match.captured(2).toLongLong();
    }
  }
  return patches;
}

// The type of each patch in the mesh's boundary files
QMap<QString, QString> meshPatchTypes(const QString &caseDirectory) {
  QMap<QString, QString> types;
  static const QRegularExpression patch(QStringLiteral(R"(^\s*(\S+)\s*\{[^{}]*?\btype\s+(\w+)\s*;)"),
                                        QRegularExpression::MultilineOption);
  for (const QString &directory : meshDirectories(caseDirectory)) {
    QFile file(QDir(caseDirectory).filePath(directory + QStringLiteral("/boundary")));
    if (!file.open(QIODevice::ReadOnly))
      continue;
    const QString text = QString::fromLatin1(file.readAll());
    for (auto it = patch.globalMatch(text); it.hasNext();) {
      const QRegularExpressionMatch match = it.next();
      types.insert(match.captured(1), match.captured(2));
    }
  }
  return types;
}

bool copyDirectory(const QString &from, const QString &to) {
  if (!QDir().mkpath(to))
    return false;
  const QDir source(from);
  for (const QFileInfo &entry : source.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
    const QString target = QDir(to).filePath(entry.fileName());
    if (entry.isDir() ? !copyDirectory(entry.filePath(), target) : !QFile::copy(entry.filePath(), target))
      return false;
  }
  return true;
}

// What keeps a surface from being closed, for a sentence about it
QString closureProblem(const StlClosure &closure) {
  if (closure.triangles == 0)
    return QCoreApplication::translate("MeshWorkflow", "it has no triangles");
  QStringList problems;
  if (closure.openEdges > 0)
    problems << QCoreApplication::translate("MeshWorkflow", "%n open edge(s)", nullptr, closure.openEdges);
  if (closure.nonManifoldEdges > 0)
    problems << QCoreApplication::translate("MeshWorkflow", "%n edge(s) shared by more than two faces", nullptr, closure.nonManifoldEdges);
  if (closure.misorientedEdges > 0)
    problems << QCoreApplication::translate("MeshWorkflow", "%n edge(s) with faces turned the wrong way", nullptr, closure.misorientedEdges);
  return problems.join(QStringLiteral(", "));
}

// What a failed program said, so the message is more than an exit code
QString failureReason(const QString &logFile) {
  QFile file(logFile);
  if (!file.open(QIODevice::ReadOnly))
    return {};
  const QStringList lines = QString::fromLocal8Bit(file.readAll()).split(QLatin1Char('\n'));
  QStringList reason;
  for (int i = 0; i < lines.size(); ++i) {
    if (!lines[i].contains(QLatin1String("FOAM FATAL")))
      continue;
    for (int j = i + 1; j < lines.size() && reason.size() < 4; ++j) {
      const QString line = lines[j].trimmed();
      if (line.startsWith(QLatin1String("From ")) || (line.isEmpty() && !reason.isEmpty()))
        break;
      if (!line.isEmpty())
        reason << line;
    }
    return reason.join(QLatin1Char(' '));
  }
  // A program that could not start at all, such as a missing library. The log also
  // holds the runner's own status lines, which only repeat the exit code.
  for (int i = lines.size() - 1; i >= 0; --i) {
    const QString line = lines[i].trimmed();
    if (!line.isEmpty() && !line.startsWith(QLatin1String("[error]")) && !line.startsWith(QStringLiteral("───")))
      return line;
  }
  return {};
}

} // namespace

MeshWorkflow::MeshWorkflow(ProjectManager *project, FoamJobRunner *runner, QObject *parent)
    : QObject(parent), m_project(project), m_runner(runner) {
  connect(m_project, &ProjectManager::projectOpened, this, &MeshWorkflow::onProjectOpened);
  connect(m_runner, &FoamJobRunner::stateChanged, this, &MeshWorkflow::onJobStateChanged);
  // Settings given by expressions took new values with their parameters
  connect(m_project, &ProjectManager::meshSettingsFollowed, this, [this] {
    emit domainChanged();
    emit cfMeshChanged();
    emit availabilityChanged();
  });
  // The automatic location and the checks of the location follow the domain
  connect(this, &MeshWorkflow::domainChanged, this, &MeshWorkflow::snappyChanged);
  connect(this, &MeshWorkflow::meshReady, this, &MeshWorkflow::patchMergingChanged);
  connect(this, &MeshWorkflow::meshCleared, this, &MeshWorkflow::patchMergingChanged);
  connect(this, &MeshWorkflow::regionReportChanged, this, &MeshWorkflow::patchMergingChanged);
  connect(this, &MeshWorkflow::availabilityChanged, this, &MeshWorkflow::snappyChanged);
  connect(this, &MeshWorkflow::stlChanged, this, &MeshWorkflow::snappyChanged);
  connect(this, &MeshWorkflow::stlChanged, this, &MeshWorkflow::snappySurfacesChanged);
  // A viewport reports an STL's bounds before the project has stored the file
  connect(m_project, &ProjectManager::geometryChanged, this, &MeshWorkflow::snappyChanged);
  connect(m_project, &ProjectManager::geometryChanged, this, &MeshWorkflow::snappySurfacesChanged);
  connect(m_project, &ProjectManager::geometryChanged, this, &MeshWorkflow::stlPatchesChanged);
  connect(this, &MeshWorkflow::snappyChanged, this, &MeshWorkflow::snappyPatchesChanged);
  connect(this, &MeshWorkflow::stlPatchesChanged, this, &MeshWorkflow::snappyPatchesChanged);
  connect(this, &MeshWorkflow::domainChanged, this, &MeshWorkflow::snappyPatchesChanged);
  connect(this, &MeshWorkflow::availabilityChanged, this, &MeshWorkflow::cfMeshChanged);
  connect(this, &MeshWorkflow::stlChanged, this, &MeshWorkflow::cfMeshChanged);
  connect(this, &MeshWorkflow::stlPatchesChanged, this, &MeshWorkflow::cfMeshChanged);
  connect(m_project, &ProjectManager::geometryChanged, this, &MeshWorkflow::cfMeshChanged);
  // An imported mesh turns off each method's tools
  connect(this, &MeshWorkflow::availabilityChanged, this, &MeshWorkflow::meshingMethodChanged);
  connect(this, &MeshWorkflow::meshingMethodChanged, this, &MeshWorkflow::meshingBlockedReasonChanged);
  connect(this, &MeshWorkflow::stlChanged, this, &MeshWorkflow::stlPartsChanged);
  connect(this, &MeshWorkflow::stlEdited, this, &MeshWorkflow::stlPartsChanged);
  connect(this, &MeshWorkflow::stlPatchesChanged, this, &MeshWorkflow::stlPartsChanged);
  connect(this, &MeshWorkflow::snappyChanged, this, &MeshWorkflow::meshingBlockedReasonChanged);
  connect(this, &MeshWorkflow::cfMeshChanged, this, &MeshWorkflow::meshingBlockedReasonChanged);
  connect(this, &MeshWorkflow::availabilityChanged, this, &MeshWorkflow::stepLabelChanged);
  connect(m_runner, &FoamJobRunner::outputReceived, this, &MeshWorkflow::onJobOutput);
  for (auto changed : {&MeshWorkflow::meshingBlockedReasonChanged, &MeshWorkflow::availabilityChanged,
                       &MeshWorkflow::domainChanged, &MeshWorkflow::checkReportChanged, &MeshWorkflow::stlChanged})
    connect(this, changed, this, &MeshWorkflow::readinessChanged);
  connect(m_project, &ProjectManager::geometryChanged, this, &MeshWorkflow::readinessChanged);
  connect(m_project, &ProjectManager::cadChanged, this, &MeshWorkflow::readinessChanged);
  // Queued: the import's operation ends first, so the turn is an operation of its own
  connect(m_project, &ProjectManager::cadImported, this, &MeshWorkflow::turnImportedCad, Qt::QueuedConnection);
  connect(this, &MeshWorkflow::availabilityChanged, this, [this] {
    if (!isBusy() && !m_pendingTurns.isEmpty())
      QMetaObject::invokeMethod(this, [this] {
        if (!isBusy() && !m_pendingTurns.isEmpty())
          turnImportedCad(m_pendingTurns.takeFirst());
      }, Qt::QueuedConnection);
  });
  // What meshing reads: its surfaces, patches, and checks
  for (auto changed : {&MeshWorkflow::snappySurfacesChanged, &MeshWorkflow::snappyPatchesChanged,
                       &MeshWorkflow::snappyChanged, &MeshWorkflow::cfMeshChanged, &MeshWorkflow::readinessChanged})
    connect(m_project, &ProjectManager::suppressionChanged, this, changed);
  for (auto changed : {&ProjectManager::geometryChanged, &ProjectManager::cadChanged})
    connect(m_project, changed, this, &MeshWorkflow::refreshGeometryColors);
  connect(this, &MeshWorkflow::snappyChanged, this, &MeshWorkflow::refreshGeometryColors);
  connect(m_project, &ProjectManager::projectOpened, this, &MeshWorkflow::refreshGeometryColors);
  // Before QML's bindings, which connect later, read it again
  connect(this, &MeshWorkflow::snappyPatchesChanged, this, [this] { m_shownSnappyPatches.reset(); });
  // Queued, so an import has finished (and the units question opened) first
  connect(m_project, &ProjectManager::geometryChanged, this, &MeshWorkflow::convertBinaryStls, Qt::QueuedConnection);
  connect(m_project, &ProjectManager::projectOpened, this, &MeshWorkflow::convertBinaryStls, Qt::QueuedConnection);
  // A geometry's region needs its STL for its point, and goes with the geometry
  for (auto changed : {&ProjectManager::geometryChanged, &ProjectManager::cadChanged})
    connect(m_project, changed, this, &MeshWorkflow::updateGeometryRegions, Qt::QueuedConnection);
  connect(m_project, &ProjectManager::exampleCreated, this, [this](const QString &mesh) {
    if (mesh == kMethodSnappy) {
      m_exampleMeshWaiting = true;
      emit availabilityChanged();
      startExampleMesh();
    } else if (mesh == QLatin1String("import")) {
      // The example's mesh file, converted, then checked as a made mesh is
      const QVariantMap spec = m_project->exampleMeshImport();
      m_checkAfterImport = true;
      m_importPatchNames.clear();
      const QVariantMap names = spec.value(QStringLiteral("patchNames")).toMap();
      for (auto it = names.cbegin(); it != names.cend(); ++it)
        m_importPatchNames.insert(it.key(), it.value().toString());
      importMesh(spec.value(QStringLiteral("format")).toString(), spec.value(QStringLiteral("file")).toString(),
                 spec.value(QStringLiteral("scale"), 1.0).toDouble());
      if (m_step != Step::ImportMesh) {
        m_checkAfterImport = false;
        m_importPatchNames.clear();
      }
    }
  });
  // Another project ends the wait; created ones send exampleCreated after this
  connect(m_project, &ProjectManager::projectOpened, this, [this] {
    if (std::exchange(m_exampleMeshWaiting, false))
      emit availabilityChanged();
  });
}

MeshWorkflow::~MeshWorkflow() {
  // The extraction's thread writes into its result and directory until it ends
  if (m_cadThread)
    m_cadThread->wait();
  // Each check posts its result to this object
  m_closurePool.waitForDone();
}

QVariantMap MeshWorkflow::domain() const {
  const BlockMeshSettings &settings = m_project->caseModel().blockMesh;
  if (!settings.hasDomain)
    return {};
  QVariantList patches;
  for (const QString &patch : settings.patches)
    patches.append(patch);
  return {{QStringLiteral("min"), toList(settings.min)},
          {QStringLiteral("max"), toList(settings.max)},
          {QStringLiteral("cells"), toList(settings.cells)},
          {QStringLiteral("grading"), toList(settings.grading)},
          {QStringLiteral("patches"), patches}};
}

int MeshWorkflow::autosizePercent() const { return m_project->caseModel().blockMesh.autosizePercent; }

void MeshWorkflow::setAutosizePercent(int percent) {
  if (percent == autosizePercent() || percent < 0)
    return;
  BlockMeshSettings settings = m_project->caseModel().blockMesh;
  settings.autosizePercent = percent;
  m_project->setBlockMesh(settings);
  emit autosizePercentChanged();
}

QString MeshWorkflow::domainError() const {
  const BlockMeshSettings &settings = m_project->caseModel().blockMesh;
  if (!settings.hasDomain)
    return {};
  if (const QString problem = MeshParameters::problem(m_project->caseModel(), kMethodBlockMesh); !problem.isEmpty())
    return problem;
  return settings.validationError();
}

QVariantMap MeshWorkflow::preview() const {
  const BlockMeshSettings &settings = m_project->caseModel().blockMesh;
  if (!settings.hasDomain || !settings.validationError().isEmpty() || m_project->caseModel().importedMesh.exists())
    return {};
  QVariantMap preview;
  const char *const axes[] = {"x", "y", "z"};
  for (int axis = 0; axis < 3; ++axis) {
    QVariantList positions;
    for (const double position : settings.segmentPositions(axis))
      positions.append(position);
    preview[QLatin1String(axes[axis])] = positions;
  }
  preview[QStringLiteral("patches")] = domain().value(QStringLiteral("patches"));
  return preview;
}

QString MeshWorkflow::blockedReason() const {
  if (m_project->caseModel().importedMesh.exists())
    return tr("The mesh is imported. Remove it to generate one.");
  if (m_selectedStl.isEmpty())
    return tr("Import an STL first: its bounds set the domain.");
  if (!m_project->hasCase())
    return tr("Create or open a project with an OpenFOAM case.");
  return domainError();
}

bool MeshWorkflow::hasMesh() const {
  return m_project->hasCase() && !meshDirectories(m_project->caseDirectory()).isEmpty();
}

bool MeshWorkflow::hasSnappyMesh() const {
  return hasMesh() && !m_project->caseModel().importedMesh.exists() && meshMethod() == kMethodSnappy;
}

bool MeshWorkflow::meshDecomposed() const {
  return m_project->hasCase() && !hasSerialMesh(m_project->caseDirectory()) && hasMesh();
}

QString MeshWorkflow::meshCopy(const QString &step) const {
  return QDir(m_project->caseDirectory()).filePath(kMeshSteps + QLatin1Char('/') + step);
}

QVariantList MeshWorkflow::snappySteps() const {
  const QStringList labels = {tr("Block Mesh"), tr("Castellate"), tr("Snap"), tr("Add Layers")};
  QVariantList steps;
  if (!m_project->hasCase())
    return steps;
  for (int i = 0; i < kSteps.size(); ++i) {
    const bool done = QDir(meshCopy(kSteps[i])).exists();
    if (kSteps[i] == kSteps.last() && !m_project->caseModel().snappy.usesLayers() && !done)
      continue;
    steps.append(QVariantMap{{QStringLiteral("id"), kSteps[i]},
                             {QStringLiteral("label"), labels[i]},
                             {QStringLiteral("done"), done},
                             {QStringLiteral("available"), i == 0 || QDir(meshCopy(kSteps[i - 1])).exists()}});
  }
  return steps;
}

QVariantList MeshWorkflow::meshViews() const {
  QVariantList views;
  if (!m_project->hasCase())
    return views;
  const auto view = [](const QString &id, const QString &label) {
    return QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("label"), label}};
  };
  if (m_project->caseModel().importedMesh.exists())
    return hasMesh() ? QVariantList{view(kViewCurrent, tr("Imported"))} : views;

  const QStringList labels = {tr("Block"), tr("Castellated"), tr("Snapped"), tr("Layers")};
  for (int i = 0; i < kSteps.size(); ++i) {
    if (QDir(meshCopy(kSteps[i])).exists())
      views.append(view(kSteps[i], labels[i]));
  }
  // The last step's copy already is the case's mesh, until the steps are merged
  if (hasSnappyMesh() && !canMergeSteps())
    views.append(view(kViewCurrent, tr("Snappy")));
  else if (views.isEmpty() && hasMesh())
    views.append(view(kViewCurrent, tr("Block")));
  return views;
}

bool MeshWorkflow::canMergeSteps() const {
  if (!m_project->hasCase())
    return false;
  for (const QString &step : kSteps.mid(1)) {
    if (QDir(meshCopy(step)).exists())
      return true;
  }
  return false;
}

void MeshWorkflow::announceMesh(const QString &view) {
  m_shownMeshView = view;
  emit meshReady(view == kViewCurrent ? m_project->caseDirectory() : meshCopy(view));
  emit availabilityChanged();
}

void MeshWorkflow::showMeshView(const QString &id) {
  for (const QVariant &view : meshViews()) {
    if (view.toMap().value(QStringLiteral("id")).toString() == id) {
      announceMesh(id);
      return;
    }
  }
}

bool MeshWorkflow::keepMeshCopy(const QString &step) {
  const QDir caseDirectory(m_project->caseDirectory());
  const QDir copy(meshCopy(step));
  QDir(copy).removeRecursively();
  const bool kept = copyDirectory(caseDirectory.filePath(kPolyMesh), copy.filePath(kPolyMesh)) && copy.mkpath(QStringLiteral("system")) &&
                    QFile::copy(caseDirectory.filePath(QStringLiteral("system/controlDict")), copy.filePath(QStringLiteral("system/controlDict"))) &&
                    QFile::copy(caseDirectory.filePath(QStringLiteral("case.foam")), copy.filePath(QStringLiteral("case.foam")));
  if (!kept)
    emit errorOccurred(tr("Cannot keep a copy of the mesh in %1").arg(copy.path()));
  return kept;
}

bool MeshWorkflow::restoreMeshCopy(const QString &step) {
  const QDir caseDirectory(m_project->caseDirectory());
  const QString target = caseDirectory.filePath(kPolyMesh);
  QDir(target).removeRecursively();
  if (copyDirectory(QDir(meshCopy(step)).filePath(kPolyMesh), target))
    return true;
  emit errorOccurred(tr("Cannot restore the mesh from %1").arg(meshCopy(step)));
  return false;
}

void MeshWorkflow::removeMeshCopies(const QStringList &steps) {
  for (const QString &step : steps)
    QDir(meshCopy(step)).removeRecursively();
  QDir(m_project->caseDirectory()).rmdir(kMeshSteps);
}

void MeshWorkflow::removeProcessorDirectories() {
  const QDir caseDirectory(m_project->caseDirectory());
  for (const QString &processor : processorDirectories(caseDirectory.path()))
    QDir(caseDirectory.filePath(processor)).removeRecursively();
}

QVariantMap MeshWorkflow::importedMesh() const {
  const ImportedMesh &mesh = m_project->caseModel().importedMesh;
  if (!mesh.exists())
    return {};
  const MeshImport::Format *format = MeshImport::format(mesh.format);
  return {{QStringLiteral("file"), mesh.file},
          {QStringLiteral("scale"), mesh.scale},
          {QStringLiteral("format"), mesh.format},
          {QStringLiteral("formatLabel"), format ? format->label : mesh.format}};
}

QString MeshWorkflow::meshMethod() const {
  const QString &method = m_project->caseModel().meshMethod;
  return method.isEmpty() ? kMethodBlockMesh : method;
}

QVariantMap MeshWorkflow::snappy() const {
  const CaseModel &model = m_project->caseModel();
  const SnappySettings &settings = model.snappy;
  return {{QStringLiteral("hasLocation"), settings.hasLocation},
          {QStringLiteral("location"), toList(settings.effectiveLocation(model.blockMesh))},
          {QStringLiteral("surfaceLevelMin"), settings.surfaceLevelMin},
          {QStringLiteral("surfaceLevelMax"), settings.surfaceLevelMax},
          {QStringLiteral("extractFeatures"), settings.extractFeatures},
          {QStringLiteral("featureAngle"), settings.featureAngle},
          {QStringLiteral("featureLevel"), settings.featureLevel},
          {QStringLiteral("featureOpenEdges"), settings.featureOpenEdges},
          {QStringLiteral("featureNonManifoldEdges"), settings.featureNonManifoldEdges},
          {QStringLiteral("featureMinLength"), settings.featureMinLength},
          {QStringLiteral("featureMinEdges"), settings.featureMinEdges},
          {QStringLiteral("cellsBetweenLevels"), settings.cellsBetweenLevels},
          {QStringLiteral("hasRegion"), settings.hasRegion},
          {QStringLiteral("regionMin"), toList(settings.regionMin)},
          {QStringLiteral("regionMax"), toList(settings.regionMax)},
          {QStringLiteral("regionLevel"), settings.regionLevel},
          {QStringLiteral("addLayers"), settings.addLayers},
          {QStringLiteral("usesLayers"), settings.usesLayers()},
          {QStringLiteral("layers"), settings.layers},
          {QStringLiteral("expansionRatio"), settings.expansionRatio},
          {QStringLiteral("finalLayerThickness"), settings.finalLayerThickness},
          {QStringLiteral("minThickness"), settings.minThickness},
          {QStringLiteral("processors"), settings.processors},
          {QStringLiteral("reconstruct"), settings.reconstruct},
          {QStringLiteral("separateSteps"), settings.separateSteps}};
}

QStringList MeshWorkflow::surfaceNames(const QStringList &stlFiles, const BlockMeshSettings &domain) {
  QSet<QString> taken;
  for (const QString &patch : domain.patches)
    taken.insert(patch);
  QStringList names;
  static const QRegularExpression unusable(QStringLiteral("[^A-Za-z0-9_]"));
  for (const QString &file : stlFiles) {
    QString base = QFileInfo(file).completeBaseName().replace(unusable, QStringLiteral("_"));
    if (base.isEmpty() || base[0].isDigit())
      base.prepend(QStringLiteral("stl_"));
    QString name = base;
    for (int number = 2; taken.contains(name); ++number)
      name = base + QLatin1Char('_') + QString::number(number);
    taken.insert(name);
    names << name;
  }
  return names;
}

QVariantList MeshWorkflow::stlPatches() const {
  QVariantList list;
  const auto &byStl = m_project->caseModel().stlPatches;
  for (auto it = byStl.cbegin(); it != byStl.cend(); ++it) {
    for (const StlPatch &patch : it.value())
      list.append(QVariantMap{{QStringLiteral("stl"), it.key()},
                              {QStringLiteral("name"), patch.name},
                              {QStringLiteral("type"), patch.type},
                              {QStringLiteral("parts"), patch.parts},
                              {QStringLiteral("rest"), patch.rest}});
  }
  return list;
}

QString MeshWorkflow::stlPatchType(const QString &name) const {
  return StlPatch::typeFromName(name);
}

QVariantMap MeshWorkflow::patchTypes() const {
  QVariantMap types;
  // The mesh says what is a wall, but inlets and outlets are all "patch" to it
  if (m_project->hasCase()) {
    const QMap<QString, QString> mesh = meshPatchTypes(m_project->caseDirectory());
    for (auto it = mesh.cbegin(); it != mesh.cend(); ++it) {
      if (it.value() == QLatin1String("wall") || it.value() == QLatin1String("empty"))
        types[it.key()] = it.value();
      else if (it.value().startsWith(QLatin1String("symmetry")))
        types[it.key()] = QStringLiteral("symmetry");
      else
        types[it.key()] = StlPatch::typeFromName(it.key());
    }
  }
  for (const QString &name : m_project->caseModel().blockMesh.patches) {
    if (!types.contains(name))
      types[name] = StlPatch::typeFromName(name);
  }
  // Their own types, which the mesh may not have caught up with
  const auto &byStl = m_project->caseModel().stlPatches;
  for (auto it = byStl.cbegin(); it != byStl.cend(); ++it) {
    for (const StlPatch &patch : it.value())
      types[patch.name] = patch.type;
  }
  return types;
}

QStringList MeshWorkflow::meshPatchNames() const {
  QStringList names;
  if (!m_project->hasCase())
    return names;
  // A decomposed mesh's processor boundaries are not patches of the case
  for (const QString &name : meshPatchTypes(m_project->caseDirectory()).keys()) {
    if (!name.startsWith(QLatin1String("procBoundary")))
      names << name;
  }
  return names;
}

bool MeshWorkflow::writeTriSurface(const QString &file, const QString &surface, const QVector<StlPatch> &patches, QString *error) {
  QDir caseDirectory(m_project->caseDirectory());
  if (!caseDirectory.mkpath(kTriSurface)) {
    *error = tr("Cannot create %1").arg(caseDirectory.filePath(kTriSurface));
    return false;
  }
  const QString copy = caseDirectory.filePath(kTriSurface + QLatin1Char('/') + surface + QStringLiteral(".stl"));
  if (!patches.isEmpty())
    return writeStlWithPatches(file, copy, patches, error);
  QFile::remove(copy);
  if (!QFile::copy(file, copy)) {
    *error = tr("Cannot copy %1 into the case.").arg(file);
    return false;
  }
  return true;
}

QString MeshWorkflow::stlPatchNameProblem(const QString &id, const QString &name, const QVector<StlPatch> &others) const {
  static const QRegularExpression valid(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
  if (!valid.match(name).hasMatch())
    return tr("\"%1\" cannot name a patch: use letters, digits, and _, starting with a letter or _.").arg(name);
  const CaseModel &model = m_project->caseModel();
  // Each of these would end up as one patch with what is already of that name
  if (std::find(model.blockMesh.patches.cbegin(), model.blockMesh.patches.cend(), name) != model.blockMesh.patches.cend())
    return tr("The block already has a patch named %1.").arg(name);
  for (const StlPatch &patch : others) {
    if (patch.name == name)
      return tr("%1 already has a patch named %2.").arg(id, name);
  }
  // A suppressed STL is not meshed, so its names are free (generating refuses a clash
  // should it be unsuppressed, snappyBlockedReason)
  for (auto it = model.stlPatches.cbegin(); it != model.stlPatches.cend(); ++it) {
    if (it.key() == id || m_project->isSuppressed(it.key()))
      continue;
    for (const StlPatch &patch : it.value()) {
      if (patch.name == name)
        return tr("%1 already has a patch named %2.").arg(it.key(), name);
    }
  }
  const QStringList files = m_project->meshedGeometryFiles();
  const QStringList names = surfaceNames(files, model.blockMesh);
  const QString file = stlFile(id);
  for (int i = 0; i < files.size(); ++i) {
    if (names[i] == name && files[i] != file)
      return tr("%1 is the name of another STL's surface.").arg(name);
  }
  return {};
}

QVector<StlPatch> MeshWorkflow::withRest(const QString &id, const QVector<StlPatch> &patches) const {
  QVector<StlPatch> result;
  StlPatch rest;
  rest.rest = true;
  rest.type = QStringLiteral("wall");
  QStringList taken;
  for (const StlPatch &patch : patches) {
    if (patch.rest) {
      rest.name = patch.name;
      rest.type = patch.type;
    } else if (!patch.parts.isEmpty()) {
      result.append(patch);
      taken += patch.parts;
    }
  }
  // With no patches of its own, the STL goes back to being its parts
  if (result.isEmpty())
    return {};
  const QString file = stlFile(id);
  for (const QString &part : stlPartNames(file)) {
    if (!taken.contains(part))
      rest.parts << part;
  }
  if (rest.parts.isEmpty())
    return result;
  if (rest.name.isEmpty()) {
    const QStringList files = m_project->geometryFiles();
    const int index = files.indexOf(file);
    const QString base = (index >= 0 ? surfaceNames(files, m_project->caseModel().blockMesh)[index] : id) + QStringLiteral("_rest");
    rest.name = base;
    for (int number = 2; !stlPatchNameProblem(id, rest.name, result).isEmpty(); ++number)
      rest.name = base + QLatin1Char('_') + QString::number(number);
  }
  result.append(rest);
  return result;
}

bool MeshWorkflow::replaceStlPatches(const QString &id, const QVector<StlPatch> &patches) {
  const QStringList files = m_project->geometryFiles();
  const int index = files.indexOf(stlFile(id));
  if (index < 0)
    return false;
  const QVector<StlPatch> complete = withRest(id, patches);
  QString error;
  if (!writeTriSurface(files[index], surfaceNames(files, m_project->caseModel().blockMesh)[index], complete, &error)) {
    emit errorOccurred(error);
    return false;
  }
  m_project->setStlPatches(id, complete);
  m_project->saveProject();
  emit stlPatchesChanged();
  return true;
}

bool MeshWorkflow::applyCreateStlPatch(const QString &id, const QString &name, const QStringList &parts) {
  if (isBusy() || !m_project->hasCase())
    return false;
  const auto refuse = [this](const QString &message) {
    emit errorOccurred(message);
    return false;
  };
  const QString file = stlFile(id);
  if (file.isEmpty())
    return refuse(tr("The project has no STL named %1.").arg(id));
  if (parts.isEmpty())
    return refuse(tr("Select the surfaces for the patch first."));
  if (const QString problem = stlPatchNameProblem(id, name, {}); !problem.isEmpty())
    return refuse(problem);
  const QStringList inFile = stlPartNames(file);
  for (const QString &part : parts) {
    if (!inFile.contains(part))
      return refuse(tr("%1 has no part named %2.").arg(id, part));
  }

  QVector<StlPatch> patches = m_project->caseModel().stlPatches.value(id);
  for (StlPatch &patch : patches) {
    for (const QString &part : parts)
      patch.parts.removeAll(part);
  }
  const auto existing = std::find_if(patches.begin(), patches.end(), [&name](const StlPatch &patch) { return patch.name == name; });
  if (existing != patches.end()) {
    existing->parts += parts;
  } else {
    StlPatch patch;
    patch.name = name;
    patch.type = StlPatch::typeFromName(name);
    patch.parts = parts;
    patches.append(patch);
  }
  return replaceStlPatches(id, patches);
}

QVariantMap MeshWorkflow::stlParts() const {
  QVariantMap parts;
  // stlBlockNames keeps what it read while a file is unchanged
  for (const QString &file : m_project->geometryFiles())
    parts.insert(QFileInfo(file).completeBaseName(), stlPartNames(file));
  return parts;
}

bool MeshWorkflow::applyRenameStlPart(const QString &id, const QString &part, const QString &newName) {
  if (isBusy() || !m_project->hasCase())
    return false;
  if (part == newName)
    return true;
  static const QRegularExpression valid(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
  if (!valid.match(newName).hasMatch()) {
    emit errorOccurred(tr("\"%1\" cannot name a part: use letters, digits, and _, starting with a letter or _.").arg(newName));
    return false;
  }
  const QString file = stlFile(id);
  if (file.isEmpty())
    return false;
  if (stlPartNames(file).contains(newName)) {
    emit errorOccurred(tr("%1 already has a part named %2.").arg(id, newName));
    return false;
  }
  QString error;
  if (!renameStlSolid(file, part, newName, &error)) {
    emit errorOccurred(error);
    return false;
  }
  // Its patches name parts, and a part renamed stays in its patch
  QVector<StlPatch> patches = m_project->caseModel().stlPatches.value(id);
  bool inPatch = false;
  for (StlPatch &patch : patches) {
    for (QString &name : patch.parts) {
      if (name == part) {
        name = newName;
        inPatch = true;
      }
    }
  }
  if (inPatch)
    replaceStlPatches(id, patches);
  Logger::info(QStringLiteral("Part %1 of %2 renamed to %3").arg(part, id, newName));
  emit stlEdited(file);
  emit cfMeshChanged();
  return true;
}

bool MeshWorkflow::applyRenameMeshPatch(const QString &name, const QString &newName) {
  if (isBusy() || !m_project->hasCase() || !hasMesh())
    return false;
  if (name == newName)
    return true;
  // A split mesh's patch is <region>/<patch>, and is renamed in that region's mesh
  const QString region = name.contains(QLatin1Char('/')) ? name.section(QLatin1Char('/'), 0, 0) : QString();
  const QString patch = region.isEmpty() ? name : name.section(QLatin1Char('/'), 1);
  QString wanted = newName.trimmed();
  if (!region.isEmpty() && wanted.startsWith(region + QLatin1Char('/')))
    wanted = wanted.mid(region.size() + 1);
  if (patch == wanted)
    return true;
  static const QRegularExpression valid(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
  if (!valid.match(wanted).hasMatch()) {
    emit errorOccurred(tr("\"%1\" cannot name a patch: use letters, digits, and _, starting with a letter or _.").arg(wanted));
    return false;
  }
  const QString caseDirectory = m_project->caseDirectory();
  const QStringList directories = region.isEmpty() ? meshDirectories(caseDirectory) : regionMeshDirectories(caseDirectory, region);
  // Every patch of those boundary files, with its type
  static const QRegularExpression block(QStringLiteral(R"(^\s*(\S+)\s*\{[^{}]*?\btype\s+(\w+)\s*;)"), QRegularExpression::MultilineOption);
  QMap<QString, QString> existing;
  QMap<QString, QString> texts;
  for (const QString &directory : directories) {
    const QString relative = directory + QStringLiteral("/boundary");
    QFile file(QDir(caseDirectory).filePath(relative));
    if (!file.open(QIODevice::ReadOnly)) {
      emit errorOccurred(tr("Cannot read %1.").arg(file.fileName()));
      return false;
    }
    texts.insert(relative, QString::fromLatin1(file.readAll()));
    for (auto it = block.globalMatch(texts[relative]); it.hasNext();) {
      const QRegularExpressionMatch match = it.next();
      existing.insert(match.captured(1), match.captured(2));
    }
  }
  if (!existing.contains(patch))
    return false;
  if (existing.contains(wanted)) {
    emit errorOccurred(region.isEmpty() ? tr("The mesh already has a patch named %1.").arg(wanted)
                                        : tr("The region %1 already has a patch named %2.").arg(region, wanted));
    return false;
  }
  // An interface's two sides name each other (mappedWall's samplePatch)
  if (existing.value(patch).startsWith(QLatin1String("mapped"))) {
    emit errorOccurred(tr("%1 is an interface between regions, and keeps its name: its other side refers to it.").arg(patch));
    return false;
  }
  // A patch's name is the word before its dictionary
  const QRegularExpression entry(QStringLiteral("^(\\s*)") + QRegularExpression::escape(patch) + QStringLiteral("(\\s*\\{)"),
                                 QRegularExpression::MultilineOption);
  QMap<QString, QString> rewritten;
  for (auto it = texts.cbegin(); it != texts.cend(); ++it) {
    QString text = it.value();
    int count = 0;
    for (auto match = entry.globalMatch(text); match.hasNext(); match.next())
      ++count;
    // A processor's file may lack a patch with no faces there; more than one is not a boundary file
    if (count > 1) {
      emit errorOccurred(tr("%1 names %2 more than once, so it was left alone.").arg(it.key(), patch));
      return false;
    }
    if (count == 1)
      rewritten.insert(it.key(), text.replace(entry, QStringLiteral("\\1") + wanted + QStringLiteral("\\2")));
  }
  if (rewritten.isEmpty())
    return false;
  // The run's saved times first: their fields name the patch too, and a field that
  // cannot be renamed leaves the mesh as it was
  int fields = 0;
  QString fieldError;
  if (!PolyMeshFiles::renamePatchInTimes(caseDirectory, region, patch, wanted, &fields, &fieldError)) {
    emit errorOccurred(fieldError);
    return false;
  }
  if (fields > 0)
    Logger::info(QStringLiteral("%1 renamed in %2 field file(s) of the saved times").arg(patch).arg(fields));
  // Read all first, so a file that cannot be read leaves every one as it was
  for (auto it = rewritten.cbegin(); it != rewritten.cend(); ++it) {
    QString error;
    if (!writeCaseFile(caseDirectory, it.key(), it.value().toLatin1(), &error)) {
      emit errorOccurred(error);
      return false;
    }
  }
  Logger::info(region.isEmpty() ? QStringLiteral("Mesh patch %1 renamed to %2").arg(patch, wanted)
                                : QStringLiteral("Mesh patch %1 of region %2 renamed to %3").arg(patch, region, wanted));
  // Its role and conditions follow it, before the mesh's patches are read again
  emit meshPatchRenamed(region, patch, wanted);
  announceMesh(kViewCurrent);
  return true;
}

bool MeshWorkflow::applyRenameStlPatch(const QString &id, const QString &name, const QString &newName) {
  if (isBusy() || !m_project->hasCase())
    return false;
  if (name == newName)
    return true;
  QVector<StlPatch> patches = m_project->caseModel().stlPatches.value(id);
  QVector<StlPatch> others = patches;
  others.removeIf([&name](const StlPatch &patch) { return patch.name == name; });
  if (others.size() == patches.size())
    return false;
  if (const QString problem = stlPatchNameProblem(id, newName, others); !problem.isEmpty()) {
    emit errorOccurred(problem);
    return false;
  }
  for (StlPatch &patch : patches) {
    if (patch.name != name)
      continue;
    patch.name = newName;
    if (const QString type = StlPatch::typeFromName(newName); type != QLatin1String("patch"))
      patch.type = type;
  }
  if (!replaceStlPatches(id, patches))
    return false;
  movePatchSettings(name, newName);
  return true;
}

bool MeshWorkflow::applySetStlPatchType(const QString &id, const QString &name, const QString &type) {
  if (isBusy() || !m_project->hasCase())
    return false;
  if (!StlPatch::types().contains(type)) {
    emit errorOccurred(tr("%1 is not a patch type.").arg(type));
    return false;
  }
  QVector<StlPatch> patches = m_project->caseModel().stlPatches.value(id);
  bool found = false;
  for (StlPatch &patch : patches) {
    if (patch.name == name && patch.type != type) {
      patch.type = type;
      found = true;
    }
  }
  return found && replaceStlPatches(id, patches);
}

bool MeshWorkflow::applyRemoveStlPatch(const QString &id, const QString &name) {
  if (isBusy() || !m_project->hasCase())
    return false;
  QVector<StlPatch> patches = m_project->caseModel().stlPatches.value(id);
  return patches.removeIf([&name](const StlPatch &patch) { return patch.name == name && !patch.rest; }) > 0 &&
         replaceStlPatches(id, patches);
}

QVariantList MeshWorkflow::snappySurfaces() const {
  const QStringList files = m_project->meshedGeometryFiles();
  const QStringList names = surfaceNames(files, m_project->caseModel().blockMesh);
  QVariantList surfaces;
  for (int i = 0; i < files.size(); ++i) {
    QVariantMap surface{{QStringLiteral("file"), QFileInfo(files[i]).fileName()},
                        {QStringLiteral("patch"), names[i]}};
    if (m_surfaceReports.contains(names[i]))
      surface[QStringLiteral("report")] = m_surfaceReports[names[i]];
    surfaces.append(surface);
  }
  return surfaces;
}

QVariantList MeshWorkflow::snappyPatches() const {
  const CaseModel &model = m_project->caseModel();
  const SnappySettings &settings = model.snappy;
  QVariantList list;
  const auto add = [&](const QString &name, const QString &kind, const QString &type, const QString &stl, bool wall) {
    const bool refinable = kind != QLatin1String("side");
    const PatchMeshSettings own = settings.patchMesh.value(name);
    const int layers = settings.patchLayers(name, wall);
    list.append(QVariantMap{{QStringLiteral("name"), name},
                            {QStringLiteral("kind"), kind},
                            {QStringLiteral("type"), type},
                            {QStringLiteral("stl"), stl},
                            {QStringLiteral("refinable"), refinable},
                            {QStringLiteral("refine"), refinable && own.refine},
                            {QStringLiteral("levelMin"), settings.patchLevelMin(name)},
                            {QStringLiteral("levelMax"), settings.patchLevelMax(name)},
                            {QStringLiteral("layersOn"), layers > 0},
                            {QStringLiteral("layersOwn"), own.layers >= 0},
                            {QStringLiteral("layers"), layers}});
  };
  const QStringList files = m_project->meshedGeometryFiles();
  const QStringList names = surfaceNames(files, model.blockMesh);
  for (int i = 0; i < files.size(); ++i) {
    const QString stl = QFileInfo(files[i]).completeBaseName();
    const QVector<StlPatch> patches = model.stlPatches.value(stl);
    if (patches.isEmpty())
      add(names[i], QStringLiteral("stl"), QStringLiteral("wall"), stl, true);
    for (const StlPatch &patch : patches)
      add(patch.name, QStringLiteral("patch"), patch.type, stl, patch.foamType() == QLatin1String("wall"));
  }
  const BlockMeshSettings defaults;
  QStringList sides;
  for (int side = 0; side < 6; ++side) {
    const QString &name = model.blockMesh.patches[side];
    if (name != defaults.patches[side] && !sides.contains(name)) {
      add(name, QStringLiteral("side"), QStringLiteral("patch"), QString(), false);
      sides << name;
    }
  }
  return list;
}

void MeshWorkflow::setPatchLevel(const QString &patch, const QString &which, int level) {
  if (m_project->caseModel().importedMesh.exists())
    return;
  SnappySettings settings = m_project->caseModel().snappy;
  PatchMeshSettings &own = settings.patchMesh[patch];
  if (!own.refine) {
    own.refine = true;
    own.levelMin = settings.surfaceLevelMin;
    own.levelMax = settings.surfaceLevelMax;
  }
  const int bounded = qBound(0, level, 10);
  if (which == QLatin1String("min")) {
    own.levelMin = bounded;
    own.levelMax = qMax(own.levelMax, bounded);
  } else {
    own.levelMax = bounded;
    own.levelMin = qMin(own.levelMin, bounded);
  }
  setSnappySettings(settings);
}

void MeshWorkflow::resetPatchLevels(const QString &patch) {
  SnappySettings settings = m_project->caseModel().snappy;
  settings.patchMesh[patch].refine = false;
  setSnappySettings(settings);
}

void MeshWorkflow::setPatchLayers(const QString &patch, int layers) {
  if (m_project->caseModel().importedMesh.exists() || layers < 0)
    return;
  SnappySettings settings = m_project->caseModel().snappy;
  settings.patchMesh[patch].layers = layers;
  setSnappySettings(settings);
}

void MeshWorkflow::resetPatchLayers(const QString &patch) {
  SnappySettings settings = m_project->caseModel().snappy;
  settings.patchMesh[patch].layers = -1;
  setSnappySettings(settings);
}

bool MeshWorkflow::renameBlockPatch(const QString &name, const QString &newName) {
  const CaseModel &model = m_project->caseModel();
  if (isBusy() || model.importedMesh.exists())
    return false;
  if (name == newName)
    return true;
  static const QRegularExpression valid(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
  if (!valid.match(newName).hasMatch()) {
    emit errorOccurred(tr("\"%1\" cannot name a patch: use letters, digits, and _, starting with a letter or _.").arg(newName));
    return false;
  }
  for (const QVariant &patch : snappyPatches()) {
    const QVariantMap row = patch.toMap();
    if (row.value(QStringLiteral("name")).toString() == newName && row.value(QStringLiteral("kind")).toString() != QLatin1String("side")) {
      emit errorOccurred(tr("%1 already has a patch named %2.").arg(row.value(QStringLiteral("stl")).toString(), newName));
      return false;
    }
  }
  BlockMeshSettings settings = model.blockMesh;
  const bool joins = std::find(settings.patches.cbegin(), settings.patches.cend(), newName) != settings.patches.cend();
  for (QString &side : settings.patches) {
    if (side == name)
      side = newName;
  }
  m_project->setBlockMesh(settings);
  // Joining another patch takes on its settings
  if (!joins)
    movePatchSettings(name, newName);
  emit domainChanged();
  emit availabilityChanged();
  return true;
}

// So that a later patch of the same name starts from the project's settings
void MeshWorkflow::dropSettingsOfGonePatches() {
  QSet<QString> names;
  for (const QVariant &patch : snappyPatches())
    names.insert(patch.toMap().value(QStringLiteral("name")).toString());
  SnappySettings settings = m_project->caseModel().snappy;
  if (settings.patchMesh.removeIf([&names](auto it) { return !names.contains(it.key()); }) > 0)
    m_project->setSnappy(settings);
}

void MeshWorkflow::movePatchSettings(const QString &from, const QString &to) {
  SnappySettings settings = m_project->caseModel().snappy;
  if (from == to || !settings.patchMesh.contains(from))
    return;
  settings.patchMesh[to] = settings.patchMesh.take(from);
  setSnappySettings(settings);
}

MeshingMethod MeshWorkflow::meshingMethod() const {
  return m_project->hasCase() ? m_project->caseModel().meshingMethod : MeshingMethod::None;
}

QVariantList MeshWorkflow::meshingMethods() const {
  // Each with what it makes, what it needs, and how it goes, for choosing between them
  const auto entry = [](MeshingMethod method, const QString &label, bool available, const QString &why,
                        const QString &summary, const QString &needs, const QString &makes) {
    return QVariantMap{{QStringLiteral("id"), meshingMethodId(method)},
                       {QStringLiteral("label"), label},
                       {QStringLiteral("available"), available},
                       {QStringLiteral("why"), available ? QString() : why},
                       {QStringLiteral("summary"), summary},
                       {QStringLiteral("needs"), needs},
                       {QStringLiteral("makes"), makes}};
  };
  return {entry(MeshingMethod::SnappyHexMesh, QStringLiteral("snappyHexMesh"), true, {},
                tr("Starts from a block of cells around the geometry, refines it near the surfaces, cuts away "
                   "the side not kept, and snaps the cells to the surfaces."),
                tr("An STL, a background block around it (sized from its bounds), and a point inside the fluid "
                   "region to keep."),
                tr("Mostly hexahedral cells, with optional boundary layers. Runs on several processes if the "
                   "project was created so.")),
          entry(MeshingMethod::CfMesh, QStringLiteral("cfMesh"), m_cfMeshAvailable,
                tr("The OpenFOAM in use has no cfMesh. Choose one that has it in Preferences."),
                tr("Fills the inside of the STLs' closed surface with cells, from the largest size inside down "
                   "to the size at the surface."),
                tr("A closed STL surface. Its solids, or the patches made with Create Patch, become the mesh's "
                   "patches. No background block."),
                tr("Hexahedra and polyhedra (cartesianMesh), tetrahedra (tetMesh), or polyhedra (pMesh), with "
                   "optional boundary layers. Runs serially."))};
}

QVariantList MeshWorkflow::meshingTools() const {
  // group: setup (in order, needed), optional (in order), advanced, or build (with the
  // mesh actions); step: its place in the sequence, 0 for none
  struct Tool {
    const char *id;
    QString label;
    const char *icon;
    const char *group;
    int step;
    QString summary;
  };
  QVector<Tool> tools;
  switch (meshingMethod()) {
  case MeshingMethod::SnappyHexMesh:
    tools = {{"background", tr("Background Mesh"), "tool-domain", "setup", 1,
              tr("The block of cells snappyHexMesh starts from: its extent is the domain, and its divisions "
                 "the largest cells.")},
             {"patches", tr("Patches"), "tool-surface", "setup", 2,
              tr("The STLs' surfaces and their patches: how finely each is refined, and which grow "
                 "boundary layers.")},
             {"location", tr("Location"), "tool-location", "setup", 3,
              tr("A point inside the fluid region to keep: outside the STL for a flow around it, inside it "
                 "for a flow through it.")},
             {"features", tr("Features"), "tool-features", "optional", 4,
              tr("The sharp edges of the STLs, which the mesh is refined along and snapped to. On by default.")},
             {"box", tr("Refine Box"), "tool-box", "optional", 5,
              tr("A box of smaller cells in the volume, such as a wake behind the geometry. Off by default.")},
             {"run", tr("Step by Step"), "tool-run", "advanced", 0,
              tr("Runs the four stages one at a time, to look at each mesh and repeat one with new settings. "
                 "Most meshes need only Generate Mesh.")}};
    break;
  case MeshingMethod::CfMesh:
    tools = {{"cf-mesh", tr("Type and Size"), "tool-domain", "setup", 1,
              tr("Which cfMesh mesher runs, and the largest cell and the cell at the surface.")},
             {"cf-surfaces", tr("Surfaces"), "tool-list", "setup", 2,
              tr("The closed surfaces cfMesh fills, and the patches they give the mesh.")},
             {"cf-refine", tr("Refinement"), "patch-refinement", "optional", 3,
              tr("Smaller cells near chosen patches, or inside shapes in the volume.")},
             {"cf-layers", tr("Boundary Layers"), "patch-layers", "optional", 4,
              tr("Thin cells grown along the walls to resolve the boundary layer. Off by default.")},
             {"cf-patches", tr("Patch Names"), "tool-sides", "optional", 5,
              tr("New names and types for the mesh's patches, given as it is made.")},
             {"cf-anisotropic", tr("Stretched Cells"), "tool-box", "advanced", 0,
              tr("Anisotropic sources: boxes and planes where cells are stretched or squeezed along an axis.")},
             {"cf-cells", tr("Cell Retention"), "tool-cells", "advanced", 0,
              tr("Which cells cut by the surface are kept. By default only those fully inside it.")},
             {"cf-improve", tr("Improve Mesh"), "tool-quality", "build", 0,
              tr("Moves the points of the mesh in the case to improve its quality. It acts on the mesh made "
                 "already, not on the settings, and Generate Mesh replaces its result.")}};
    break;
  case MeshingMethod::None:
    return {};
  }
  // An imported mesh is no method's: its settings would make nothing
  const bool imported = m_project->caseModel().importedMesh.exists();
  QVariantList list;
  for (const Tool &tool : tools)
    list.append(QVariantMap{{QStringLiteral("id"), QLatin1String(tool.id)},
                            {QStringLiteral("label"), tool.label},
                            {QStringLiteral("icon"), QLatin1String(tool.icon)},
                            {QStringLiteral("group"), QLatin1String(tool.group)},
                            {QStringLiteral("step"), tool.step},
                            {QStringLiteral("summary"), tool.summary},
                            {QStringLiteral("enabled"), !imported}});
  list.append(QVariantMap{{QStringLiteral("id"), QStringLiteral("quality")},
                          {QStringLiteral("label"), tr("Mesh Quality")},
                          {QStringLiteral("icon"), QStringLiteral("tool-quality")},
                          {QStringLiteral("group"), QStringLiteral("build")},
                          {QStringLiteral("step"), 0},
                          {QStringLiteral("summary"), tr("checkMesh's report on the mesh in the case: its cells and "
                                                         "how far each quality measure is from its limit.")},
                          {QStringLiteral("enabled"), true}});
  return list;
}

QString MeshWorkflow::stepLabel() const {
  switch (m_step) {
  case Step::None:
    return {};
  case Step::BlockMesh:
    return tr("Building background mesh…");
  case Step::CheckMesh:
    return tr("Checking mesh…");
  case Step::SplitRegions:
    return tr("Splitting regions…");
  case Step::MergePatches:
    return tr("Merging patches…");
  case Step::CadBodies:
    return tr("Adding bodies…");
  case Step::CadTurn:
    return tr("Turning CAD up…");
  case Step::ImportMesh:
    return tr("Importing mesh…");
  case Step::RenumberMesh:
    return tr("Renumbering mesh…");
  case Step::SurfaceCheck:
    return m_currentSurface.isEmpty() ? tr("Checking surfaces…") : tr("Checking %1…").arg(m_currentSurface);
  case Step::FeatureExtract:
  case Step::FeatureEdges:
  case Step::FeatureCheck:
  case Step::FeatureView:
    return tr("Finding feature edges…");
  case Step::Decompose:
    return tr("Decomposing mesh…");
  case Step::SnappyHexMesh:
    if (m_snappyPhase == QLatin1String("layers"))
      return tr("Adding layers…");
    if (m_snappyPhase == QLatin1String("snap"))
      return tr("Snapping to surfaces…");
    return tr("Refining near surfaces…");
  case Step::Reconstruct:
    return tr("Reconstructing mesh…");
  case Step::CfMesh:
    return tr("Meshing with %1…").arg(m_currentJob.program.isEmpty() ? QStringLiteral("cfMesh") : m_currentJob.program);
  case Step::ImproveMesh:
    return tr("Improving mesh…");
  case Step::StlTransform:
    return tr("Transforming the STL…");
  case Step::StlConvert:
    return tr("Converting the STL to ASCII…");
  case Step::StlCheck:
    return tr("Checking the STL…");
  case Step::StlSplit:
    return tr("Splitting the STL…");
  case Step::StlClean:
    return tr("Cleaning the STL…");
  case Step::StlSubset:
    return tr("Subsetting the STL…");
  case Step::CadConvert:
    return tr("Converting CAD to STL…");
  case Step::GeometrySplit:
    return tr("Splitting %1 by a plane…").arg(m_currentSurface);
  }
  return {};
}

void MeshWorkflow::onJobOutput(const QString &text) {
  if (m_step != Step::SnappyHexMesh)
    return;
  // The headings snappyHexMesh prints as it starts each phase (v2606)
  QString phase = m_snappyPhase;
  if (text.contains(QLatin1String("layer addition phase"), Qt::CaseInsensitive))
    phase = QStringLiteral("layers");
  else if (text.contains(QLatin1String("Morphing phase")) && phase != QLatin1String("layers"))
    phase = QStringLiteral("snap");
  else if (text.contains(QLatin1String("Refinement phase")) && phase.isEmpty())
    phase = QStringLiteral("refine");
  if (phase != m_snappyPhase) {
    m_snappyPhase = phase;
    emit stepLabelChanged();
  }
}

QVariantList MeshWorkflow::meshingReadiness() const {
  const auto item = [](const char *id, const QString &label, const char *state, const QString &detail,
                       const char *tab = "", const char *tool = "", bool action = false) {
    return QVariantMap{{QStringLiteral("id"), QLatin1String(id)},
                       {QStringLiteral("label"), label},
                       {QStringLiteral("state"), QLatin1String(state)},
                       {QStringLiteral("detail"), detail},
                       {QStringLiteral("tab"), QLatin1String(tab)},
                       {QStringLiteral("tool"), QLatin1String(tool)},
                       {QStringLiteral("action"), action}};
  };
  const auto size = [](double metres) { return QString::number(metres, 'g', 3); };
  QVariantList items;
  if (!m_project->hasCase()) {
    items << item("case", tr("Project"), "blocked", tr("Create or open a project with an OpenFOAM case."));
    return items;
  }
  const CaseModel &model = m_project->caseModel();
  const QStringList files = m_project->meshedGeometryFiles();
  if (model.importedMesh.exists()) {
    items << item("imported", tr("Imported mesh"), "warning",
                  tr("The case's mesh was imported, so no method generates one until it is deleted."), "mesh", "import");
  } else {
    QStringList names;
    for (const QString &file : files)
      names << QFileInfo(file).completeBaseName();
    // CAD meshing needs as an STL, not converted yet or changed since
    const QStringList pending = m_project->cadPendingConversion();
    if (!pending.isEmpty())
      items << item("geometry", tr("Geometry"), files.isEmpty() ? "blocked" : "warning",
                    tr("%1 must be converted to STL first.").arg(shortList(pending)), "mesh",
                    "convert-cad", true);
    else
      items << item("geometry", tr("Geometry"), files.isEmpty() ? "blocked" : "ok",
                    !files.isEmpty()                         ? shortList(names)
                    : !m_project->geometryFiles().isEmpty() ? tr("Every STL is suppressed. Unsuppress one in the project tree.")
                                                             : tr("Import an STL, OBJ, or STEP file."),
                    "geometry", "import-stl", true);
    const char *waiting = files.isEmpty() ? "pending" : nullptr;
    switch (meshingMethod()) {
    case MeshingMethod::SnappyHexMesh: {
      const QString block = blockedReason();
      const BlockMeshSettings &domain = model.blockMesh;
      items << item("domain", tr("Background mesh"), waiting ? waiting : block.isEmpty() ? "ok" : "blocked",
                    !block.isEmpty() ? block
                                     : tr("%1 × %2 × %3 cells").arg(domain.cells[0]).arg(domain.cells[1]).arg(domain.cells[2]),
                    "mesh", "background");
      const QString surfaces = block.isEmpty() ? snappyBlockedReason() : QString();
      const QString warning = locationWarning();
      const char *state = waiting ? waiting
                          : !block.isEmpty() ? "pending"
                          : !surfaces.isEmpty() ? "blocked"
                          : !warning.isEmpty() ? "warning" : "ok";
      QString detail = qstrcmp(state, "pending") == 0 ? tr("Waits for the background mesh.")
                       : !surfaces.isEmpty() ? surfaces : !warning.isEmpty() ? warning
                       : model.snappy.hasLocation ? tr("Point set by hand.")
                                                  : tr("Automatic: just inside the domain's corner, outside the geometry.");
      items << item("location", tr("Point in the fluid"), state, detail, "mesh", "location");
      break;
    }
    case MeshingMethod::CfMesh: {
      if (!m_cfMeshAvailable) {
        items << item("cfmesh", tr("cfMesh"), "blocked", meshingBlockedReason());
        break;
      }
      const char *state = waiting ? waiting : "ok";
      QString detail = waiting ? tr("Waits for geometry.") : tr("Every surface is closed.");
      for (const CfMeshInput &input : cfMeshInputs()) {
        const std::optional<StlClosure> closure = knownClosure(input.file);
        const QString id = QFileInfo(input.file).completeBaseName();
        if (!closure) {
          state = "pending";
          detail = tr("Checking whether %1 is closed…").arg(id);
          break;
        }
        if (!closure->closed()) {
          state = "blocked";
          detail = tr("%1 is not closed (%2): repair it in the Geometry tab.").arg(id, closureProblem(*closure));
          break;
        }
      }
      items << item("closure", tr("Closed surfaces"), state, detail, "mesh", "cf-surfaces");
      const QVariantMap sizes = cfMesh();
      const QString problem = files.isEmpty() || qstrcmp(state, "ok") != 0 ? QString() : cfMeshProblem();
      const bool automatic = sizes.value(QStringLiteral("maxAutomatic")).toBool();
      items << item("sizes", tr("Cell sizes"), waiting ? waiting : problem.isEmpty() ? "ok" : "blocked",
                    waiting ? tr("Worked out from the geometry once it is imported.")
                    : !problem.isEmpty() ? problem
                                       : tr("Largest %1 m, at the surface %2 m%3")
                                             .arg(size(sizes.value(QStringLiteral("maxCellSize")).toDouble()),
                                                  size(sizes.value(QStringLiteral("boundaryCellSize")).toDouble()),
                                                  automatic ? tr(" (automatic)") : QString()),
                    "mesh", "cf-mesh");
      break;
    }
    case MeshingMethod::None:
      break;
    }
  }
  // What came of it
  if (!hasMesh()) {
    const bool ready = meshingBlockedReason().isEmpty();
    items << item("mesh", tr("Mesh"), "pending",
                  ready ? tr("Ready: Generate Mesh makes it.") : tr("Not generated yet."), "mesh", "generate", true);
  } else if (m_report.value(QStringLiteral("complete")).toBool()) {
    const int failed = m_report.value(QStringLiteral("failedChecks")).toInt();
    const QString cells = QLocale().toString(m_report.value(QStringLiteral("cells")).toLongLong());
    items << item("mesh", tr("Mesh"), failed > 0 ? "warning" : "ok",
                  failed == 1 ? tr("%1 cells; checkMesh failed one check.").arg(cells)
                  : failed > 1 ? tr("%1 cells; checkMesh failed %2 checks.").arg(cells).arg(failed)
                             : tr("%1 cells; checkMesh passed every check.").arg(cells),
                  "mesh", "quality");
  } else {
    items << item("mesh", tr("Mesh"), "warning", tr("Generated, not checked yet: Check Mesh reports its quality."),
                  "mesh", "check-mesh", true);
  }
  return items;
}

QString MeshWorkflow::meshingBlockedReason() const {
  switch (meshingMethod()) {
  case MeshingMethod::SnappyHexMesh:
    return snappyBlockedReason();
  case MeshingMethod::CfMesh:
    return m_cfMeshAvailable ? cfMeshBlockedReason()
                             : tr("The OpenFOAM in use has no cfMesh. Choose one that has it in Preferences, or mesh with snappyHexMesh.");
  case MeshingMethod::None:
    break;
  }
  return tr("Create or open a project with an OpenFOAM case.");
}

void MeshWorkflow::setCfMeshAvailable(bool available) {
  if (available == m_cfMeshAvailable)
    return;
  m_cfMeshAvailable = available;
  emit meshingMethodChanged();
}

bool MeshWorkflow::setMeshingMethod(const QString &id) {
  const MeshingMethod method = meshingMethodFromId(id);
  if (!m_project->hasCase() || method == MeshingMethod::None
      || (method == MeshingMethod::CfMesh && !m_cfMeshAvailable))
    return false;
  if (method == meshingMethod())
    return true;
  m_project->setMeshingMethod(method);
  Logger::info(tr("Meshing with %1").arg(id));
  emit meshingMethodChanged();
  return true;
}

QString MeshWorkflow::methodSwitchWarning(const QString &id) const {
  const MeshingMethod method = meshingMethodFromId(id);
  if (method == MeshingMethod::None || method == meshingMethod() || !hasMesh()
      || m_project->caseModel().importedMesh.exists())
    return {};
  // A block alone is snappyHexMesh's background mesh
  const QString made = meshMethod();
  const MeshingMethod maker = made == kMethodCfMesh ? MeshingMethod::CfMesh : MeshingMethod::SnappyHexMesh;
  if (maker == method)
    return {};
  return tr("The mesh in the case was made with %1. It stays, and so do the settings of both methods, "
            "until Generate Mesh with %2 replaces it.").arg(made, id);
}

void MeshWorkflow::generateWithMethod() {
  // Each method checks its own settings: cfMesh waits for a closure check under way,
  // which its blocked reason only reports
  switch (meshingMethod()) {
  case MeshingMethod::SnappyHexMesh:
    generateSnappyMesh();
    return;
  case MeshingMethod::CfMesh:
    if (m_cfMeshAvailable)
      generateCfMesh();
    else
      emit errorOccurred(meshingBlockedReason());
    return;
  case MeshingMethod::None:
    break;
  }
  emit errorOccurred(meshingBlockedReason());
}

QString MeshWorkflow::snappyBlockedReason() const {
  if (const QString reason = blockedReason(); !reason.isEmpty())
    return reason;
  const CaseModel &model = m_project->caseModel();
  if (m_project->meshedGeometryFiles().isEmpty())
    return tr("snappyHexMesh needs an STL stored in the project.");
  // Patches of one name would be merged into one; a suppressed STL's are not meshed
  QHash<QString, QString> owner;
  for (auto it = model.stlPatches.cbegin(); it != model.stlPatches.cend(); ++it) {
    if (m_project->isSuppressed(it.key()))
      continue;
    for (const StlPatch &patch : it.value()) {
      if (std::find(model.blockMesh.patches.cbegin(), model.blockMesh.patches.cend(), patch.name) != model.blockMesh.patches.cend())
        return tr("The block and %1 both have a patch named %2. Rename one.").arg(it.key(), patch.name);
      if (const QString other = owner.value(patch.name); !other.isEmpty() && other != it.key())
        return tr("%1 and %2 both have a patch named %3. Rename one, or suppress one of them.").arg(other, it.key(), patch.name);
      owner.insert(patch.name, it.key());
    }
  }
  if (const QString problem = MeshParameters::problem(model, kMethodSnappy); !problem.isEmpty())
    return problem;
  return meshingSnappy().validationError(model.blockMesh);
}

QString MeshWorkflow::locationWarning() const {
  const CaseModel &model = m_project->caseModel();
  if (!model.blockMesh.hasDomain)
    return {};
  const std::array<double, 3> point = model.snappy.effectiveLocation(model.blockMesh);
  for (auto it = m_stlBounds.cbegin(); it != m_stlBounds.cend(); ++it) {
    if (m_project->isSuppressed(it.key()))
      continue;
    const QVariantList bounds = it.value().toList();
    if (bounds.size() != 6)
      continue;
    bool within = true;
    for (int axis = 0; axis < 3; ++axis)
      within = within && point[axis] >= bounds[2 * axis].toDouble() && point[axis] <= bounds[2 * axis + 1].toDouble();
    if (within)
      return tr("The location is within the bounding box of %1. If it is inside the STL, the inside is what gets meshed.")
          .arg(it.key());
  }
  return {};
}

QVariantMap MeshWorkflow::snappyMarkers() const {
  const CaseModel &model = m_project->caseModel();
  const BlockMeshSettings &domain = model.blockMesh;
  if (!domain.hasDomain || model.importedMesh.exists())
    return {};
  double diagonal = 0;
  for (int axis = 0; axis < 3; ++axis)
    diagonal += std::pow(domain.max[axis] - domain.min[axis], 2);
  diagonal = std::sqrt(diagonal);
  // The ball fits in the thinnest part of what it is placed in: the active region's
  // geometry, or else every geometry meshed, so the point can be seen against the
  // surfaces; never more than a hundredth of the domain, nor too small to find
  const QString active = m_activeRegion >= 0 && m_activeRegion < model.snappy.regions.size()
                             ? model.snappy.regions[m_activeRegion].geometry : QString();
  double thinnest = 0;
  for (const QString &file : m_project->meshedGeometryFiles()) {
    if (!active.isEmpty() && QFileInfo(file).completeBaseName() != active)
      continue;
    if (const std::optional<double> thickness = knownThickness(file); thickness && *thickness > 0)
      thinnest = thinnest > 0 ? std::min(thinnest, *thickness) : *thickness;
  }
  double radius = 0.01 * diagonal;
  if (thinnest > 0)
    radius = std::clamp(0.3 * thinnest, 0.0005 * diagonal, radius);
  QVariantMap markers{{QStringLiteral("location"), toList(activePoint())},
                      {QStringLiteral("radius"), radius},
                      {QStringLiteral("arrowLength"), std::clamp(10 * radius, 0.005 * diagonal, 0.12 * diagonal)},
                      // The geometry whose point is placed, the others faded further
                      {QStringLiteral("focus"), active}};
  // Each region's point in its colour, with its name; the active one has the arrows
  if (model.snappy.multiRegion()) {
    QVariantList others;
    for (const QVariant &entry : meshRegions()) {
      const QVariantMap region = entry.toMap();
      if (!region.value(QStringLiteral("hasLocation")).toBool() || !region.value(QStringLiteral("meshed")).toBool())
        continue;
      if (region.value(QStringLiteral("index")).toInt() == m_activeRegion) {
        markers[QStringLiteral("locationColor")] = region.value(QStringLiteral("color"));
        markers[QStringLiteral("locationName")] = region.value(QStringLiteral("name"));
        continue;
      }
      others.append(QVariantMap{{QStringLiteral("location"), region.value(QStringLiteral("location"))},
                                {QStringLiteral("color"), region.value(QStringLiteral("color"))},
                                {QStringLiteral("name"), region.value(QStringLiteral("name"))}});
    }
    markers[QStringLiteral("regions")] = others;
  }
  if (model.snappy.hasRegion) {
    markers[QStringLiteral("regionMin")] = toList(model.snappy.regionMin);
    markers[QStringLiteral("regionMax")] = toList(model.snappy.regionMax);
  }
  return markers;
}

void MeshWorkflow::setSnappySettings(const SnappySettings &settings) {
  m_project->setSnappy(settings);
  emit snappyChanged();
}

void MeshWorkflow::setSnappyValue(const QString &kind, double value) {
  if (m_project->caseModel().importedMesh.exists() || !std::isfinite(value))
    return;
  SnappySettings settings = m_project->caseModel().snappy;
  const std::pair<const char *, int *> whole[] = {{"surfaceLevelMin", &settings.surfaceLevelMin},
                                                  {"surfaceLevelMax", &settings.surfaceLevelMax},
                                                  {"featureLevel", &settings.featureLevel},
                                                  {"featureMinEdges", &settings.featureMinEdges},
                                                  {"cellsBetweenLevels", &settings.cellsBetweenLevels},
                                                  {"regionLevel", &settings.regionLevel},
                                                  {"layers", &settings.layers},
                                                  {"processors", &settings.processors}};
  for (const auto &[key, target] : whole) {
    if (kind == QLatin1String(key)) {
      if (value != std::floor(value))
        return;
      *target = static_cast<int>(value);
      setSnappySettings(settings);
      return;
    }
  }
  const std::pair<const char *, double *> decimal[] = {{"expansionRatio", &settings.expansionRatio},
                                                       {"finalLayerThickness", &settings.finalLayerThickness},
                                                       {"minThickness", &settings.minThickness},
                                                       {"featureAngle", &settings.featureAngle},
                                                       {"featureMinLength", &settings.featureMinLength}};
  for (const auto &[key, target] : decimal) {
    if (kind == QLatin1String(key)) {
      *target = value;
      setSnappySettings(settings);
      return;
    }
  }
}

void MeshWorkflow::setSnappyOption(const QString &kind, bool enabled) {
  const CaseModel &model = m_project->caseModel();
  if (model.importedMesh.exists())
    return;
  SnappySettings settings = model.snappy;
  if (kind == QLatin1String("addLayers")) {
    settings.addLayers = enabled;
    // Also which steps are on offer
    emit availabilityChanged();
  } else if (kind == QLatin1String("extractFeatures")) {
    settings.extractFeatures = enabled;
  } else if (kind == QLatin1String("featureOpenEdges")) {
    settings.featureOpenEdges = enabled;
  } else if (kind == QLatin1String("featureNonManifoldEdges")) {
    settings.featureNonManifoldEdges = enabled;
  } else if (kind == QLatin1String("reconstruct")) {
    settings.reconstruct = enabled;
  } else if (kind == QLatin1String("separateSteps")) {
    settings.separateSteps = enabled;
  } else if (kind == QLatin1String("hasRegion")) {
    settings.hasRegion = enabled;
    if (enabled && settings.regionMin == settings.regionMax) {
      // A quarter of the STLs' size beyond them, within the domain
      std::array<double, 3> low = model.blockMesh.max, high = model.blockMesh.min;
      for (const QVariant &value : m_stlBounds) {
        const QVariantList bounds = value.toList();
        for (int axis = 0; axis < 3 && bounds.size() == 6; ++axis) {
          low[axis] = std::min(low[axis], bounds[2 * axis].toDouble());
          high[axis] = std::max(high[axis], bounds[2 * axis + 1].toDouble());
        }
      }
      for (int axis = 0; axis < 3; ++axis) {
        const double margin = (high[axis] - low[axis]) / 4;
        settings.regionMin[axis] = std::max(low[axis] - margin, model.blockMesh.min[axis]);
        settings.regionMax[axis] = std::min(high[axis] + margin, model.blockMesh.max[axis]);
      }
    }
  } else {
    return;
  }
  setSnappySettings(settings);
}

void MeshWorkflow::setLocationInMesh(int axis, double value) {
  const CaseModel &model = m_project->caseModel();
  if (axis < 0 || axis > 2 || model.importedMesh.exists())
    return;
  // The other two stay where they appear to be
  std::array<double, 3> point = activePoint();
  point[axis] = value;
  setActivePoint(point);
}

std::array<double, 3> MeshWorkflow::activePoint() const {
  const CaseModel &model = m_project->caseModel();
  const QVector<MeshRegion> &regions = model.snappy.regions;
  if (m_activeRegion >= 0 && m_activeRegion < regions.size() && regions[m_activeRegion].hasLocation)
    return regions[m_activeRegion].location;
  return model.snappy.effectiveLocation(model.blockMesh);
}

void MeshWorkflow::setActivePoint(const std::array<double, 3> &point) {
  SnappySettings settings = m_project->caseModel().snappy;
  if (m_activeRegion >= 0 && m_activeRegion < settings.regions.size()) {
    settings.regions[m_activeRegion].location = point;
    settings.regions[m_activeRegion].hasLocation = true;
  } else {
    settings.location = point;
    settings.hasLocation = true;
  }
  setSnappySettings(settings);
}

void MeshWorkflow::moveLocation(int axis, double position) {
  const CaseModel &model = m_project->caseModel();
  const BlockMeshSettings &domain = model.blockMesh;
  if (axis < 0 || axis > 2 || !domain.hasDomain || domain.cells[axis] < 1 || !std::isfinite(position))
    return;
  const double size = domain.max[axis] - domain.min[axis];
  if (!(size > 0))
    return;
  // Eighths of a block cell, offset by a fraction that no halving makes whole
  constexpr double kOffset = 0.37;
  const int positions = domain.cells[axis] * 8;
  const double step = size / positions;
  const double index = std::clamp(std::round((position - domain.min[axis]) / step - kOffset), 0.0, positions - 1.0);
  const double scale = std::pow(10.0, 5 - std::floor(std::log10(size)));
  const double moved = std::round((domain.min[axis] + (index + kOffset) * step) * scale) / scale;
  if (moved != activePoint()[axis])
    setLocationInMesh(axis, moved);
}

void MeshWorkflow::nudgeLocation(int axis, int direction, bool fine) {
  const CaseModel &model = m_project->caseModel();
  const BlockMeshSettings &domain = model.blockMesh;
  if (axis < 0 || axis > 2 || !domain.hasDomain || domain.cells[axis] < 1)
    return;
  const double cell = (domain.max[axis] - domain.min[axis]) / domain.cells[axis];
  moveLocation(axis, activePoint()[axis] + direction * (fine ? cell / 8 : cell));
}

void MeshWorkflow::resetLocationInMesh() {
  SnappySettings settings = m_project->caseModel().snappy;
  settings.hasLocation = false;
  setSnappySettings(settings);
}

void MeshWorkflow::setRefinementBox(const QString &kind, int axis, double value) {
  if (axis < 0 || axis > 2 || m_project->caseModel().importedMesh.exists())
    return;
  SnappySettings settings = m_project->caseModel().snappy;
  if (kind == QLatin1String("min"))
    settings.regionMin[axis] = value;
  else if (kind == QLatin1String("max"))
    settings.regionMax[axis] = value;
  else
    return;
  setSnappySettings(settings);
}

void MeshWorkflow::setStlBounds(const QVariantMap &bounds) {
  const QVariant previous = m_stlBounds.value(m_selectedStl);
  m_stlBounds = bounds;
  // A new fluid domain is what the domain should fit
  if (!m_pendingSelection.isEmpty() && bounds.contains(m_pendingSelection)) {
    m_selectedStl = std::exchange(m_pendingSelection, QString());
    emit stlChanged();
    applySelectedBounds();
    // Off the new block's cell faces, at every level, which a symmetric part's middle
    // often is on: by less than a sixteenth of a block cell
    const QVariantList location = std::exchange(m_pendingLocation, QVariantList());
    for (int axis = 0; axis < location.size(); ++axis)
      moveLocation(axis, location[axis].toDouble());
    emit availabilityChanged();
    return;
  }
  if (!bounds.contains(m_selectedStl))
    m_selectedStl = bounds.isEmpty() ? QString() : bounds.firstKey();
  emit stlChanged();
  // Also a re-import of the same name, which may have a different shape. STLs
  // are not saved with a project yet, so the first one imported after reopening
  // must not replace the saved domain.
  const bool firstSelection = !previous.isValid() && m_project->caseModel().blockMesh.hasDomain;
  if (!m_selectedStl.isEmpty() && !firstSelection && m_stlBounds.value(m_selectedStl) != previous)
    applySelectedBounds();
  emit availabilityChanged();
  startExampleMesh();
}

void MeshWorkflow::startExampleMesh() {
  if (!m_exampleMeshWaiting || isBusy() || m_runner->isRunning())
    return;
  // Every STL of the project read, so the surfaces are known
  for (const QString &file : m_project->geometryFiles()) {
    if (!m_stlBounds.contains(QFileInfo(file).completeBaseName()))
      return;
  }
  if (!snappyBlockedReason().isEmpty())
    return;
  m_exampleMeshWaiting = false;
  generateSnappyMesh();
  emit availabilityChanged();
}

void MeshWorkflow::selectStl(const QString &name) {
  if (name == m_selectedStl || !m_stlBounds.contains(name))
    return;
  m_selectedStl = name;
  emit stlChanged();
  applySelectedBounds();
}

void MeshWorkflow::autosize() { applySelectedBounds(); }

void MeshWorkflow::applySelectedBounds() {
  if (m_selectedStl.isEmpty() || !m_project->hasCase() || m_project->caseModel().importedMesh.exists())
    return;
  const QVariantList values = m_stlBounds.value(m_selectedStl).toList();
  if (values.size() != 6)
    return;
  std::array<double, 6> bounds;
  for (int i = 0; i < 6; ++i)
    bounds[i] = values[i].toDouble();
  // A multi-region mesh needs every region inside the block, not only the STL selected:
  // fit every meshed geometry together
  if (meshingSnappy().multiRegion()) {
    for (const QString &file : m_project->meshedGeometryFiles()) {
      const QVariantList other = m_stlBounds.value(QFileInfo(file).completeBaseName()).toList();
      if (other.size() != 6)
        continue;
      for (int axis = 0; axis < 3; ++axis) {
        bounds[2 * axis] = std::min(bounds[2 * axis], other[2 * axis].toDouble());
        bounds[2 * axis + 1] = std::max(bounds[2 * axis + 1], other[2 * axis + 1].toDouble());
      }
    }
  }

  BlockMeshSettings settings = m_project->caseModel().blockMesh;
  settings.fitToBounds(bounds);
  m_project->setBlockMesh(settings);
  emit domainChanged();
  emit availabilityChanged();
}

void MeshWorkflow::setDomainValue(const QString &kind, int axis, double value) {
  if (axis < 0 || axis > 2 || m_project->caseModel().importedMesh.exists())
    return;
  BlockMeshSettings settings = m_project->caseModel().blockMesh;
  if (kind == QLatin1String("min"))
    settings.min[axis] = value;
  else if (kind == QLatin1String("max"))
    settings.max[axis] = value;
  else if (kind == QLatin1String("cells") && value == std::floor(value))
    settings.cells[axis] = static_cast<int>(value);
  else if (kind == QLatin1String("cells"))
    return;
  else if (kind == QLatin1String("grading"))
    settings.grading[axis] = value;
  else
    return;
  m_project->setBlockMesh(settings);
  emit domainChanged();
  emit availabilityChanged();
}

void MeshWorkflow::moveFace(int side, double position) {
  const BlockMeshSettings &settings = m_project->caseModel().blockMesh;
  if (side < 0 || side > 5 || !settings.hasDomain || !std::isfinite(position))
    return;
  const int axis = side / 2;
  const bool isMax = side % 2 == 1;
  const double size = settings.max[axis] - settings.min[axis];
  if (!(size > 0))
    return;

  // The gap comes from the longest side, which a drag along this axis cannot wear
  // down the way it does this side's own size. An already thinner side stays as it
  // is rather than jump.
  double longest = 0;
  for (int i = 0; i < 3; ++i)
    longest = std::max(longest, settings.max[i] - settings.min[i]);
  const double gap = std::min(size, 0.01 * longest);
  const double clamped = isMax ? std::max(position, settings.min[axis] + gap)
                               : std::min(position, settings.max[axis] - gap);

  // About three significant figures of this side's size. Dividing by a power of
  // ten keeps the result the shortest number that reads back as itself.
  const double scale = std::pow(10.0, 2 - std::floor(std::log10(size)));
  double moved = std::round(clamped * scale) / scale;
  if (isMax ? moved <= settings.min[axis] : moved >= settings.max[axis])
    moved = clamped;
  if (moved == (isMax ? settings.max[axis] : settings.min[axis]))
    return;
  setDomainValue(isMax ? QStringLiteral("max") : QStringLiteral("min"), axis, moved);
}

void MeshWorkflow::setPatchName(int side, const QString &name) {
  if (side < 0 || side > 5 || m_project->caseModel().importedMesh.exists())
    return;
  BlockMeshSettings settings = m_project->caseModel().blockMesh;
  const QString previous = settings.patches[side];
  const bool newName = std::find(settings.patches.cbegin(), settings.patches.cend(), name) == settings.patches.cend();
  settings.patches[side] = name;
  m_project->setBlockMesh(settings);
  // The side keeps its layers, unless it joins a patch or others stay under the old name
  if (newName && std::find(settings.patches.cbegin(), settings.patches.cend(), previous) == settings.patches.cend())
    movePatchSettings(previous, name);
  emit domainChanged();
  emit availabilityChanged();
}

void MeshWorkflow::readEditedParameters() { m_parametersRead = ParameterFile::adoptEdits(*m_project); }

QByteArray MeshWorkflow::withParameters(const std::function<QByteArray(const CaseModel &)> &render) const {
  return MeshParameters::referring(m_project->caseModel(), render,
                                   ParameterReferences::syntaxFor(m_foamAdapter ? *m_foamAdapter : defaultFoamAdapter()));
}

void MeshWorkflow::appendParameterFile(QVector<std::pair<QString, QByteArray>> &dictionaries) const {
  for (const auto &[path, contents] : dictionaries) {
    if (!contents.contains(ParameterReferences::kInclude.toUtf8()))
      continue;
    dictionaries.append({ParameterReferences::kFile,
                         ParameterReferences::parametersFile(m_project->caseModel().setup,
                                                             ParameterReferences::syntaxFor(m_foamAdapter ? *m_foamAdapter
                                                                                                          : defaultFoamAdapter()))});
    return;
  }
}

QString MeshWorkflow::conflictOf(const QString &path, const QByteArray &contents) const {
  // Its edits are the project's already (readEditedParameters)
  if (path == ParameterReferences::kFile && m_parametersRead)
    return {};
  return overwriteConflict(m_project->caseDirectory(), path, contents, m_project->caseModel().generatedFiles.value(path));
}

bool MeshWorkflow::writeDictionaries(bool overwrite) {
  const QString caseDirectory = m_project->caseDirectory();
  QVector<std::pair<QString, QByteArray>> dictionaries = {
      {kBlockMeshDict, withParameters([](const CaseModel &model) { return renderBlockMeshDict(model.blockMesh); })}};
  appendParameterFile(dictionaries);
  if (!confirmReplacing(dictionaries, overwrite))
    return false;

  QString error;
  for (const auto &[path, contents] : dictionaries) {
    if (!writeCaseFile(caseDirectory, path, contents, &error)) {
      emit errorOccurred(error);
      return false;
    }
  }
  if (!writeSupportingFiles())
    return false;

  // The hash must reach the disk with the file, or a reopened project would
  // report its own dictionary as edited
  for (const auto &[path, contents] : dictionaries)
    m_project->recordGeneratedFile(path, contentHash(contents));
  m_project->setMeshMethod(kMethodBlockMesh);
  return m_project->saveProject();
}

bool MeshWorkflow::confirmReplacing(const QVector<std::pair<QString, QByteArray>> &dictionaries, bool overwrite) {
  if (overwrite)
    return true;
  QStringList files, conflicts;
  for (const auto &[path, contents] : dictionaries) {
    const QString conflict = conflictOf(path, contents);
    if (!conflict.isEmpty()) {
      files << path;
      conflicts << conflict;
    }
  }
  if (files.isEmpty())
    return true;
  if (files.size() > 1) {
    for (int i = 0; i < files.size(); ++i)
      conflicts[i].prepend(files[i] + QStringLiteral(":\n"));
  }
  emit overwriteConfirmationRequired(files.join(QStringLiteral(", ")), conflicts.join(QStringLiteral("\n\n")));
  return false;
}

bool MeshWorkflow::writeSnappyFiles(bool overwrite, SnappyStage stage) {
  dropSettingsOfGonePatches();
  updateGeometryRegions();
  QDir caseDirectory(m_project->caseDirectory());
  const CaseModel &model = m_project->caseModel();
  const QStringList files = m_project->meshedGeometryFiles();
  const QStringList names = surfaceNames(files, model.blockMesh);
  const auto variant = IForkAdapter::create(FoamEnvironment::Variant::Esi);
  QMap<QString, QVector<StlPatch>> patches;
  for (int i = 0; i < files.size(); ++i)
    patches[names[i]] = model.stlPatches.value(QFileInfo(files[i]).completeBaseName());

  QVector<std::pair<QString, QByteArray>> dictionaries = {
      {kBlockMeshDict, withParameters([](const CaseModel &of) { return renderBlockMeshDict(of.blockMesh); })},
      {kSnappyHexMeshDict, withParameters([&](const CaseModel &of) {
         return renderSnappyHexMeshDict(meshingSnappy(of), of.blockMesh, names, stage, patches);
       })}};
  if (model.snappy.extractFeatures)
    dictionaries.append({variant->featureExtractDict(), withParameters([&](const CaseModel &of) {
                           return renderSurfaceFeatureExtractDict(of.snappy, names);
                         })});
  if (model.snappy.processors > 1)
    dictionaries.append({kDecomposeParDict, renderDecomposeParDict(model.snappy.processors, model.blockMesh)});
  appendParameterFile(dictionaries);
  if (!confirmReplacing(dictionaries, overwrite))
    return false;

  QString error;
  for (const auto &[path, contents] : dictionaries) {
    if (!writeCaseFile(caseDirectory.path(), path, contents, &error)) {
      emit errorOccurred(error);
      return false;
    }
  }
  if (!writeSupportingFiles())
    return false;

  // geometry/ holds the originals, so these are always replaced
  for (int i = 0; i < files.size(); ++i) {
    if (!writeTriSurface(files[i], names[i], patches[names[i]], &error)) {
      emit errorOccurred(error);
      return false;
    }
  }

  for (const auto &[path, contents] : dictionaries)
    m_project->recordGeneratedFile(path, contentHash(contents));
  return m_project->saveProject();
}

bool MeshWorkflow::canStartSnappy() {
  if (isBusy())
    return false;
  readEditedParameters();
  if (const QString reason = snappyBlockedReason(); !reason.isEmpty()) {
    emit errorOccurred(reason);
    return false;
  }
  if (m_runner->isRunning()) {
    emit errorOccurred(tr("Another OpenFOAM job is running. Stop it before meshing."));
    return false;
  }
  return true;
}

// The checks and the background mesh every run needs first
void MeshWorkflow::appendSurfaceJobs() {
  for (const QString &name : surfaceNames(m_project->meshedGeometryFiles(), m_project->caseModel().blockMesh)) {
    Job check;
    check.step = Step::SurfaceCheck;
    check.program = QStringLiteral("surfaceCheck");
    check.arguments = {kTriSurface + QLatin1Char('/') + name + QStringLiteral(".stl")};
    check.surface = name;
    m_jobs.append(check);
  }
  Job block;
  block.step = Step::BlockMesh;
  block.program = QStringLiteral("blockMesh");
  block.copyTo = kStepBlock;
  m_jobs.append(block);
}

void MeshWorkflow::appendSnappyJobs(bool reconstruct, const QString &copyTo, const QString &view) {
  const int processors = m_project->caseModel().snappy.processors;
  const bool parallel = processors > 1;
  // Before every snappyHexMesh, even a later step: the dictionary it reads may
  // have turned this on, or changed its options, since the last one
  if (m_project->caseModel().snappy.extractFeatures) {
    Job features;
    features.step = Step::FeatureExtract;
    features.program = IForkAdapter::create(FoamEnvironment::Variant::Esi)->featureExtractProgram();
    m_jobs.append(features);
  }
  if (parallel) {
    Job decompose;
    decompose.step = Step::Decompose;
    decompose.program = QStringLiteral("decomposePar");
    decompose.arguments = {QStringLiteral("-force")};
    // The mesh alone: the case's 0/ fields, once written, name the finished mesh's patches,
    // which the background block has not (v2412: "Cannot find patchField entry for xMin")
    const QString meshOnly = IForkAdapter::create(FoamEnvironment::Variant::Esi)->decomposeMeshOnly();
    if (!meshOnly.isEmpty())
      decompose.arguments << meshOnly;
    m_jobs.append(decompose);
  }
  // Into constant, with no time directory for a solver to mistake for a result
  Job snappy;
  snappy.step = Step::SnappyHexMesh;
  snappy.program = QStringLiteral("snappyHexMesh");
  snappy.arguments = {QStringLiteral("-overwrite")};
  if (parallel) {
    snappy.arguments << QStringLiteral("-parallel");
    snappy.processors = processors;
  }
  Job reconstruction;
  reconstruction.step = Step::Reconstruct;
  reconstruction.program = QStringLiteral("reconstructParMesh");
  reconstruction.arguments = {QStringLiteral("-constant"), QStringLiteral("-mergeTol"), QStringLiteral("1e-6")};
  Job &last = parallel && reconstruct ? reconstruction : snappy;
  last.copyTo = copyTo;
  last.showView = view;
  last.snappyResult = true;
  snappy.dropSerial = parallel && !reconstruct;
  m_jobs.append(snappy);
  if (parallel && reconstruct)
    m_jobs.append(reconstruction);
}

void MeshWorkflow::generateSnappyMesh(bool overwrite) {
  if (!canStartSnappy())
    return;
  m_pendingSnappy = true;
  m_pendingCfMesh = false;
  m_pendingStep.clear();
  beginOperation(std::make_unique<SnappyOperation>());
  if (!writeSnappyFiles(overwrite, SnappyStage::All))
    return endOperation(false);

  clearSnappyResults();
  setReport({});
  removeMeshCopies(kSteps);
  removeProcessorDirectories();
  removeRegionMeshes();
  m_jobCase = m_project->caseDirectory();
  m_jobs.clear();
  appendSurfaceJobs();
  appendSnappyJobs(m_project->caseModel().snappy.reconstruct, {}, kViewCurrent);
  const bool decomposed = m_project->caseModel().snappy.processors > 1 && !m_project->caseModel().snappy.reconstruct;
  appendRenumberJob(decomposed ? m_project->caseModel().snappy.processors : 1);
  // Before the check, which a mesh may fail and still be the mesh it made
  appendSplitRegionsJob(decomposed ? m_project->caseModel().snappy.processors : 1);
  Job check;
  check.step = Step::CheckMesh;
  check.program = QStringLiteral("checkMesh");
  if (decomposed) {
    check.arguments = {QStringLiteral("-parallel")};
    check.processors = m_project->caseModel().snappy.processors;
  }
  m_jobs.append(check);
  startNextJob();
  emit availabilityChanged();
}

void MeshWorkflow::runSnappyStep(const QString &step, bool overwrite) {
  const int index = kSteps.indexOf(step);
  if (index < 0 || !canStartSnappy())
    return;
  if (index > 0 && !QDir(meshCopy(kSteps[index - 1])).exists()) {
    emit errorOccurred(tr("Run the step before this one first."));
    return;
  }
  m_pendingSnappy = true;
  m_pendingCfMesh = false;
  m_pendingStep = step;
  const SnappyStage stages[] = {SnappyStage::All, SnappyStage::Castellate, SnappyStage::Snap, SnappyStage::Layers};
  beginOperation(std::make_unique<SnappyStepOperation>(QJsonObject{{QStringLiteral("step"), step}}));
  if (!writeSnappyFiles(overwrite, stages[index]))
    return endOperation(false);

  setReport({});
  removeMeshCopies(kSteps.mid(index));
  removeProcessorDirectories();
  m_jobCase = m_project->caseDirectory();
  m_jobs.clear();
  if (index == 0) {
    clearSnappyResults();
    appendSurfaceJobs();
    m_jobs.last().showView = kStepBlock;
  } else {
    if (!restoreMeshCopy(kSteps[index - 1]))
      return endOperation(false);
    // The next step and the viewport both need the whole mesh
    appendSnappyJobs(true, step, step);
  }
  startNextJob();
  emit availabilityChanged();
}

bool MeshWorkflow::applyMergeSnappySteps() {
  // Checked by mergeSnappySteps: the operation's snapshot has moved the steps' copies
  // aside already, so there is nothing left here to tell they were there
  // The case's mesh is already the last step's; the block's copy stays on display
  removeMeshCopies(kSteps.mid(1));
  emit snappyFinished();
  if (m_project->caseModel().renumberMesh) {
    // Renumbered as an operation of its own once the merge is recorded, so undoing it and
    // Allrun have its command; it shows the mesh when done
    QMetaObject::invokeMethod(this, &MeshWorkflow::renumberCurrentMesh, Qt::QueuedConnection);
    return true;
  }
  emit meshGenerated();
  announceMesh(kViewCurrent);
  checkMesh();
  return true;
}

void MeshWorkflow::reconstructMesh() {
  if (isBusy() || !meshDecomposed())
    return;
  if (m_runner->isRunning()) {
    emit errorOccurred(tr("Another OpenFOAM job is running. Stop it before reconstructing."));
    return;
  }
  Job job;
  job.step = Step::Reconstruct;
  job.program = QStringLiteral("reconstructParMesh");
  job.arguments = {QStringLiteral("-constant"), QStringLiteral("-mergeTol"), QStringLiteral("1e-6")};
  job.showView = kViewCurrent;
  m_jobCase = m_project->caseDirectory();
  m_jobs = {job};
  beginOperation(std::make_unique<ReconstructOperation>());
  startNextJob();
  emit availabilityChanged();
}

void MeshWorkflow::startNextJob() {
  if (m_jobs.isEmpty())
    return;
  const Job job = m_jobs.takeFirst();
  m_step = job.step;
  m_currentJob = job;
  m_currentSurface = job.surface;
  m_snappyPhase.clear();
  emit stepLabelChanged();
  if (!m_runner->run(job.program, job.arguments, m_jobCase, job.processors)) {
    m_step = Step::None;
    m_jobs.clear();
    endOperation(false);
    emit errorOccurred(tr("Could not start %1.").arg(job.program));
    emit availabilityChanged();
  }
}

void MeshWorkflow::confirmOverwrite() {
  if (m_pendingSnappy && !m_pendingStep.isEmpty())
    runSnappyStep(m_pendingStep, true);
  else if (m_pendingSnappy)
    generateSnappyMesh(true);
  else if (m_pendingCfMesh)
    generateCfMesh(true);
  else
    generateMesh(true);
}

void MeshWorkflow::clearSnappyResults() {
  m_surfaceReports.clear();
  m_meshWarnings.clear();
  if (!m_regionReport.isEmpty()) {
    m_regionReport.clear();
    emit regionReportChanged();
  }
  emit snappySurfacesChanged();
}

void MeshWorkflow::finishSnappy() {
  const QMap<QString, qint64> patches = meshPatches(m_jobCase);
  const BlockMeshSettings &domain = m_project->caseModel().blockMesh;
  m_meshWarnings.clear();

  // These all exit 0 with a mesh that passes checkMesh
  QStringList untouched, emptyPatches;
  const QStringList files = m_project->meshedGeometryFiles();
  const QStringList names = surfaceNames(files, domain);
  for (int i = 0; i < files.size(); ++i) {
    const QString &name = names[i];
    bool hasFaces = false;
    // An STL with several solids gives a patch per solid, name_solid
    for (auto it = patches.cbegin(); it != patches.cend(); ++it)
      hasFaces = hasFaces || ((it.key() == name || it.key().startsWith(name + QLatin1Char('_'))) && it.value() > 0);
    // Except for the ones named as patches
    QStringList missing;
    for (const StlPatch &patch : m_project->caseModel().stlPatches.value(QFileInfo(files[i]).completeBaseName())) {
      if (patches.value(patch.name) > 0)
        hasFaces = true;
      else
        missing << patch.name;
    }
    if (hasFaces)
      emptyPatches += missing;
    else
      untouched << name;
  }
  // Between two regions a surface's faces are the interface (faceZones, then patches of
  // the regions' meshes), not patches of the whole mesh: the regions' report says what is there
  if (meshingSnappy().multiRegion()) {
    untouched.clear();
    emptyPatches.clear();
  }
  if (!untouched.isEmpty())
    m_meshWarnings << tr("The mesh has no faces on %1: the STL may be outside the domain, or smaller than the cells.")
                          .arg(untouched.join(QStringLiteral(", ")));
  if (!emptyPatches.isEmpty())
    m_meshWarnings << tr("The mesh has no faces on patch %1: it may be smaller than the cells. Refine it, or it cannot take a boundary condition.")
                          .arg(emptyPatches.join(QStringLiteral(", ")));
  for (auto it = m_surfaceReports.cbegin(); it != m_surfaceReports.cend(); ++it) {
    if (it.value().value(QStringLiteral("complete")).toBool() && !it.value().value(QStringLiteral("closed")).toBool())
      m_meshWarnings << tr("%1 is not closed, so the mesh can leak through it. Check that both sides are as expected.").arg(it.key());
  }
  emit snappySurfacesChanged();
}

// What a placeholder controlDict says besides its write settings and solver, from
// FoamFile on, as the comment above it has changed between versions
static QByteArray placeholderBody(const QByteArray &contents) {
  QStringList skipped = {QStringLiteral("application")};
  for (const WriteSettings::Setting &setting : WriteSettings::all())
    skipped << setting.key;
  QByteArrayList kept;
  for (const QByteArray &line : contents.mid(qMax(qsizetype(0), contents.indexOf("FoamFile"))).split('\n')) {
    const QByteArray key = line.trimmed().split(' ').first();
    if (!skipped.contains(QString::fromLatin1(key)))
      kept << line;
  }
  return kept.join('\n');
}

// Meshing's own controlDict, unchanged since it wrote it, whose write settings are not
// the project's now: it is replaced, so a new mesh is written as the project says. A
// solver's controlDict follows them itself.
static bool isOutdatedPlaceholder(const QString &caseDirectory, const QString &path, const CaseModel &model,
                                  const QByteArray &wanted) {
  if (path != QLatin1String("system/controlDict"))
    return false;
  QFile file(QDir(caseDirectory).filePath(path));
  if (!file.open(QIODevice::ReadOnly))
    return false;
  const QByteArray contents = file.readAll();
  return contents != wanted && model.generatedFiles.value(path) == contentHash(contents) &&
         placeholderBody(contents) == placeholderBody(wanted);
}

bool MeshWorkflow::writeSupportingFiles() {
  const QString caseDirectory = m_project->caseDirectory();
  const CaseModel &model = m_project->caseModel();
  QString error;
  // Needed for the tools to start. Only ever created, so meshing never touches
  // a solver setup that exists already.
  const std::pair<QString, QByteArray> supporting[] = {
      {QStringLiteral("system/controlDict"),
       renderDefaultControlDict(model.solver, WriteSettings::controlDictLines(WriteSettings::lookupIn(model.setup.values)))},
      {QStringLiteral("system/fvSchemes"), renderDefaultFvSchemes()},
      {QStringLiteral("system/fvSolution"), renderDefaultFvSolution()}};
  for (const auto &[path, contents] : supporting) {
    if (QFile::exists(QDir(caseDirectory).filePath(path)) && !isOutdatedPlaceholder(caseDirectory, path, model, contents))
      continue;
    if (!writeCaseFile(caseDirectory, path, contents, &error)) {
      emit errorOccurred(error);
      return false;
    }
    // STORM's, so the solver's setup may replace them without asking
    m_project->recordGeneratedFile(path, contentHash(contents));
  }
  return true;
}

void MeshWorkflow::generateMesh(bool overwrite) {
  if (isBusy())
    return;
  readEditedParameters();
  if (const QString reason = blockedReason(); !reason.isEmpty()) {
    emit errorOccurred(reason);
    return;
  }
  if (m_runner->isRunning()) {
    emit errorOccurred(tr("Another OpenFOAM job is running. Stop it before meshing."));
    return;
  }
  m_pendingSnappy = false;
  m_pendingCfMesh = false;
  beginOperation(std::make_unique<BlockMeshOperation>());
  if (!writeDictionaries(overwrite))
    return endOperation(false);

  clearSnappyResults();
  setReport({});
  removeMeshCopies(kSteps);
  removeProcessorDirectories();
  m_jobCase = m_project->caseDirectory();
  // Checked straight away, as a snappy mesh is
  Job block;
  block.step = Step::BlockMesh;
  block.program = QStringLiteral("blockMesh");
  block.showView = kViewCurrent;
  m_jobs = {block};
  appendRenumberJob(1);
  Job check;
  check.step = Step::CheckMesh;
  check.program = QStringLiteral("checkMesh");
  m_jobs.append(check);
  startNextJob();
  emit availabilityChanged();
}

void MeshWorkflow::checkMesh() {
  if (isBusy() || !hasMesh())
    return;
  if (m_runner->isRunning()) {
    emit errorOccurred(tr("Another OpenFOAM job is running. Stop it before checking the mesh."));
    return;
  }
  setReport({});
  m_currentJob = {};
  m_jobCase = m_project->caseDirectory();
  m_step = Step::CheckMesh;
  emit availabilityChanged();
  const int processors = meshDecomposed() ? processorDirectories(m_jobCase).size() : 1;
  m_runner->run(QStringLiteral("checkMesh"), processors > 1 ? QStringList{QStringLiteral("-parallel")} : QStringList{},
                m_jobCase, processors);
}

void MeshWorkflow::setInstallation(const QString &path) {
  FoamEnvironment::Variant variant = FoamEnvironment::Variant::Esi;
  QVersionNumber version;
  if (!FoamEnvironment::peekRelease(path, variant, version)) {
    variant = FoamEnvironment::Variant::Esi;
    version = {};
  }
  m_installation = path;
  m_foamAdapter = IForkAdapter::create(variant, version);
  emit meshImportFormatsChanged();
}

QVariantList MeshWorkflow::meshImportFormats() const {
  const IForkAdapter &adapter = m_foamAdapter ? *m_foamAdapter : defaultFoamAdapter();
  std::function<bool(const QString &)> installed;
  if (!m_installation.isEmpty())
    installed = [path = m_installation](const QString &program) { return FoamEnvironment::hasProgram(path, program); };
  QVariantList list;
  for (const MeshImport::Format &format : MeshImport::formats())
    list << MeshImport::describe(format, adapter, installed);
  return list;
}

void MeshWorkflow::importFluentMesh(const QString &file, double scale) {
  importMesh(QStringLiteral("fluent"), file, scale);
}

void MeshWorkflow::importMesh(const QString &formatId, const QString &file, double scale, const QString &options) {
  if (isBusy())
    return;
  const MeshImport::Format *format = MeshImport::format(formatId);
  if (!format) {
    emit errorOccurred(tr("STORM does not know the mesh format %1.").arg(formatId));
    return;
  }
  if (!m_project->hasCase()) {
    emit errorOccurred(tr("Create or open a project with an OpenFOAM case."));
    return;
  }
  const IForkAdapter &adapter = m_foamAdapter ? *m_foamAdapter : defaultFoamAdapter();
  const QString program = adapter.meshConverter(format->id);
  const bool scales = MeshImport::scales(*format, adapter.forkKey());
  {
    std::function<bool(const QString &)> installed;
    if (!m_installation.isEmpty())
      installed = [path = m_installation](const QString &name) { return FoamEnvironment::hasProgram(path, name); };
    const QVariantMap described = MeshImport::describe(*format, adapter, installed);
    if (!described.value(QStringLiteral("available")).toBool()) {
      emit errorOccurred(described.value(QStringLiteral("reason")).toString());
      return;
    }
  }
  if (scales && (!std::isfinite(scale) || scale <= 0)) {
    emit errorOccurred(tr("The mesh's scale must be greater than zero."));
    return;
  }
  const QString absolute = QFileInfo(file).absoluteFilePath();
  if (const QString problem = MeshImport::inputProblem(*format, absolute); !problem.isEmpty()) {
    emit errorOccurred(problem);
    return;
  }
  if (m_runner->isRunning()) {
    emit errorOccurred(tr("Another OpenFOAM job is running. Stop it before importing a mesh."));
    return;
  }
  const QJsonDocument parsed = QJsonDocument::fromJson(options.toUtf8());
  const QVariantMap values = parsed.isObject() ? parsed.object().toVariantMap() : QVariantMap();
  if (!writeSupportingFiles())
    return;

  QDir caseDirectory(m_project->caseDirectory());
  removeImportCopies(caseDirectory);
  // The converter reads every file of a set, so any path it cannot read moves them all
  const QStringList files = MeshImport::inputFiles(*format, absolute);
  QString source = absolute;
  // A CaseFile is copied into the case anyway
  const bool unreadable = format->input != MeshImport::Format::Input::CaseFile
                          && std::any_of(files.cbegin(), files.cend(),
                                         [](const QString &path) { return !foamPathProblem(path).isEmpty(); });
  if (unreadable) {
    for (const QString &path : files) {
      // A gzipped file keeps both extensions, as the converter finds it by them
      const QString name = QFileInfo(path).fileName();
      const QString suffix = name.endsWith(QLatin1String(".gz"), Qt::CaseInsensitive)
                                 ? QFileInfo(name.chopped(3)).suffix() + QStringLiteral(".gz")
                                 : QFileInfo(name).suffix();
      const QString copy = suffix.isEmpty() ? kImportCopy : kImportCopy + QLatin1Char('.') + suffix;
      if (!QFile::copy(path, caseDirectory.filePath(copy))) {
        removeImportCopies(caseDirectory);
        emit errorOccurred(tr("Cannot copy the mesh file into the case: %1").arg(path));
        return;
      }
      if (path == absolute)
        source = copy;
    }
  }
  // The converter writes a mesh even from an unreadable file, so the old one
  // stays safe until the new one is known to be good
  QDir(caseDirectory.filePath(kPolyMeshBackup)).removeRecursively();
  if (caseDirectory.exists(kPolyMesh) && !caseDirectory.rename(kPolyMesh, kPolyMeshBackup)) {
    removeImportCopies(caseDirectory);
    emit errorOccurred(tr("Cannot set the current mesh aside: %1").arg(caseDirectory.filePath(kPolyMesh)));
    return;
  }

  const QStringList arguments = MeshImport::arguments(*format, adapter.forkKey(), source, scale, values);
  setReport({});
  m_currentJob = {};
  m_importing = {QFileInfo(file).fileName(), scales ? scale : 1.0, format->id};
  m_jobCase = caseDirectory.path();
  m_step = Step::ImportMesh;
  emit availabilityChanged();
  beginOperation(std::make_unique<ImportMeshOperation>(
      QJsonObject{{QStringLiteral("file"), m_importing.file}, {QStringLiteral("scale"), m_importing.scale},
                  {QStringLiteral("format"), format->id}}));
  // A dictionary goes where its program reads it, after the operation's snapshot of
  // system/, which an undo brings back; a failure puts back the file it replaced
  m_caseFileBefore = {};
  if (format->input == MeshImport::Format::Input::CaseFile) {
    const QString target = caseDirectory.filePath(format->caseFile);
    QFile previous(target);
    m_caseFileBefore = {format->caseFile, previous.exists(), {},
                        m_project->caseModel().generatedFiles.value(format->caseFile)};
    if (previous.exists() && previous.open(QIODevice::ReadOnly))
      m_caseFileBefore.contents = previous.readAll();
    previous.close();
    if (QFileInfo(target).canonicalFilePath() != QFileInfo(absolute).canonicalFilePath()) {
      QDir().mkpath(QFileInfo(target).path());
      QFile::remove(target);
      if (!QFile::copy(absolute, target)) {
        caseDirectory.rename(kPolyMeshBackup, kPolyMesh);
        restoreCaseFile();
        emit errorOccurred(tr("Cannot copy %1 into the case: %2").arg(QFileInfo(absolute).fileName(), target));
        endOperation(false);
        m_step = Step::None;
        emit availabilityChanged();
        return;
      }
      QFile(target).setPermissions(QFile(target).permissions() | QFileDevice::WriteOwner);
    }
    // The user's dictionary now, not one STORM wrote: Box Domain asks before replacing it
    m_project->recordGeneratedFile(format->caseFile, QString());
  }
  m_runner->run(program, arguments, m_jobCase);
}

void MeshWorkflow::restoreCaseFile() {
  if (m_caseFileBefore.path.isEmpty())
    return;
  const QString target = QDir(m_jobCase).filePath(m_caseFileBefore.path);
  QFile::remove(target);
  if (m_caseFileBefore.existed) {
    QFile file(target);
    if (file.open(QIODevice::WriteOnly))
      file.write(m_caseFileBefore.contents);
  }
  m_project->recordGeneratedFile(m_caseFileBefore.path, m_caseFileBefore.hash);
  m_caseFileBefore = {};
}

void MeshWorkflow::finishImport() {
  QDir caseDirectory(m_jobCase);
  removeImportCopies(caseDirectory);

  const FoamJobRunner::State state = m_runner->state();
  const bool completed = state == FoamJobRunner::State::Completed;
  const bool hasCells = meshCells(m_jobCase) > 0;
  if (!completed || !hasCells || m_jobCase != m_project->caseDirectory()) {
    QDir(caseDirectory.filePath(kPolyMesh)).removeRecursively();
    caseDirectory.rename(kPolyMeshBackup, kPolyMesh);
    restoreCaseFile();
    emit availabilityChanged();
    if (state == FoamJobRunner::State::Failed)
      emit errorOccurred(tr("%1 See the Console or the log: %2")
                             .arg(m_runner->errorString(), m_runner->logFilePath()));
    else if (completed && !hasCells) {
      // Converters exit 0 for a file they cannot understand
      const MeshImport::Format *format = MeshImport::format(m_importing.format);
      const IForkAdapter &adapter = m_foamAdapter ? *m_foamAdapter : defaultFoamAdapter();
      emit errorOccurred(tr("%1 holds no mesh that %2 can read. It needs: %3")
                             .arg(m_importing.file, adapter.meshConverter(m_importing.format),
                                  format ? format->summary : QString()));
    }
    endOperation(false);
    m_checkAfterImport = false;
    m_importPatchNames.clear();
    return;
  }

  QDir(caseDirectory.filePath(kPolyMeshBackup)).removeRecursively();
  renameImportedPatches();
  m_caseFileBefore = {};
  removeMeshCopies(kSteps);
  removeProcessorDirectories();
  m_project->setImportedMesh(m_importing);
  m_project->saveProject();
  endOperation(true);
  emit domainChanged();
  emit meshGenerated();
  announceMesh(kViewCurrent);
  if (std::exchange(m_checkAfterImport, false))
    checkMesh();
}

// The converter names an example's patches after its file's (ansysToFoam's patch1, ...): the
// example gives them names that say what they are. Only the boundary file names them yet, and
// the example's settings already use the new names, so they are renamed in place, not as an
// operation that would carry the old names' settings over
void MeshWorkflow::renameImportedPatches() {
  const QMap<QString, QString> names = std::exchange(m_importPatchNames, {});
  if (names.isEmpty())
    return;
  const QString relative = kPolyMesh + QStringLiteral("/boundary");
  QFile file(QDir(m_jobCase).filePath(relative));
  if (!file.open(QIODevice::ReadOnly))
    return;
  QString text = QString::fromLatin1(file.readAll());
  file.close();
  for (auto it = names.cbegin(); it != names.cend(); ++it) {
    const QRegularExpression entry(QStringLiteral("^(\\s*)") + QRegularExpression::escape(it.key()) + QStringLiteral("(\\s*\\{)"),
                                   QRegularExpression::MultilineOption);
    text.replace(entry, QStringLiteral("\\1") + it.value() + QStringLiteral("\\2"));
  }
  QString error;
  if (!writeCaseFile(m_jobCase, relative, text.toLatin1(), &error))
    emit errorOccurred(error);
  else
    Logger::info(QStringLiteral("The example's patches named: %1").arg(QStringList(names.values()).join(QStringLiteral(", "))));
}

QString MeshWorkflow::stlFile(const QString &id) const {
  for (const QString &file : m_project->geometryFiles()) {
    if (QFileInfo(file).completeBaseName() == id)
      return file;
  }
  return {};
}

bool MeshWorkflow::startStlJob(Step step, const QString &id, const QString &program, const QStringList &arguments) {
  if (isBusy())
    return false;
  if (!m_project->hasCase()) {
    emit errorOccurred(tr("Create or open a project with an OpenFOAM case."));
    return false;
  }
  if (m_runner->isRunning()) {
    emit errorOccurred(tr("Another OpenFOAM job is running. Stop it before changing an STL."));
    return false;
  }
  const QString file = stlFile(id);
  if (file.isEmpty()) {
    emit errorOccurred(tr("The project has no STL file named %1.").arg(id));
    return false;
  }
  if (!writeSupportingFiles())
    return false;
  QDir caseDirectory(m_project->caseDirectory());
  const QString input = step == Step::StlSplit     ? kStlSplitInput
                        : step == Step::StlConvert ? kStlBinaryInput
                                                   : kStlEditInput;
  caseDirectory.mkpath(QFileInfo(input).path());
  for (const QString &leftover : {kStlEditInput, kStlEditOutput, kStlBinaryInput, kStlSplitInput, kStlSplitOutput})
    caseDirectory.remove(leftover);
  if (!QFile::copy(file, caseDirectory.filePath(input))) {
    emit errorOccurred(tr("Cannot copy %1 into the case.").arg(file));
    return false;
  }
  m_stlJobId = id;
  m_currentJob = {};
  m_jobCase = caseDirectory.path();
  m_step = step;
  emit availabilityChanged();
  if (step != Step::StlCheck && step != Step::StlConvert)
    beginOperation(std::make_unique<StlFileOperation>(QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("tool"), stlTool(step, arguments)}}));
  m_runner->run(program, arguments, m_jobCase);
  return true;
}

void MeshWorkflow::scaleStl(const QString &id, double x, double y, double z) {
  if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || x <= 0 || y <= 0 || z <= 0) {
    emit errorOccurred(tr("Scale factors must be numbers above zero."));
    return;
  }
  if (x == 1 && y == 1 && z == 1)
    return;
  startStlJob(Step::StlTransform, id, QStringLiteral("surfaceTransformPoints"),
              {QStringLiteral("-write-scale"),
               QStringLiteral("(%1 %2 %3)").arg(x, 0, 'g', 17).arg(y, 0, 'g', 17).arg(z, 0, 'g', 17), kStlEditInput, kStlEditOutput});
}

QVariantList MeshWorkflow::stlUnits() const {
  QVariantList units;
  const auto add = [&units](const QString &id, const QString &label, double metres) {
    units << QVariantMap{{QStringLiteral("id"), id}, {QStringLiteral("label"), label}, {QStringLiteral("metres"), metres}};
  };
  add(QStringLiteral("m"), tr("Metres (m)"), 1);
  add(QStringLiteral("cm"), tr("Centimetres (cm)"), 0.01);
  add(QStringLiteral("mm"), tr("Millimetres (mm)"), 0.001);
  add(QStringLiteral("in"), tr("Inches (in)"), 0.0254);
  add(QStringLiteral("ft"), tr("Feet (ft)"), 0.3048);
  return units;
}

void MeshWorkflow::setStlUnit(const QString &id, const QString &unit) {
  for (const QVariant &entry : stlUnits()) {
    const QVariantMap map = entry.toMap();
    if (map.value(QStringLiteral("id")).toString() == unit) {
      const double metres = map.value(QStringLiteral("metres")).toDouble();
      m_stlTool = QStringLiteral("unit");
      scaleStl(id, metres, metres, metres);
      m_stlTool.clear();
      return;
    }
  }
  emit errorOccurred(tr("Unknown unit %1.").arg(unit));
}

void MeshWorkflow::translateStl(const QString &id, double x, double y, double z) {
  if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
    emit errorOccurred(tr("A translation needs three numbers."));
    return;
  }
  if (x == 0 && y == 0 && z == 0)
    return;
  startStlJob(Step::StlTransform, id, QStringLiteral("surfaceTransformPoints"),
              {QStringLiteral("-translate"),
               QStringLiteral("(%1 %2 %3)").arg(x, 0, 'g', 17).arg(y, 0, 'g', 17).arg(z, 0, 'g', 17), kStlEditInput, kStlEditOutput});
}

void MeshWorkflow::rotateStl(const QString &id, int axis, double degrees, bool aboutOrigin) {
  if (axis < 0 || axis > 2 || !std::isfinite(degrees)) {
    emit errorOccurred(tr("A rotation needs an axis and an angle."));
    return;
  }
  if (degrees == 0)
    return;
  const char *const options[] = {"-rotate-x", "-rotate-y", "-rotate-z"};
  QStringList arguments{QLatin1String(options[axis]), QString::number(degrees, 'g', 17)};
  if (!aboutOrigin)
    arguments << QStringLiteral("-auto-centre");
  startStlJob(Step::StlTransform, id, QStringLiteral("surfaceTransformPoints"), arguments + QStringList{kStlEditInput, kStlEditOutput});
}

void MeshWorkflow::splitStl(const QString &id, double featureAngle) {
  if (!std::isfinite(featureAngle) || featureAngle <= 0 || featureAngle >= 180) {
    emit errorOccurred(tr("The angle must be between 0 and 180 degrees."));
    return;
  }
  if (isBusy() || !m_project->hasCase())
    return;
  QString error;
  const QByteArray dict = renderSurfacePatchDict(QFileInfo(kStlSplitInput).fileName(), featureAngle);
  if (!writeCaseFile(m_project->caseDirectory(), kStlSplitDict, dict, &error)) {
    emit errorOccurred(error);
    return;
  }
  if (!startStlJob(Step::StlSplit, id, QStringLiteral("surfacePatch"), {QStringLiteral("-dict"), kStlSplitDict}))
    QDir(m_project->caseDirectory()).remove(kStlSplitDict);
}

void MeshWorkflow::replaceStl(const QString &output, QString *error) {
  const QString file = stlFile(m_stlJobId);
  const QString previous = file + QStringLiteral(".previous");
  QFile::remove(previous);
  if (QFileInfo(output).size() == 0) {
    *error = tr("%1 wrote nothing, so %2 is unchanged.").arg(QStringLiteral("The tool"), m_stlJobId);
  } else if (file.isEmpty() || !QFile::rename(file, previous)) {
    *error = tr("Cannot replace %1.").arg(file);
  } else if (!QFile::rename(output, file)) {
    QFile::rename(previous, file);
    *error = tr("Cannot replace %1.").arg(file);
  } else {
    QFile::remove(previous);
    // What surfaceCheck said was about the old file
    const QStringList files = m_project->geometryFiles();
    if (const int index = files.indexOf(file); index >= 0)
      m_surfaceReports.remove(surfaceNames(files, m_project->caseModel().blockMesh)[index]);
    emit snappySurfacesChanged();
    emit stlEdited(file);
  }
}

bool MeshWorkflow::convertBinaryStls() {
  if (isBusy() || m_runner->isRunning() || !m_project->hasCase())
    return false;
  for (const QString &file : m_project->geometryFiles()) {
    const QString key = file + QLatin1Char('@') + QString::number(QFileInfo(file).lastModified().toMSecsSinceEpoch());
    if (m_unconvertibleStls.contains(key) || !isBinaryStl(file))
      continue;
    // Tried once: a failure is reported and not repeated for this file
    m_unconvertibleStls.insert(key);
    const QString id = QFileInfo(file).completeBaseName();
    Logger::info(tr("%1 is a binary STL; converting it to ASCII with surfaceConvert, as OpenFOAM reads ASCII STL reliably.")
                     .arg(QFileInfo(file).fileName()));
    return startStlJob(Step::StlConvert, id, QStringLiteral("surfaceConvert"), {kStlBinaryInput, kStlEditOutput});
  }
  return false;
}

void MeshWorkflow::checkStl(const QString &id) {
  startStlJob(Step::StlCheck, id, QStringLiteral("surfaceCheck"), {kStlEditInput});
}

void MeshWorkflow::cleanStl(const QString &id, double minLength, double minQuality) {
  if (!std::isfinite(minLength) || !std::isfinite(minQuality) || minLength < 0 || minQuality < 0 || minQuality > 1) {
    emit errorOccurred(tr("The minimum length must be zero or more, and the minimum quality from 0 to 1."));
    return;
  }
  startStlJob(Step::StlClean, id, QStringLiteral("surfaceClean"),
              {kStlEditInput, QString::number(minLength, 'g', 15), QString::number(minQuality, 'g', 15), kStlEditOutput});
}

void MeshWorkflow::subsetStl(const QString &id, const QVariantList &min, const QVariantList &max, bool keepInside) {
  std::array<double, 3> low{}, high{};
  bool valid = min.size() == 3 && max.size() == 3;
  for (int axis = 0; valid && axis < 3; ++axis) {
    bool lowOk = false, highOk = false;
    low[axis] = min[axis].toDouble(&lowOk);
    high[axis] = max[axis].toDouble(&highOk);
    valid = lowOk && highOk && std::isfinite(low[axis]) && std::isfinite(high[axis]) && low[axis] < high[axis];
  }
  if (!valid) {
    emit errorOccurred(tr("The box needs a minimum below its maximum along each axis."));
    return;
  }
  if (isBusy() || !m_project->hasCase())
    return;
  QString error;
  if (!writeCaseFile(m_project->caseDirectory(), kStlSubsetDict, renderSurfaceSubsetDict(low, high, !keepInside), &error)) {
    emit errorOccurred(error);
    return;
  }
  if (!startStlJob(Step::StlSubset, id, QStringLiteral("surfaceSubset"), {kStlSubsetDict, kStlEditInput, kStlEditOutput}))
    QDir(m_project->caseDirectory()).remove(kStlSubsetDict);
}

struct MeshWorkflow::CadConversion {
  struct Item {
    QString id;
    bool fluid = false;
    QString step;
    QStringList ports;
    bool hasLocation = false;
    std::array<double, 3> location{};
    QString stl;
    GeometryConverter::Result result;
  };
  std::vector<Item> items;
  GeometryConverter::StepOptions options;
  std::unique_ptr<QTemporaryDir> directory;
};

void MeshWorkflow::convertCad(const QStringList &ids, const QVariantMap &options) {
  if (isBusy() || ids.isEmpty())
    return;
  if (!m_project->hasProject()) {
    emit errorOccurred(tr("Create or open a project first."));
    return;
  }
  auto conversion = std::make_shared<CadConversion>();
  conversion->options = GeometryConverter::stepOptions(options);
  conversion->directory = std::make_unique<QTemporaryDir>();
  if (!conversion->directory->isValid()) {
    emit errorOccurred(tr("Cannot create a temporary directory for the STLs: %1").arg(conversion->directory->errorString()));
    return;
  }
  QJsonArray convertedIds;
  for (const QString &id : ids) {
    const CadItem *item = m_project->cadItem(id);
    if (!item)
      continue;
    CadConversion::Item entry;
    entry.id = id;
    entry.fluid = item->isFluid();
    entry.step = m_project->projectPath(item->file);
    for (const QString &port : item->ports)
      entry.ports << m_project->projectPath(port);
    entry.hasLocation = item->hasLocation;
    entry.location = item->location;
    // Named as the STL it becomes: ProjectManager names its copy after the file
    entry.stl = QDir(conversion->directory->path()).filePath(id + QStringLiteral(".stl"));
    conversion->items.push_back(entry);
    convertedIds.append(id);
  }
  if (conversion->items.empty())
    return;
  m_cadProject = m_project->filePath();
  m_step = Step::CadConvert;
  Logger::info(tr("Converting %1 to STL for meshing…").arg(shortList(ids)));
  emit availabilityChanged();
  beginOperation(std::make_unique<ConvertCadOperation>(QJsonObject{{QStringLiteral("ids"), convertedIds}}));
  m_cadThread = QThread::create([conversion] {
    // Up to four items at once: their reading and writing take turns
    // (stepExchangeMutex), their meshing, most of the time, does not
    std::atomic<size_t> next{0};
    const auto work = [&conversion, &next] {
      for (size_t i = next++; i < conversion->items.size(); i = next++) {
        CadConversion::Item &item = conversion->items[i];
        item.result = item.fluid ? GeometryConverter::fluidToStl(item.step, item.ports, item.stl, conversion->options)
                                 : GeometryConverter::stepToStl(item.step, item.stl, conversion->options);
      }
    };
    std::vector<std::thread> workers;
    for (size_t i = 1; i < std::min<size_t>(conversion->items.size(), 4); ++i)
      workers.emplace_back(work);
    work();
    for (std::thread &worker : workers)
      worker.join();
  });
  connect(m_cadThread, &QThread::finished, this, [this, conversion] {
    m_cadThread->deleteLater();
    m_cadThread = nullptr;
    finishCadConversion(conversion);
  });
  m_cadThread->start();
}

void MeshWorkflow::finishCadConversion(const std::shared_ptr<CadConversion> &conversion) {
  m_step = Step::None;
  // The project closed or changed while it ran
  if (m_project->filePath() != m_cadProject) {
    endOperation(false);
    emit availabilityChanged();
    return;
  }
  QStringList errors;
  QStringList paths;
  // The patch names this conversion gives, for the next fluid's to differ from
  QStringList givenNames;
  QVector<ProjectManager::CadStl> toAdopt;
  for (const CadConversion::Item &item : conversion->items) {
    for (const QString &warning : item.result.warnings)
      Logger::warning(QStringLiteral("%1: %2").arg(item.id, warning));
    if (!item.result.error.isEmpty()) {
      errors << item.result.error;
      continue;
    }
    // A fluid's walls and ports are its patches; a part's bodies stay parts, as walls. A
    // second fluid's walls and port_0 would take the first's names, which snappyHexMesh
    // would merge: its own are then <fluid>_walls, ...
    QVector<StlPatch> patches;
    if (item.fluid) {
      QStringList taken;
      const CaseModel &model = m_project->caseModel();
      for (auto it = model.stlPatches.cbegin(); it != model.stlPatches.cend(); ++it) {
        if (it.key() == item.id)
          continue;
        for (const StlPatch &patch : it.value())
          taken << patch.name;
      }
      taken += givenNames;
      bool clash = false;
      for (const QString &solid : item.result.parts)
        clash = clash || taken.contains(solid);
      for (const QString &solid : item.result.parts) {
        const QString name = clash ? item.id + QLatin1Char('_') + solid : solid;
        patches.append(StlPatch{name, StlPatch::typeFromName(solid), {solid}, false});
        givenNames << name;
      }
    }
    toAdopt.append({item.id, item.stl, patches});
  }
  // All at once: one save, and the view reloads once
  const QStringList adopted = m_project->adoptCadStls(toAdopt);
  for (const CadConversion::Item &item : conversion->items) {
    if (!item.result.error.isEmpty())
      continue;
    if (!adopted.contains(item.id)) {
      errors << tr("Cannot add the STL of %1 to the project.").arg(item.id);
      continue;
    }
    Logger::info(tr("%1 converted: %n triangle(s), solids %2", "", int(item.result.triangles))
                     .arg(item.id, shortList(item.result.parts)));
    paths << stlFile(item.id);
    if (item.fluid && item.hasLocation && !m_project->caseModel().importedMesh.exists()) {
      SnappySettings settings = m_project->caseModel().snappy;
      settings.location = item.location;
      settings.hasLocation = true;
      setSnappySettings(settings);
      m_pendingLocation = {item.location[0], item.location[1], item.location[2]};
      m_pendingSelection = item.id;
    }
  }
  endOperation(!paths.isEmpty());
  emit stlPatchesChanged();
  emit availabilityChanged();
  if (!errors.isEmpty())
    emit errorOccurred(errors.join(QStringLiteral("\n\n")));
  emit cadConverted(paths);
}

struct MeshWorkflow::GeometrySplitJob {
  QString id;
  QString name;
  bool stl = true;
  bool fluid = false;
  QString source;
  QString capName;
  PlaneSplit::Plane plane;
  std::unique_ptr<QTemporaryDir> directory;
  // The location in mesh, or a CAD fluid's point inside, to keep inside what is kept
  bool hasLocation = false;
  std::array<double, 3> location{};
  // Results
  QString error;
  QStringList warnings;
  QString output;
  QString cap;
  QStringList parts;
  bool movedLocation = false;
  std::array<double, 3> newLocation{};
};

void MeshWorkflow::splitGeometry(const QString &id, const QString &kind, const QVariantList &origin, const QVariantList &normal,
                                 const QString &capName) {
  if (isBusy())
    return;
  if (!m_project->hasProject()) {
    emit errorOccurred(tr("Create or open a project first."));
    return;
  }
  if (origin.size() != 3 || normal.size() != 3) {
    emit errorOccurred(tr("The plane needs a point and a normal."));
    return;
  }
  auto job = std::make_shared<GeometrySplitJob>();
  job->id = id;
  job->stl = kind != QLatin1String("cad");
  for (int k = 0; k < 3; ++k) {
    job->plane.origin[size_t(k)] = origin[k].toDouble();
    job->plane.normal[size_t(k)] = normal[k].toDouble();
  }
  if (std::hypot(job->plane.normal[0], job->plane.normal[1], job->plane.normal[2]) <= 0) {
    emit errorOccurred(tr("The plane's normal has no length."));
    return;
  }
  QString cap = capName.trimmed();
  QStringList none;
  job->capName = GeometryConverter::partName(cap.isEmpty() ? QStringLiteral("symmetry") : cap, none, QStringLiteral("symmetry"));
  job->directory = std::make_unique<QTemporaryDir>();
  if (!job->directory->isValid()) {
    emit errorOccurred(tr("Cannot create a temporary directory: %1").arg(job->directory->errorString()));
    return;
  }
  job->name = m_project->uniqueGeometryId(id + QStringLiteral("_half"));
  const QDir staging(job->directory->path());
  if (job->stl) {
    job->source = stlFile(id);
    if (job->source.isEmpty()) {
      emit errorOccurred(tr("The project has no STL named %1.").arg(id));
      return;
    }
    job->output = staging.filePath(job->name + QStringLiteral(".stl"));
    const SnappySettings &snappy = m_project->caseModel().snappy;
    job->hasLocation = snappy.hasLocation;
    job->location = snappy.location;
  } else {
    const CadItem *item = m_project->cadItem(id);
    if (!item) {
      emit errorOccurred(tr("The project has no CAD item named %1.").arg(id));
      return;
    }
    job->source = m_project->projectPath(item->file);
    job->fluid = item->isFluid();
    job->output = staging.filePath(job->name + QStringLiteral(".step"));
    if (job->fluid) {
      // Its ports go with it, and its cut becomes one more
      staging.mkpath(QStringLiteral("ports"));
      for (const QString &port : item->ports) {
        const QString base = QFileInfo(port).completeBaseName();
        QFile::copy(m_project->projectPath(port), staging.filePath(QStringLiteral("ports/") + base + QStringLiteral(".step")));
        job->parts << base;
      }
      QStringList taken = job->parts;
      job->capName = GeometryConverter::partName(job->capName, taken);
      job->hasLocation = true;
      job->location = item->hasLocation ? item->location : job->plane.origin;
    }
  }
  m_cadProject = m_project->filePath();
  m_currentSurface = id;
  m_step = Step::GeometrySplit;
  Logger::info(tr("Splitting %1 by the plane through (%2) along (%3)…")
                   .arg(id, QStringLiteral("%1 %2 %3").arg(origin[0].toDouble()).arg(origin[1].toDouble()).arg(origin[2].toDouble()),
                        QStringLiteral("%1 %2 %3").arg(normal[0].toDouble()).arg(normal[1].toDouble()).arg(normal[2].toDouble())));
  emit availabilityChanged();
  beginOperation(std::make_unique<SplitGeometryOperation>(
      QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("name"), job->name}}));
  m_cadThread = QThread::create([job] {
    if (job->stl) {
      const PlaneSplit::Result result = PlaneSplit::splitStl(job->source, job->output, job->plane, job->capName);
      job->error = result.error;
      job->warnings = result.warnings;
      job->cap = result.cap;
      job->parts = result.parts;
      if (!job->error.isEmpty() || !job->hasLocation || PlaneSplit::keeps(job->plane, job->location))
        return;
      // A symmetric shape's mirror image of the point is inside it too
      const auto mirror = PlaneSplit::mirrored(job->plane, job->location);
      if (!stlClosure(job->output).closed() || stlContains(job->output, mirror)) {
        job->movedLocation = true;
        job->newLocation = mirror;
      }
      return;
    }
    const QString capFile = job->fluid ? QDir(job->directory->path()).filePath(QStringLiteral("ports/") + job->capName + QStringLiteral(".step"))
                                       : QString();
    const GeometryConverter::StepSplit result =
        GeometryConverter::splitStep(job->source, job->output, job->plane, capFile, job->fluid ? &job->location : nullptr);
    job->error = result.error;
    job->warnings = result.warnings;
    if (result.hasCap)
      job->cap = job->capName;
    if (job->fluid) {
      if (result.hasCap)
        job->parts << job->capName;
      job->movedLocation = result.hasLocation;
      job->newLocation = result.location;
    }
  });
  connect(m_cadThread, &QThread::finished, this, [this, job] {
    m_cadThread->deleteLater();
    m_cadThread = nullptr;
    finishGeometrySplit(job);
  });
  m_cadThread->start();
}

void MeshWorkflow::finishGeometrySplit(const std::shared_ptr<GeometrySplitJob> &job) {
  m_step = Step::None;
  m_currentSurface.clear();
  if (m_project->filePath() != m_cadProject) {
    endOperation(false);
    emit availabilityChanged();
    return;
  }
  for (const QString &warning : job->warnings)
    Logger::warning(QStringLiteral("%1: %2").arg(job->id, warning));
  if (!job->error.isEmpty()) {
    endOperation(false);
    emit availabilityChanged();
    emit errorOccurred(tr("Cannot split %1: %2").arg(job->id, job->error));
    emit geometrySplit({}, {});
    return;
  }
  QString path;
  bool added = false;
  if (job->stl) {
    // Its patches, of the parts it still has, and the cut as a symmetry patch
    QVector<StlPatch> patches;
    QStringList names;
    for (StlPatch patch : m_project->caseModel().stlPatches.value(job->id)) {
      if (patch.rest)
        continue;
      patch.parts.erase(std::remove_if(patch.parts.begin(), patch.parts.end(),
                                       [&](const QString &part) { return !job->parts.contains(part); }),
                        patch.parts.end());
      if (patch.parts.isEmpty())
        continue;
      names << patch.name;
      patches.append(patch);
    }
    if (!job->cap.isEmpty())
      patches.append(StlPatch{GeometryConverter::partName(job->cap, names), QStringLiteral("symmetry"), {job->cap}, false});
    added = m_project->addSplitStl(job->id, job->output, {});
    path = stlFile(job->name);
    // Once its file is in the project, which the rest is worked out from
    if (added && !patches.isEmpty())
      replaceStlPatches(job->name, patches);
    if (added) {
      Logger::info(tr("%1 split: %2 is the part kept, %3 its cut").arg(job->id, job->name, job->cap.isEmpty() ? tr("nothing") : job->cap));
      // The domain fits the part, and the point in the fluid stays in it
      m_pendingSelection = job->name;
      if (job->movedLocation) {
        SnappySettings settings = m_project->caseModel().snappy;
        settings.location = job->newLocation;
        settings.hasLocation = true;
        setSnappySettings(settings);
        m_pendingLocation = {job->newLocation[0], job->newLocation[1], job->newLocation[2]};
        Logger::info(tr("The location in mesh moved to its mirror image, (%1 %2 %3), on the side kept.")
                         .arg(job->newLocation[0]).arg(job->newLocation[1]).arg(job->newLocation[2]));
      }
    }
  } else {
    CadItem item;
    item.id = job->name;
    const CadItem *source = m_project->cadItem(job->id);
    item.kind = source ? source->kind : QStringLiteral("part");
    item.ports = job->fluid ? job->parts : QStringList();
    item.hasLocation = job->movedLocation;
    item.location = job->newLocation;
    QString error;
    added = m_project->addSplitCad(job->id, item, job->directory->path(), &error);
    if (!added)
      emit errorOccurred(error);
    else
      Logger::info(tr("%1 split: %2 is the part kept%3").arg(job->id, job->name,
                                                         job->cap.isEmpty() ? QString() : tr(", its cut the port %1").arg(job->cap)));
  }
  endOperation(added);
  emit stlPatchesChanged();
  emit availabilityChanged();
  emit geometrySplit(added ? job->name : QString(), added ? path : QString());
}

void MeshWorkflow::finishStlRepair(Step step, QString *error) {
  // Both tools write their statistics before and after: surfaceClean as
  // "Triangles : N in M region(s)", surfaceSubset as "faces : N (tri:N ...)"
  QFile log(m_runner->logFilePath());
  const QString text = log.open(QIODevice::ReadOnly) ? QString::fromLocal8Bit(log.readAll()) : QString();
  static const QRegularExpression countLine(QStringLiteral("^\\s*(?:Triangles|faces)\\s*:\\s*(\\d+)"),
                                            QRegularExpression::MultilineOption);
  QList<int> counts;
  for (auto match = countLine.globalMatch(text); match.hasNext();)
    counts << match.next().captured(1).toInt();
  const QString tool = step == Step::StlClean ? QStringLiteral("clean") : QStringLiteral("subset");
  const QString program = step == Step::StlClean ? QStringLiteral("surfaceClean") : QStringLiteral("surfaceSubset");
  if (counts.size() < 2) {
    *error = tr("%1 did not report the triangles it kept, so %2 is unchanged.").arg(program, m_stlJobId);
    return;
  }
  const int before = counts.first(), after = counts.last();
  if (after == 0) {
    *error = tr("That would remove every triangle, so %1 is unchanged.").arg(m_stlJobId);
    return;
  }
  if (after != before) {
    const QString output = QDir(m_jobCase).filePath(kStlEditOutput);
    if (!removeEmptyStlSolids(output, error))
      return;
    replaceStl(output, error);
    if (!error->isEmpty())
      return;
    // Both keep the solids' names, but a subset can remove whole parts
    QVector<StlPatch> patches = m_project->caseModel().stlPatches.value(m_stlJobId);
    if (!patches.isEmpty()) {
      const QStringList parts = stlPartNames(stlFile(m_stlJobId));
      for (StlPatch &patch : patches) {
        patch.parts.erase(std::remove_if(patch.parts.begin(), patch.parts.end(),
                                         [&parts](const QString &part) { return !parts.contains(part); }),
                          patch.parts.end());
      }
      // Also writes constant/triSurface again from the new file
      replaceStlPatches(m_stlJobId, patches);
    }
  }
  emit stlRepaired(m_stlJobId, tool, before, after);
}

void MeshWorkflow::finishStlJob(Step step) {
  const QDir caseDirectory(m_jobCase);
  const QString output = caseDirectory.filePath(kStlEditOutput);
  const bool completed = m_runner->state() == FoamJobRunner::State::Completed;
  const bool sameCase = m_jobCase == m_project->caseDirectory();
  QString error;
  if (step == Step::StlCheck && completed && sameCase) {
    QFile log(m_runner->logFilePath());
    if (log.open(QIODevice::ReadOnly)) {
      const QVariantMap report = SurfaceCheckReport::parse(QString::fromLocal8Bit(log.readAll())).toVariantMap();
      const QStringList files = m_project->geometryFiles();
      const int index = files.indexOf(stlFile(m_stlJobId));
      if (index >= 0)
        m_surfaceReports[surfaceNames(files, m_project->caseModel().blockMesh)[index]] = report;
      emit snappySurfacesChanged();
      emit stlChecked(m_stlJobId, report);
    }
  } else if (step == Step::StlTransform && completed && sameCase) {
    replaceStl(output, &error);
  } else if (step == Step::StlConvert && completed && sameCase) {
    replaceStl(output, &error);
    if (error.isEmpty()) {
      m_unconvertibleStls.clear();
      Logger::info(tr("%1 is now an ASCII STL.").arg(m_stlJobId));
    }
  } else if ((step == Step::StlClean || step == Step::StlSubset) && completed && sameCase) {
    finishStlRepair(step, &error);
  } else if (step == Step::StlSplit && completed && sameCase) {
    // It exits 0 and writes nothing when no edge is sharp enough
    QStringList solids;
    QFile split(caseDirectory.filePath(kStlSplitOutput));
    if (split.exists()) {
      solids = stlPartNames(split.fileName());
      // Seen on v2606: it logs a region for each of 8 lone triangles, exits 0, and
      // writes them as one solid. Every triangle is still there, so the file is used,
      // and the Console says what was merged
      QFile log(m_runner->logFilePath());
      const int created = log.open(QIODevice::ReadOnly) ? QString::fromLocal8Bit(log.readAll()).count(QStringLiteral(" creating region ")) : 0;
      if (created > 0 && created != solids.size())
        Logger::warning(tr("surfacePatch reported %1 parts of %2 but wrote %3; some were merged. Try another angle "
                           "for more parts.").arg(created).arg(m_stlJobId).arg(solids.size()));
      replaceStl(split.fileName(), &error);
      // New parts: the patches were made of the old ones
      if (error.isEmpty() && m_project->caseModel().stlPatches.contains(m_stlJobId)) {
        m_project->setStlPatches(m_stlJobId, {});
        m_project->saveProject();
        emit stlPatchesChanged();
      }
    }
    if (error.isEmpty()) {
      // In the Console only: the parts are listed under the STL in the project tree
      if (solids.isEmpty())
        Logger::info(tr("%1 is unchanged: no faces meet at more than that angle. Try a smaller one.").arg(m_stlJobId));
      else
        Logger::info(tr("%1 is split into %n part(s).", "", int(solids.size())).arg(m_stlJobId));
      emit stlSplit(m_stlJobId, solids);
    }
  }
  for (const QString &leftover : {kStlEditInput, kStlEditOutput, kStlBinaryInput, kStlSplitInput, kStlSplitOutput, kStlSplitDict, kStlSubsetDict})
    QDir(caseDirectory).remove(leftover);
  emit availabilityChanged();
  if (!error.isEmpty())
    emit errorOccurred(error);
  else if (m_runner->state() == FoamJobRunner::State::Failed)
    emit errorOccurred(tr("%1 %2\nSee the Console or the log: %3")
                           .arg(m_runner->errorString(), failureReason(m_runner->logFilePath()), m_runner->logFilePath()));
}

bool MeshWorkflow::applyRenameStl(const QString &id, const QString &newId) {
  if (isBusy())
    return false;
  const QString name = newId.trimmed();
  if (name == id)
    return false;
  const auto surfaceOf = [this](const QString &stl) {
    const QStringList files = m_project->geometryFiles();
    for (int i = 0; i < files.size(); ++i) {
      if (QFileInfo(files[i]).completeBaseName() == stl)
        return surfaceNames(files, m_project->caseModel().blockMesh)[i];
    }
    return QString();
  };
  const QString surface = surfaceOf(id);
  if (!m_project->renameGeometry(id, name))
    return false;
  movePatchSettings(surface, surfaceOf(name));
  // Its region follows it, and keeps its name unless the name was the STL's
  SnappySettings snappy = m_project->caseModel().snappy;
  for (MeshRegion &region : snappy.regions) {
    if (region.geometry != id)
      continue;
    region.geometry = name;
    if (region.name == id)
      region.name = name;
  }
  if (!(snappy.toJson() == m_project->caseModel().snappy.toJson()))
    setSnappySettings(snappy);
  if (m_stlBounds.contains(id)) {
    m_stlBounds[name] = m_stlBounds.take(id);
    if (m_selectedStl == id)
      m_selectedStl = name;
    emit stlChanged();
  }
  return true;
}

bool MeshWorkflow::applyCleanMesh() {
  if (isBusy() || !m_project->hasCase())
    return false;
  if (m_runner->isRunning()) {
    emit errorOccurred(tr("Another OpenFOAM job is running. Stop it before removing the mesh."));
    return false;
  }
  QDir caseDirectory(m_project->caseDirectory());
  if (!QDir(caseDirectory.filePath(kPolyMesh)).removeRecursively()) {
    emit errorOccurred(tr("Cannot delete the mesh: %1").arg(caseDirectory.filePath(kPolyMesh)));
    return false;
  }
  removeMeshCopies(kSteps);
  removeProcessorDirectories();
  removeRegionMeshes();
  m_project->setImportedMesh({});
  m_project->setMeshMethod({});
  m_shownMeshView = kViewCurrent;
  setReport({});
  clearSnappyResults();
  emit meshCleared();
  // STLs imported alongside the mesh did not set a domain
  if (!m_project->caseModel().blockMesh.hasDomain)
    applySelectedBounds();
  m_project->saveProject();
  emit domainChanged();
  emit availabilityChanged();
  return true;
}

// A split mesh's report again, from the latest logs, while its regions are there
void MeshWorkflow::reloadRegionReport() {
  if (!m_project->hasCase() || !m_project->caseModel().snappy.multiRegion())
    return;
  const QDir caseDirectory(m_project->caseDirectory());
  const QStringList logs = QDir(caseDirectory.filePath(QStringLiteral("logs")))
                               .entryList({QStringLiteral("splitMeshRegions-*.log")}, QDir::Files, QDir::Name);
  bool split = false;
  for (const QString &name : QDir(caseDirectory.filePath(QStringLiteral("constant"))).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
    split = split || caseDirectory.exists(QStringLiteral("constant/%1/polyMesh/cellRegionAddressing").arg(name));
  if (split && !logs.isEmpty())
    finishSplitRegions(caseDirectory.path(), caseDirectory.filePath(QStringLiteral("logs/") + logs.last()), false);
}

void MeshWorkflow::onProjectOpened() {
  setReport({});
  clearSnappyResults();
  m_activeRegion = -1;
  m_snappyLog.clear();
  emit activeRegionChanged();
  reloadRegionReport();
  // The viewport is about to load this project's own STLs and report their bounds
  m_stlBounds.clear();
  m_selectedStl.clear();
  emit stlChanged();
  emit domainChanged();
  emit autosizePercentChanged();
  emit availabilityChanged();
  emit snappySurfacesChanged();
  emit cfMeshChanged();
  emit meshingMethodChanged();
  emit renumberMeshChanged();
  // A project from before the rest was kept
  const auto &patchesByStl = m_project->caseModel().stlPatches;
  for (const QString &id : patchesByStl.keys()) {
    if (const QVector<StlPatch> complete = withRest(id, patchesByStl.value(id)); !stlFile(id).isEmpty() && complete != patchesByStl.value(id))
      m_project->setStlPatches(id, complete);
  }
  emit stlPatchesChanged();
  m_shownMeshView = kViewCurrent;
  if (hasMesh())
    emit meshReady(m_project->caseDirectory());
  else
    emit meshCleared();
}

// What a completed job leaves to be done. False if the rest cannot go on.
bool MeshWorkflow::finishJob(const Job &job) {
  // Where each region's point was, which only snappyHexMesh's log says
  if (job.step == Step::SnappyHexMesh)
    m_snappyLog = m_runner->logFilePath();
  if (job.step == Step::SplitRegions) {
    // Small and chosen patches merged before the view shows the regions
    const QVector<PatchMerge> merges = mergesDue(m_jobCase);
    finishSplitRegions(m_jobCase, m_runner->logFilePath(), merges.isEmpty());
    if (!merges.isEmpty() && !queueMergeJobs(merges, job.processors))
      return false;
  }
  if (job.step == Step::MergePatches) {
    bool more = false;
    for (const Job &next : std::as_const(m_jobs))
      more = more || next.step == Step::MergePatches;
    if (!more) {
      for (const QString &path : std::as_const(m_mergeScaffolds)) {
        if (isEmptyDictionary(path))
          QFile::remove(path);
      }
      m_mergeScaffolds.clear();
      emit meshReady(m_jobCase);
    }
  }
  if (job.step == Step::CfMesh) {
    // Not counted here: cfMesh's owner file has no nCells note, which the other
    // meshers' files have, so the checkMesh that follows is what says how many cells
    m_project->setMeshMethod(kMethodCfMesh);
    m_project->saveProject();
  }
  if (job.step == Step::BlockMesh) {
    m_project->setMeshMethod(kMethodBlockMesh);
    m_project->saveProject();
  }
  if (job.step == Step::Reconstruct)
    removeProcessorDirectories();
  if (job.dropSerial)
    QDir(QDir(m_jobCase).filePath(kPolyMesh)).removeRecursively();
  if (job.snappyResult) {
    if (totalMeshCells(m_jobCase) == 0) {
      emit errorOccurred(tr("snappyHexMesh finished with no cells. See the Console or the log: %1").arg(m_runner->logFilePath()));
      return false;
    }
    finishSnappy();
    m_project->setMeshMethod(kMethodSnappy);
    m_project->saveProject();
  }
  if (!job.copyTo.isEmpty() && !keepMeshCopy(job.copyTo))
    return false;
  if (!job.showView.isEmpty()) {
    emit meshGenerated();
    announceMesh(job.showView);
  }
  if (job.step == Step::FeatureView) {
    m_featureEdgeFiles.append(QDir(m_jobCase).filePath(job.viewFile));
    if (m_jobs.isEmpty()) {
      emit featureEdgesReady(m_jobCase, m_featureEdgeFiles);
      m_featureEdgeFiles.clear();
    }
  }
  if (job.snappyResult)
    emit snappyFinished();
  return true;
}

void MeshWorkflow::onJobStateChanged() {
  if (m_step == Step::None || m_runner->isRunning())
    return;
  const Step step = m_step;
  const Job job = m_currentJob;
  m_currentJob = {};
  m_step = Step::None;
  if (step == Step::ImportMesh) {
    finishImport();
    return;
  }
  if (step == Step::StlTransform || step == Step::StlConvert || step == Step::StlCheck || step == Step::StlSplit ||
      step == Step::StlClean || step == Step::StlSubset) {
    const bool completed = m_runner->state() == FoamJobRunner::State::Completed && m_jobCase == m_project->caseDirectory();
    finishStlJob(step);
    endOperation(completed);
    // The next binary STL, or one that waited for this job
    QMetaObject::invokeMethod(this, &MeshWorkflow::convertBinaryStls, Qt::QueuedConnection);
    return;
  }

  // The user may have moved on to another project while the job ran
  const bool sameCase = m_jobCase == m_project->caseDirectory();
  const FoamJobRunner::State state = m_runner->state();

  if (state != FoamJobRunner::State::Completed || !sameCase)
    m_jobs.clear();
  else
    m_operationChanged = true;
  if (step == Step::SurfaceCheck && state == FoamJobRunner::State::Completed && sameCase) {
    QFile log(m_runner->logFilePath());
    if (log.open(QIODevice::ReadOnly)) {
      m_surfaceReports[m_currentSurface] = SurfaceCheckReport::parse(QString::fromLocal8Bit(log.readAll())).toVariantMap();
      emit snappySurfacesChanged();
    }
  }
  if (state == FoamJobRunner::State::Completed && sameCase && !finishJob(job)) {
    m_jobs.clear();
    endOperation(false);
    emit availabilityChanged();
    return;
  }
  if (!m_jobs.isEmpty()) {
    // Not from within the signal of the job that just ended
    m_step = m_jobs.first().step;
    QMetaObject::invokeMethod(this, &MeshWorkflow::startNextJob, Qt::QueuedConnection);
    return;
  }
  // A mesh that fails checkMesh's checks is still the mesh it made
  endOperation(sameCase && (state == FoamJobRunner::State::Completed || step == Step::CheckMesh));
  emit availabilityChanged();

  if (step == Step::CheckMesh && state != FoamJobRunner::State::Cancelled && sameCase) {
    QFile log(m_runner->logFilePath());
    if (log.open(QIODevice::ReadOnly)) {
      const CheckMeshReport report = CheckMeshReport::parse(QString::fromLocal8Bit(log.readAll()));
      if (report.complete) {
        setReport(report.toVariantMap());
        return;
      }
    }
  }
  if (state == FoamJobRunner::State::Failed) {
    emit errorOccurred(tr("%1 %2\nSee the Console or the log: %3")
                           .arg(m_runner->errorString(), failureReason(m_runner->logFilePath()), m_runner->logFilePath()));
  }
}

void MeshWorkflow::setReport(const QVariantMap &report) {
  m_report = report;
  emit checkReportChanged();
}

// The settings as they are saved, with the two cell sizes worked out where they are
// automatic (maxAutomatic and boundaryAutomatic say which)
std::pair<double, double> MeshWorkflow::cfMeshSizes(const CfMeshSettings &settings) const {
  const double maxCell = settings.maxCellSize > 0 ? settings.maxCellSize : largestStlExtent() / 20;
  return {maxCell, settings.boundaryCellSize > 0 ? settings.boundaryCellSize : maxCell / 2};
}

QVariantMap MeshWorkflow::cfMesh() const {
  const CfMeshSettings &settings = m_project->caseModel().cfMesh;
  const auto [maxCell, boundaryCell] = cfMeshSizes(settings);
  QVariantMap map = settings.toJson().toVariantMap();
  map[QStringLiteral("maxCellSize")] = maxCell;
  map[QStringLiteral("boundaryCellSize")] = boundaryCell;
  map[QStringLiteral("maxAutomatic")] = settings.maxCellSize <= 0;
  map[QStringLiteral("boundaryAutomatic")] = settings.boundaryCellSize <= 0;
  // Zero is automatic: half the size at the surface
  QVariantMap layers = map[QStringLiteral("boundaryLayers")].toMap();
  if (settings.layers.maxFirstLayerThickness <= 0)
    layers[QStringLiteral("maxFirstLayerThickness")] = boundaryCell / 2;
  map[QStringLiteral("boundaryLayers")] = layers;
  // What the settings can take, so the panels offer only those
  map[QStringLiteral("options")] = QVariantMap{
      {QStringLiteral("methods"), CfMeshSettings::methods()},
      {QStringLiteral("stopPoints"), CfMeshSettings::stopPoints()},
      {QStringLiteral("objectTypes"), CfMeshSettings::objectTypes()},
      {QStringLiteral("anisotropicTypes"), CfMeshSettings::anisotropicTypes()},
      {QStringLiteral("renameTypes"), CfMeshSettings::renameTypes()},
      {QStringLiteral("qualityKeywords"), CfMeshSettings::qualityKeywords()}};
  return map;
}

double MeshWorkflow::largestStlExtent() const {
  double extent = 0;
  for (auto it = m_stlBounds.cbegin(); it != m_stlBounds.cend(); ++it) {
    if (m_project->isSuppressed(it.key()))
      continue;
    const QVariantList bounds = it.value().toList();
    if (bounds.size() != 6)
      continue;
    for (int axis = 0; axis < 3; ++axis)
      extent = std::max(extent, bounds[2 * axis + 1].toDouble() - bounds[2 * axis].toDouble());
  }
  return extent;
}

// Each project STL's patches for cfMesh: the ones made with Create Patch, or else each
// solid as a patch of its own name. A solid with no name takes the surface's name.
QVector<MeshWorkflow::CfMeshInput> MeshWorkflow::cfMeshInputs() const {
  const QStringList files = m_project->meshedGeometryFiles();
  const QStringList names = surfaceNames(files, m_project->caseModel().blockMesh);
  QVector<CfMeshInput> inputs;
  for (int i = 0; i < files.size(); ++i) {
    CfMeshInput input{files[i], names[i], {}};
    const QString id = QFileInfo(files[i]).completeBaseName();
    input.patches = m_project->caseModel().stlPatches.value(id);
    if (input.patches.isEmpty()) {
      for (const QString &part : stlPartNames(files[i])) {
        StlPatch patch;
        patch.name = part == kUnnamedStlPart ? names[i] : part;
        patch.parts = {part};
        input.patches << patch;
      }
    }
    inputs << input;
  }
  return inputs;
}

StlClosure MeshWorkflow::closureOf(const QString &file) const {
  const QFileInfo info(file);
  const auto found = m_closureCache.constFind(file);
  if (found != m_closureCache.constEnd() && found->size == info.size() && found->modified == info.lastModified())
    return found->closure;
  const ClosureEntry entry{info.size(), info.lastModified(), stlClosure(file)};
  m_closureCache.insert(file, entry);
  return entry.closure;
}

std::optional<double> MeshWorkflow::knownThickness(const QString &file) const {
  const QFileInfo info(file);
  const auto found = m_thicknessCache.constFind(file);
  if (found != m_thicknessCache.constEnd() && found->size == info.size() && found->modified == info.lastModified())
    return found->thickness;
  if (!m_thicknessChecks.contains(file) && info.exists()) {
    m_thicknessChecks.insert(file);
    auto *self = const_cast<MeshWorkflow *>(this);
    const qint64 size = info.size();
    const QDateTime modified = info.lastModified();
    m_closurePool.start([self, file, size, modified] {
      const ThicknessEntry entry{size, modified, stlThickness(file)};
      QMetaObject::invokeMethod(self, [self, file, entry] {
        self->m_thicknessChecks.remove(file);
        self->m_thicknessCache.insert(file, entry);
        emit self->snappyChanged();
      }, Qt::QueuedConnection);
    });
  }
  return std::nullopt;
}

// The check reads the whole file and every edge, most of a second for a 13 MB STL,
// so the properties QML binds to leave it to a worker
std::optional<StlClosure> MeshWorkflow::knownClosure(const QString &file) const {
  const QFileInfo info(file);
  const auto found = m_closureCache.constFind(file);
  if (found != m_closureCache.constEnd() && found->size == info.size() && found->modified == info.lastModified())
    return found->closure;
  if (!m_closureChecks.contains(file)) {
    m_closureChecks.insert(file);
    auto *self = const_cast<MeshWorkflow *>(this);
    const qint64 size = info.size();
    const QDateTime modified = info.lastModified();
    m_closurePool.start([self, file, size, modified] {
      const ClosureEntry entry{size, modified, stlClosure(file)};
      QMetaObject::invokeMethod(self, [self, file, entry] { self->finishClosureCheck(file, entry); },
                                Qt::QueuedConnection);
    });
  }
  return std::nullopt;
}

void MeshWorkflow::finishClosureCheck(const QString &file, const ClosureEntry &entry) {
  m_closureChecks.remove(file);
  // A file changed since is checked again when next asked for
  m_closureCache.insert(file, entry);
  reportDueClosures();
  emit cfMeshChanged();
}

void MeshWorkflow::reportDueClosures() {
  for (const QString &id : QStringList(m_closureReportsDue)) {
    const QString file = stlFile(id);
    if (file.isEmpty()) {
      m_closureReportsDue.removeAll(id);
      continue;
    }
    const std::optional<StlClosure> closure = knownClosure(file);
    if (!closure)
      continue;
    m_closureReportsDue.removeAll(id);
    const QVariantMap report = closureReport(CfMeshInput{file, id, {}}, *closure);
    const QString message = report[QStringLiteral("message")].toString();
    const bool closed = report[QStringLiteral("closed")].toBool();
    if (closed)
      Logger::info(id + QStringLiteral(": ") + message);
    else
      Logger::warning(id + QStringLiteral(": ") + message);
    emit stlClosureReported(id, message, closed);
  }
}

QVariantMap MeshWorkflow::closureReport(const CfMeshInput &input, const StlClosure &closure) const {
  QVariantMap report{{QStringLiteral("id"), QFileInfo(input.file).completeBaseName()},
                     {QStringLiteral("closed"), closure.closed()},
                     {QStringLiteral("solids"), closure.solids},
                     {QStringLiteral("triangles"), closure.triangles},
                     {QStringLiteral("openEdges"), closure.openEdges},
                     {QStringLiteral("nonManifoldEdges"), closure.nonManifoldEdges},
                     {QStringLiteral("misorientedEdges"), closure.misorientedEdges}};
  QStringList patches;
  for (const StlPatch &patch : input.patches)
    patches << patch.name;
  report[QStringLiteral("patches")] = patches;
  QString message;
  if (!closure.closed())
    message = tr("Not closed (%1). cfMesh needs a closed surface: repair it in the Geometry tab.").arg(closureProblem(closure));
  else if (closure.solids > 1)
    message = tr("Closed, with %n solids: each is a patch.", nullptr, closure.solids);
  else
    message = tr("Closed, one solid: it is one patch, unless patches are made with Create Patch.");
  report[QStringLiteral("message")] = message;
  return report;
}

QVariantList MeshWorkflow::cfMeshSurfaces() const {
  QVariantList surfaces;
  for (const CfMeshInput &input : cfMeshInputs()) {
    if (const std::optional<StlClosure> closure = knownClosure(input.file)) {
      surfaces << closureReport(input, *closure);
      continue;
    }
    QVariantMap report = closureReport(input, StlClosure{});
    report[QStringLiteral("checking")] = true;
    report[QStringLiteral("message")] = tr("Checking whether it is closed…");
    surfaces << report;
  }
  return surfaces;
}

QString MeshWorkflow::cfMeshBlockedReason() const { return cfMeshProblem(); }

QString MeshWorkflow::cfMeshProblem(bool wait) const {
  if (!m_project->hasCase())
    return tr("Open a project with a case first.");
  const QStringList files = m_project->meshedGeometryFiles();
  if (files.isEmpty())
    return tr("cfMesh needs an STL in the project. Import one first.");
  if (m_project->caseModel().importedMesh.exists())
    return tr("The case holds an imported mesh. Delete it before meshing with cfMesh.");
  if (const QString problem = MeshParameters::problem(m_project->caseModel(), kMethodCfMesh); !problem.isEmpty())
    return problem;
  if (const QString problem = m_project->caseModel().cfMesh.validationError(); !problem.isEmpty())
    return problem;
  const QVariantMap sizes = cfMesh();
  const double maxCell = sizes[QStringLiteral("maxCellSize")].toDouble();
  if (!(maxCell > 0))
    return tr("The cell size cannot be worked out from the STL.");
  if (sizes[QStringLiteral("boundaryCellSize")].toDouble() > maxCell)
    return tr("The boundary cell size cannot be larger than the largest cell.");
  const QVector<CfMeshInput> inputs = cfMeshInputs();
  for (const CfMeshInput &input : inputs) {
    const std::optional<StlClosure> known = wait ? closureOf(input.file) : knownClosure(input.file);
    if (!known)
      return tr("Checking whether %1 is closed…").arg(QFileInfo(input.file).completeBaseName());
    const StlClosure &closure = *known;
    if (!closure.closed())
      return tr("%1 is not closed (%2). cfMesh needs a closed surface: repair it in the Geometry tab.")
          .arg(QFileInfo(input.file).completeBaseName(), closureProblem(closure));
  }
  // Patch names are used as they are, so they must be words OpenFOAM reads, and each once
  static const QRegularExpression valid(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
  QMap<QString, QString> owners;
  for (const CfMeshInput &input : inputs) {
    const QString id = QFileInfo(input.file).completeBaseName();
    for (const StlPatch &patch : input.patches) {
      if (!valid.match(patch.name).hasMatch())
        return tr("\"%1\" cannot name a patch: use letters, digits, and _, starting with a letter or _. Rename it with Create Patch.")
            .arg(patch.name);
      if (owners.contains(patch.name))
        return tr("%1 and %2 both have a patch named %3.").arg(owners.value(patch.name), id, patch.name);
      owners.insert(patch.name, id);
    }
  }
  return {};
}

namespace {

// Sets the value at a path of object keys and array indices. False if the path does
// not lead to a place in the JSON; a null value removes an object's key.
bool setJsonPath(QJsonValue &node, const QStringList &keys, const QJsonValue &value) {
  if (keys.isEmpty()) {
    node = value;
    return true;
  }
  const QString &key = keys.first();
  const QStringList rest = keys.mid(1);
  if (node.isArray()) {
    QJsonArray array = node.toArray();
    bool numeric = false;
    const int index = key.toInt(&numeric);
    if (!numeric || index < 0 || index >= array.size())
      return false;
    QJsonValue child = array.at(index);
    if (!setJsonPath(child, rest, value))
      return false;
    array.replace(index, child);
    node = array;
    return true;
  }
  if (!node.isObject())
    return false;
  QJsonObject object = node.toObject();
  if (rest.isEmpty()) {
    if (value.isNull() || value.isUndefined())
      object.remove(key);
    else
      object.insert(key, value);
    node = object;
    return true;
  }
  if (!object.contains(key))
    return false;
  QJsonValue child = object.value(key);
  if (!setJsonPath(child, rest, value))
    return false;
  object.insert(key, child);
  node = object;
  return true;
}

} // namespace

void MeshWorkflow::setCfMeshField(const QString &path, const QVariant &value) {
  applyCfMeshValue(path, QJsonValue::fromVariant(value));
}

// Lists and objects come as JSON text: a QVariant made from a script's array loses
// its items when it reaches here
void MeshWorkflow::setCfMeshJson(const QString &path, const QString &json) {
  const QJsonDocument document = QJsonDocument::fromJson((QStringLiteral("{\"value\":") + json + QLatin1Char('}')).toUtf8());
  if (document.isNull() || !document.object().contains(QStringLiteral("value"))) {
    emit errorOccurred(tr("Cannot read the value of %1").arg(path));
    return;
  }
  applyCfMeshValue(path, document.object().value(QStringLiteral("value")));
}

void MeshWorkflow::applyCfMeshValue(const QString &path, const QJsonValue &value) {
  QJsonValue root = m_project->caseModel().cfMesh.toJson();
  if (!setJsonPath(root, path.split(QLatin1Char('.')), value)) {
    emit errorOccurred(tr("Unknown cfMesh setting: %1").arg(path));
    return;
  }
  m_project->setCfMesh(CfMeshSettings::fromJson(root.toObject()));
  emit cfMeshChanged();
}

// Which cfMesh patch a part of an STL is in: the patch made with Create Patch that
// holds it, or else the part itself, as each solid is a patch of its name
QString MeshWorkflow::cfMeshPatchOf(const QString &stl, const QString &part) const {
  const auto &patches = m_project->caseModel().stlPatches;
  for (const StlPatch &patch : patches.value(stl)) {
    if (patch.parts.contains(part))
      return patch.name;
  }
  return part;
}

void MeshWorkflow::setCfMeshPickTarget(const QString &target) {
  if (m_cfMeshPickTarget == target)
    return;
  m_cfMeshPickTarget = target;
  emit cfMeshPickChanged();
}

void MeshWorkflow::pickCfMeshPart(const QString &stl, const QString &part) {
  if (m_cfMeshPickTarget.isEmpty())
    return;
  emit cfMeshPatchPicked(m_cfMeshPickTarget, cfMeshPatchOf(stl, part));
}

// The surfaces of every STL, written as ASCII with each patch as one solid, in a file
// of their own, and the meshDict that points at it
bool MeshWorkflow::writeCfMeshFiles(bool overwrite) {
  const QString caseDirectory = m_project->caseDirectory();
  QVector<std::pair<QString, QByteArray>> dictionaries = {{kCfMeshDict, withParameters([this](const CaseModel &model) {
                                                             const auto [largest, boundary] = cfMeshSizes(model.cfMesh);
                                                             return renderCfMeshDict(model.cfMesh, kCfMeshSurface, largest, boundary);
                                                           })}};
  appendParameterFile(dictionaries);
  if (!confirmReplacing(dictionaries, overwrite))
    return false;

  QString error;
  if (!QDir(caseDirectory).mkpath(kTriSurface)) {
    emit errorOccurred(tr("Cannot create %1").arg(QDir(caseDirectory).filePath(kTriSurface)));
    return false;
  }
  QByteArray surface;
  for (const CfMeshInput &input : cfMeshInputs()) {
    const QString copy = QDir(caseDirectory).filePath(kTriSurface + QLatin1Char('/') + input.surface + QStringLiteral(".stl"));
    if (!writeStlWithPatches(input.file, copy, input.patches, &error)) {
      emit errorOccurred(error);
      return false;
    }
    QFile part(copy);
    if (!part.open(QIODevice::ReadOnly)) {
      emit errorOccurred(tr("Cannot read %1").arg(copy));
      return false;
    }
    surface += part.readAll();
    if (!surface.endsWith('\n'))
      surface += '\n';
  }
  if (!writeCaseFile(caseDirectory, kCfMeshSurface, surface, &error)) {
    emit errorOccurred(error);
    return false;
  }
  for (const auto &[path, contents] : dictionaries) {
    if (!writeCaseFile(caseDirectory, path, contents, &error)) {
      emit errorOccurred(error);
      return false;
    }
  }
  if (!writeSupportingFiles())
    return false;

  // The hash must reach the disk with the file, as for blockMeshDict
  for (const auto &[path, contents] : dictionaries)
    m_project->recordGeneratedFile(path, contentHash(contents));
  return m_project->saveProject();
}

void MeshWorkflow::generateCfMesh(bool overwrite) {
  if (isBusy())
    return;
  readEditedParameters();
  if (const QString reason = cfMeshProblem(true); !reason.isEmpty()) {
    emit errorOccurred(reason);
    return;
  }
  if (m_runner->isRunning()) {
    emit errorOccurred(tr("Another OpenFOAM job is running. Stop it before meshing."));
    return;
  }
  m_pendingSnappy = false;
  m_pendingCfMesh = true;
  beginOperation(std::make_unique<CfMeshOperation>());
  if (!writeCfMeshFiles(overwrite))
    return endOperation(false);

  clearSnappyResults();
  setReport({});
  removeMeshCopies(kSteps);
  removeProcessorDirectories();
  m_jobCase = m_project->caseDirectory();
  // Serial only: cfMesh's own parallel run is not offered yet
  Job mesh;
  mesh.step = Step::CfMesh;
  mesh.program = m_project->caseModel().cfMesh.method;
  mesh.showView = kViewCurrent;
  m_jobs = {mesh};
  appendRenumberJob(1);
  Job check;
  check.step = Step::CheckMesh;
  check.program = QStringLiteral("checkMesh");
  m_jobs.append(check);
  startNextJob();
  emit availabilityChanged();
}

bool MeshWorkflow::renumberMesh() const { return m_project->caseModel().renumberMesh; }

void MeshWorkflow::setRenumberMesh(bool renumber) {
  if (renumber == m_project->caseModel().renumberMesh)
    return;
  m_project->setRenumberMesh(renumber);
  emit renumberMeshChanged();
}

MeshWorkflow::Job MeshWorkflow::renumberJob(int processors) const {
  // Cuthill-McKee, both forks' default without a renumberMeshDict. Not the fields: those
  // in 0/ are STORM's, uniform and hash-protected, which renumbering would rewrite (where
  // the fork has no such option, v2306, they are rewritten). OpenCFD's also renumbers
  // snappyHexMesh's cellLevel and pointLevel; the Foundation's (12) leaves them in the
  // old order, which only a later snappyHexMesh step would read, and STORM renumbers only
  // finished meshes.
  const IForkAdapter &adapter = m_foamAdapter ? *m_foamAdapter : defaultFoamAdapter();
  Job job;
  job.step = Step::RenumberMesh;
  job.program = QStringLiteral("renumberMesh");
  job.arguments = {QStringLiteral("-overwrite")};
  if (const QString noFields = adapter.renumberMeshNoFields(); !noFields.isEmpty())
    job.arguments << noFields;
  if (processors > 1) {
    job.arguments << QStringLiteral("-parallel");
    job.processors = processors;
  }
  return job;
}

void MeshWorkflow::appendRenumberJob(int processors) {
  if (!m_project->caseModel().renumberMesh)
    return;
  Job renumber = renumberJob(processors);
  if (!m_jobs.isEmpty())
    std::swap(renumber.showView, m_jobs.last().showView);
  m_jobs.append(renumber);
}

bool MeshWorkflow::hasResults() const {
  const QDir caseDirectory(m_project->caseDirectory());
  QStringList places{caseDirectory.path()};
  if (const QStringList processors = processorDirectories(caseDirectory.path()); !processors.isEmpty())
    places << caseDirectory.filePath(processors.first());
  for (const QString &place : places) {
    for (const QString &entry : QDir(place).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
      bool number = false;
      const double time = entry.toDouble(&number);
      if (number && time != 0)
        return true;
    }
  }
  return false;
}

void MeshWorkflow::renumberCurrentMesh() {
  if (isBusy())
    return;
  if (!hasMesh()) {
    emit errorOccurred(tr("There is no mesh to renumber yet. Generate or import one first."));
    return;
  }
  if (m_runner->isRunning()) {
    emit errorOccurred(tr("Another OpenFOAM job is running. Stop it before renumbering the mesh."));
    return;
  }
  // The solution's fields stay in the old order, so they would no longer match the mesh
  if (hasResults()) {
    emit errorOccurred(tr("The case holds results of a run, in the mesh's present order. Delete them first "
                          "(Run from the start does), then renumber."));
    return;
  }
  const int processors = meshDecomposed() ? static_cast<int>(processorDirectories(m_project->caseDirectory()).size()) : 1;
  beginOperation(std::make_unique<RenumberMeshOperation>());
  setReport({});
  m_jobCase = m_project->caseDirectory();
  Job renumber = renumberJob(processors);
  renumber.showView = kViewCurrent;
  Job check;
  check.step = Step::CheckMesh;
  check.program = QStringLiteral("checkMesh");
  if (processors > 1) {
    check.arguments = {QStringLiteral("-parallel")};
    check.processors = processors;
  }
  m_jobs = {renumber, check};
  startNextJob();
  emit availabilityChanged();
}

void MeshWorkflow::improveCfMesh() {
  if (isBusy())
    return;
  if (!hasMesh()) {
    emit errorOccurred(tr("There is no mesh to improve yet. Generate one first."));
    return;
  }
  if (m_project->caseModel().importedMesh.exists()) {
    emit errorOccurred(tr("The case holds an imported mesh. Delete it before improving a mesh."));
    return;
  }
  if (m_runner->isRunning()) {
    emit errorOccurred(tr("Another OpenFOAM job is running. Stop it before improving the mesh."));
    return;
  }
  const CfMeshSettings &settings = m_project->caseModel().cfMesh;
  beginOperation(std::make_unique<ImproveMeshOperation>());
  // improveMeshQuality changes the mesh on disk, so the saved copies of steps are out of date
  removeMeshCopies(kSteps);
  setReport({});
  m_jobCase = m_project->caseDirectory();
  Job improve;
  improve.step = Step::ImproveMesh;
  improve.program = QStringLiteral("improveMeshQuality");
  improve.arguments = {QStringLiteral("-nLoops"), QString::number(settings.improveLoops),
                       QStringLiteral("-nIterations"), QString::number(settings.improveIterations),
                       QStringLiteral("-nSurfaceIterations"), QString::number(settings.improveSurfaceIterations),
                       QStringLiteral("-qualityThreshold"), foamNumber(settings.improveQualityThreshold)};
  if (!settings.constrainedCellsSet.isEmpty())
    improve.arguments << QStringLiteral("-constrainedCellsSet") << settings.constrainedCellsSet;
  improve.showView = kViewCurrent;
  m_jobs = {improve};
  appendRenumberJob(1);
  Job check;
  check.step = Step::CheckMesh;
  check.program = QStringLiteral("checkMesh");
  check.showView = kViewCurrent;
  m_jobs.append(check);
  startNextJob();
  emit availabilityChanged();
}

void MeshWorkflow::extractFeatureEdges() {
  if (isBusy())
    return;
  const QVector<CfMeshInput> inputs = cfMeshInputs();
  if (inputs.isEmpty()) {
    emit errorOccurred(tr("Import an STL first: its feature edges are taken from it."));
    return;
  }
  if (m_runner->isRunning()) {
    emit errorOccurred(tr("Another OpenFOAM job is running. Stop it before extracting feature edges."));
    return;
  }
  const CfMeshSettings &settings = m_project->caseModel().cfMesh;
  if (!(settings.featureAngle > 0 && settings.featureAngle < 180)) {
    emit errorOccurred(tr("The feature angle must be between 0 and 180 degrees."));
    return;
  }
  const QString caseDirectory = m_project->caseDirectory();
  beginOperation(std::make_unique<FeatureEdgesOperation>());
  if (!QDir(caseDirectory).mkpath(kFeatureEdges)) {
    emit errorOccurred(tr("Cannot create %1").arg(QDir(caseDirectory).filePath(kFeatureEdges)));
    return endOperation(false);
  }
  m_jobs.clear();
  m_featureEdgeFiles.clear();
  QString error;
  for (const CfMeshInput &input : inputs) {
    // The STL keeps its patches, so the edges between them are feature edges too
    const QString stl = kFeatureEdges + QLatin1Char('/') + input.surface + QStringLiteral(".stl");
    if (!writeStlWithPatches(input.file, QDir(caseDirectory).filePath(stl), input.patches, &error)) {
      emit errorOccurred(error);
      return endOperation(false);
    }
    const QString fms = kFeatureEdges + QLatin1Char('/') + input.surface + QStringLiteral(".fms");
    const QString prefix = kFeatureEdges + QLatin1Char('/') + input.surface;
    Job edges;
    edges.step = Step::FeatureEdges;
    edges.program = QStringLiteral("surfaceFeatureEdges");
    edges.arguments = {QStringLiteral("-angle"), foamNumber(settings.featureAngle), stl, fms};
    Job check;
    check.step = Step::FeatureCheck;
    check.program = QStringLiteral("checkSurfaceMesh");
    check.arguments = {fms};
    Job view;
    view.step = Step::FeatureView;
    view.program = QStringLiteral("FMSToVTK");
    view.arguments = {fms, prefix};
    view.viewFile = prefix + QStringLiteral(".vtm");
    m_jobs << edges << check << view;
  }
  m_jobCase = caseDirectory;
  startNextJob();
  emit availabilityChanged();
}

void MeshWorkflow::reportStlClosure(const QString &id) {
  const QString file = stlFile(id);
  if (file.isEmpty())
    return;
  if (!m_closureReportsDue.contains(id))
    m_closureReportsDue << id;
  reportDueClosures();
}

// ── Undo history ──

void MeshWorkflow::setHistory(History *history) { m_history = history; }

bool MeshWorkflow::recorded(std::unique_ptr<Operation> operation, const std::function<bool()> &action) {
  return m_history ? m_history->run(std::move(operation), action) : action();
}

void MeshWorkflow::beginOperation(std::unique_ptr<Operation> operation) {
  m_operationChanged = false;
  m_operation = m_history ? m_history->begin(std::move(operation)) : nullptr;
}

void MeshWorkflow::endOperation(bool succeeded) {
  if (m_history && m_operation)
    m_history->end(m_operation, succeeded, succeeded || m_operationChanged);
  m_operation = nullptr;
  m_operationChanged = false;
}

QString MeshWorkflow::stlTool(Step step, const QStringList &arguments) const {
  if (!m_stlTool.isEmpty())
    return m_stlTool;
  switch (step) {
  case Step::StlSplit:
    return QStringLiteral("split");
  case Step::StlClean:
    return QStringLiteral("clean");
  case Step::StlSubset:
    return QStringLiteral("subset");
  default:
    break;
  }
  const QString first = arguments.value(0);
  if (first == QLatin1String("-write-scale"))
    return QStringLiteral("scale");
  if (first == QLatin1String("-translate"))
    return QStringLiteral("translate");
  return QStringLiteral("rotate");
}

namespace {
QJsonObject stlPatchParams(const QString &id, const QString &action, const QString &name) {
  return {{QStringLiteral("id"), id}, {QStringLiteral("action"), action}, {QStringLiteral("name"), name}};
}
} // namespace

bool MeshWorkflow::createStlPatch(const QString &id, const QString &name, const QStringList &parts) {
  return recorded(std::make_unique<StlPatchOperation>(stlPatchParams(id, QStringLiteral("create"), name)),
                  [&] { return applyCreateStlPatch(id, name, parts); });
}

bool MeshWorkflow::renameStlPatch(const QString &id, const QString &name, const QString &newName) {
  if (name == newName)
    return true;
  return recorded(std::make_unique<StlPatchOperation>(stlPatchParams(id, QStringLiteral("rename"), name)),
                  [&] { return applyRenameStlPatch(id, name, newName); });
}

void MeshWorkflow::setStlPatchType(const QString &id, const QString &name, const QString &type) {
  recorded(std::make_unique<StlPatchOperation>(stlPatchParams(id, QStringLiteral("type"), name)),
           [&] { return applySetStlPatchType(id, name, type); });
}

void MeshWorkflow::removeStlPatch(const QString &id, const QString &name) {
  recorded(std::make_unique<StlPatchOperation>(stlPatchParams(id, QStringLiteral("remove"), name)),
           [&] { return applyRemoveStlPatch(id, name); });
}

bool MeshWorkflow::renameStlPart(const QString &id, const QString &part, const QString &newName) {
  if (part == newName)
    return true;
  return recorded(std::make_unique<RenameStlPartOperation>(
                      QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("part"), part}, {QStringLiteral("newName"), newName}}),
                  [&] { return applyRenameStlPart(id, part, newName); });
}

bool MeshWorkflow::renameMeshPatch(const QString &name, const QString &newName) {
  if (name == newName)
    return true;
  return recorded(std::make_unique<RenameMeshPatchOperation>(QJsonObject{{QStringLiteral("name"), name}, {QStringLiteral("newName"), newName}}),
                  [&] { return applyRenameMeshPatch(name, newName); });
}

bool MeshWorkflow::renameStl(const QString &id, const QString &newId) {
  return recorded(std::make_unique<RenameStlOperation>(QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("newId"), newId.trimmed()}}),
                  [&] { return applyRenameStl(id, newId); });
}

void MeshWorkflow::cleanMesh() {
  recorded(std::make_unique<DeleteMeshOperation>(), [&] { return applyCleanMesh(); });
}

void MeshWorkflow::mergeSnappySteps() {
  if (isBusy() || !canMergeSteps())
    return;
  if (m_runner->isRunning()) {
    emit errorOccurred(tr("Another OpenFOAM job is running. Stop it before merging."));
    return;
  }
  recorded(std::make_unique<MergeStepsOperation>(), [&] { return applyMergeSnappySteps(); });
}

void MeshWorkflow::reloadAfterUndo(const QVariantMap &operation) {
  setReport({});
  clearSnappyResults();
  // Undoing a merge or a renumbering leaves the regions split
  reloadRegionReport();
  m_pendingSelection.clear();
  m_shownMeshView = kViewCurrent;
  // The STLs' bounds come again as the view reloads them
  emit stlChanged();
  emit stlPatchesChanged();
  emit stlPartsChanged();
  emit domainChanged();
  emit snappyChanged();
  emit snappySurfacesChanged();
  emit snappyPatchesChanged();
  emit cfMeshChanged();
  emit meshingMethodChanged();
  emit availabilityChanged();
  if (hasMesh())
    emit meshReady(m_project->caseDirectory());
  else
    emit meshCleared();
  if (operation.value(QStringLiteral("kind")).toString() == QLatin1String("featureEdges")) {
    const QDir caseDirectory(m_project->caseDirectory());
    QStringList files;
    for (const QString &name : QDir(caseDirectory.filePath(kFeatureEdges)).entryList({QStringLiteral("*.vtm")}, QDir::Files))
      files.append(caseDirectory.filePath(kFeatureEdges + QLatin1Char('/') + name));
    emit featureEdgesReady(caseDirectory.path(), files);
  }
}

// ── Multi-region meshing ──

namespace {

// A region's name from a geometry's id: an OpenFOAM word, as it names a cellZone, a
// directory, and the interface patches
QString regionNameFor(const QString &id) {
  QString name = id;
  name.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_]")), QStringLiteral("_"));
  name.replace(QLatin1String("_to_"), QLatin1String("_"));
  if (name.isEmpty() || !name.front().isLetter())
    name.prepend(QLatin1Char('r'));
  return name;
}

// "#rrggbb" of a hue, saturation, and value, each from 0 to 1 (Qt Core has no QColor)
QString hsvColor(double hue, double saturation, double value) {
  const double h = hue * 6;
  const int sector = int(h) % 6;
  const double f = h - std::floor(h);
  const double p = value * (1 - saturation), q = value * (1 - saturation * f), t = value * (1 - saturation * (1 - f));
  const double rgb[6][3] = {{value, t, p}, {q, value, p}, {p, value, t}, {p, q, value}, {t, p, value}, {value, p, q}};
  QString name = QStringLiteral("#");
  for (double channel : rgb[sector])
    name += QStringLiteral("%1").arg(int(std::lround(channel * 255)), 2, 16, QLatin1Char('0'));
  return name;
}

} // namespace

QString MeshWorkflow::regionColor(int position) {
  // Apart from the patch types' colours, and from each other in both themes; then more apart
  // from the patch types' (lime, rose, indigo, tan, teal, lavender, olive, salmon); then hues
  // spread by the golden angle, so 42 solid parts of an enclosure have 42 colours. None is
  // cyan, the selection's colour (Style.objectSelectionColor, #00e5ff): a selected body is
  // painted in it within its geometry's colour
  static const char *const kColors[] = {"#4fa3ff", "#ff8a3d", "#5ed17a", "#e05ac9", "#f2d04b", "#e8e3d0", "#b38bff", "#ff5f6d",
                                        "#a6e05a", "#ff7eb6", "#6b7cff", "#d9a066", "#2fb59a", "#d6c2ff", "#a89f3c", "#ff9e85"};
  position = qMax(0, position);
  if (position < 16)
    return QString::fromLatin1(kColors[position]);
  const int i = position - 16;
  double hue = std::fmod(0.11 + i * 0.618034, 1.0);
  // Clear of the selection's cyan (hue 0.52)
  if (std::abs(hue - 0.52) < 0.06)
    hue = std::fmod(hue + 0.12, 1.0);
  return hsvColor(hue, 0.55 + 0.25 * (i % 2), 0.95);
}

QVariantMap MeshWorkflow::shownGeometryColors() const {
  if (!m_shownGeometryColors)
    m_shownGeometryColors = geometryColors();
  return *m_shownGeometryColors;
}

void MeshWorkflow::refreshGeometryColors() {
  const QVariantMap colors = geometryColors();
  if (m_shownGeometryColors && *m_shownGeometryColors == colors)
    return;
  m_shownGeometryColors = colors;
  emit geometryColorsChanged();
}

QVariantList MeshWorkflow::shownSnappyPatches() const {
  if (!m_shownSnappyPatches)
    m_shownSnappyPatches = snappyPatches();
  return *m_shownSnappyPatches;
}

QVariantMap MeshWorkflow::geometryColors() const {
  QStringList ids;
  for (const QString &file : m_project->geometryFiles())
    ids << QFileInfo(file).completeBaseName();
  for (const QVariant &entry : m_project->cadItems()) {
    const QString id = entry.toMap().value(QStringLiteral("id")).toString();
    if (!ids.contains(id))
      ids << id;
  }
  if (ids.size() < 2)
    return {};
  // A geometry's region's colour, as Location draws its point; the rest take colours
  // no region has, in turn
  const SnappySettings &settings = m_project->caseModel().snappy;
  QHash<QString, QString> ofRegion;
  QSet<QString> taken{regionColor(0)};
  for (int i = 0; i < settings.regions.size(); ++i) {
    taken.insert(regionColor(i + 1));
    if (!settings.regions[i].geometry.isEmpty())
      ofRegion.insert(settings.regions[i].geometry, regionColor(i + 1));
  }
  // Regions' colours first, then the ones after them: no two geometries share one however
  // many there are
  QStringList palette;
  for (int i = 0; palette.size() < ids.size() + taken.size() + 1; ++i)
    palette << regionColor(i);
  QVariantMap colors;
  for (const QString &id : ids)
    if (ofRegion.contains(id))
      colors.insert(id, ofRegion.value(id));
  int next = 0;
  for (const QString &id : ids) {
    if (ofRegion.contains(id))
      continue;
    while (taken.contains(palette[next]))
      ++next;
    taken.insert(palette[next]);
    colors.insert(id, palette[next]);
  }
  return colors;
}

SnappySettings MeshWorkflow::meshingSnappy() const { return meshingSnappy(m_project->caseModel()); }

SnappySettings MeshWorkflow::meshingSnappy(const CaseModel &model) const {
  SnappySettings settings = model.snappy;
  QStringList meshed;
  for (const QString &file : m_project->meshedGeometryFiles())
    meshed << QFileInfo(file).completeBaseName();
  // A suppressed geometry is not meshed, so neither is what it encloses
  settings.regions.erase(std::remove_if(settings.regions.begin(), settings.regions.end(),
                                        [&meshed](const MeshRegion &region) {
                                          return !region.geometry.isEmpty() && !meshed.contains(region.geometry);
                                        }),
                         settings.regions.end());
  return settings;
}

QVariantList MeshWorkflow::meshRegions() const {
  const CaseModel &model = m_project->caseModel();
  const SnappySettings &settings = model.snappy;
  if (!settings.multiRegion())
    return {};
  QStringList meshed;
  for (const QString &file : m_project->meshedGeometryFiles())
    meshed << QFileInfo(file).completeBaseName();
  QVariantList list{QVariantMap{{QStringLiteral("index"), -1},
                                {QStringLiteral("name"), settings.defaultRegion},
                                {QStringLiteral("type"), settings.defaultRegionType},
                                {QStringLiteral("location"), toList(settings.effectiveLocation(model.blockMesh))},
                                {QStringLiteral("hasLocation"), true},
                                {QStringLiteral("geometry"), QString()},
                                {QStringLiteral("color"), regionColor(0)},
                                {QStringLiteral("kept"), settings.defaultRegionKept},
                                {QStringLiteral("meshed"), settings.defaultRegionKept}}};
  for (int i = 0; i < settings.regions.size(); ++i) {
    const MeshRegion &region = settings.regions[i];
    const bool present = region.geometry.isEmpty() || meshed.contains(region.geometry);
    list.append(QVariantMap{{QStringLiteral("index"), i},
                            {QStringLiteral("name"), region.name},
                            {QStringLiteral("type"), region.type},
                            {QStringLiteral("location"), region.hasLocation ? toList(region.location) : QVariantList()},
                            {QStringLiteral("hasLocation"), region.hasLocation},
                            {QStringLiteral("geometry"), region.geometry},
                            {QStringLiteral("color"), regionColor(i + 1)},
                            {QStringLiteral("kept"), true},
                            {QStringLiteral("meshed"), present && region.hasLocation}});
  }
  return list;
}

void MeshWorkflow::setActiveRegion(int index) {
  const int count = m_project->caseModel().snappy.regions.size();
  const int active = index >= 0 && index < count ? index : -1;
  if (active == m_activeRegion)
    return;
  m_activeRegion = active;
  emit activeRegionChanged();
  emit snappyChanged();
}

int MeshWorkflow::addMeshRegion(const QString &type) {
  const CaseModel &model = m_project->caseModel();
  if (model.importedMesh.exists() || !MeshRegion::types().contains(type))
    return -1;
  SnappySettings settings = model.snappy;
  MeshRegion region;
  region.type = type;
  QStringList names{settings.defaultRegion};
  for (const MeshRegion &other : settings.regions)
    names << other.name;
  for (int n = 1; region.name.isEmpty() || names.contains(region.name); ++n)
    region.name = QStringLiteral("%1%2").arg(type).arg(n);
  // Where the active point is, to be moved into the space it should mark
  region.location = activePoint();
  region.hasLocation = true;
  settings.regions.append(region);
  setSnappySettings(settings);
  m_project->saveProject();
  m_activeRegion = settings.regions.size() - 1;
  emit activeRegionChanged();
  emit snappyChanged();
  return m_activeRegion;
}

void MeshWorkflow::removeMeshRegion(int index) {
  SnappySettings settings = m_project->caseModel().snappy;
  if (index < 0 || index >= settings.regions.size())
    return;
  settings.regions.removeAt(index);
  if (m_activeRegion >= settings.regions.size() || m_activeRegion == index)
    m_activeRegion = -1;
  else if (m_activeRegion > index)
    --m_activeRegion;
  setSnappySettings(settings);
  m_project->saveProject();
  emit activeRegionChanged();
}

void MeshWorkflow::setMeshRegionValue(int index, const QString &key, const QVariant &value) {
  SnappySettings settings = m_project->caseModel().snappy;
  if (index >= settings.regions.size())
    return;
  if (key == QLatin1String("name")) {
    const QString name = value.toString().trimmed();
    if (name.isEmpty())
      return;
    (index < 0 ? settings.defaultRegion : settings.regions[index].name) = name;
  } else if (key == QLatin1String("type")) {
    if (!MeshRegion::types().contains(value.toString()))
      return;
    (index < 0 ? settings.defaultRegionType : settings.regions[index].type) = value.toString();
  } else if (key == QLatin1String("kept") && index < 0) {
    settings.defaultRegionKept = value.toBool();
  } else {
    return;
  }
  setSnappySettings(settings);
  m_project->saveProject();
}

QString MeshWorkflow::geometryRegion(const QString &id) const {
  const MeshRegion *region = m_project->caseModel().snappy.regionOf(id);
  return region ? region->type : QString();
}

void MeshWorkflow::setGeometryRegion(const QString &id, const QString &type) { setGeometryRegions({id}, type); }

void MeshWorkflow::setGeometryRegions(const QStringList &ids, const QString &type) {
  if (!type.isEmpty() && !MeshRegion::types().contains(type))
    return;
  SnappySettings settings = m_project->caseModel().snappy;
  bool changed = false;
  for (const QString &id : ids) {
    const auto found = std::find_if(settings.regions.begin(), settings.regions.end(),
                                    [&id](const MeshRegion &region) { return region.geometry == id; });
    if (type.isEmpty()) {
      if (found == settings.regions.end())
        continue;
      const int index = int(found - settings.regions.begin());
      settings.regions.erase(found);
      if (m_activeRegion == index)
        m_activeRegion = -1;
      else if (m_activeRegion > index)
        --m_activeRegion;
      emit activeRegionChanged();
    } else if (found != settings.regions.end()) {
      found->type = type;
    } else {
      MeshRegion region;
      region.geometry = id;
      region.type = type;
      QStringList names{settings.defaultRegion};
      for (const MeshRegion &other : settings.regions)
        names << other.name;
      const QString base = regionNameFor(id);
      region.name = base;
      for (int n = 2; names.contains(region.name); ++n)
        region.name = base + QString::number(n);
      settings.regions.append(region);
    }
    changed = true;
  }
  if (!changed)
    return;
  // Once for all of them: each save and update reloads what the view shows
  setSnappySettings(settings);
  updateGeometryRegions();
  m_project->saveProject();
}

void MeshWorkflow::updateGeometryRegions() {
  SnappySettings settings = m_project->caseModel().snappy;
  if (!settings.multiRegion())
    return;
  // What the project still has: its STLs and its CAD items
  QStringList present;
  for (const QString &file : m_project->geometryFiles())
    present << QFileInfo(file).completeBaseName();
  for (const CadItem &item : m_project->caseModel().cad)
    present << item.id;
  const BlockMeshSettings &domain = m_project->caseModel().blockMesh;
  bool changed = false;
  for (int i = settings.regions.size() - 1; i >= 0; --i) {
    MeshRegion &region = settings.regions[i];
    if (region.geometry.isEmpty())
      continue;
    if (!present.contains(region.geometry)) {
      settings.regions.removeAt(i);
      if (m_activeRegion >= settings.regions.size())
        m_activeRegion = -1;
      changed = true;
      continue;
    }
    if (region.hasLocation)
      continue;
    // A CAD item has its STL once it is converted, under its id
    const QString file = stlFile(region.geometry);
    std::array<double, 3> point;
    if (file.isEmpty() || !stlInteriorPoint(file, point))
      continue;
    // Off the background mesh's cell faces, as a dragged point is
    if (domain.hasDomain) {
      for (int axis = 0; axis < 3; ++axis) {
        const double size = domain.max[axis] - domain.min[axis];
        if (domain.cells[axis] < 1 || !(size > 0))
          continue;
        const double step = size / (domain.cells[axis] * 8);
        point[axis] = domain.min[axis] + (std::floor((point[axis] - domain.min[axis]) / step) + 0.37) * step;
      }
    }
    region.location = point;
    region.hasLocation = true;
    changed = true;
    // The default point in what this region encloses would make the two one part: the
    // regions are then the geometries' own (a heat exchanger's two fluids and its bundle)
    if (settings.defaultRegionKept && stlContains(file, settings.effectiveLocation(domain))) {
      settings.defaultRegionKept = false;
      Logger::info(tr("The default region's point is inside %1, so the default region is not meshed: the regions are the "
                      "geometries'. Move its point and tick Mesh this region in Location to mesh it too.")
                       .arg(region.geometry));
    }
    Logger::info(tr("The region %1's point is inside %2, at (%3 %4 %5).")
                     .arg(region.name, region.geometry)
                     .arg(point[0])
                     .arg(point[1])
                     .arg(point[2]));
  }
  if (changed)
    setSnappySettings(settings);
}

void MeshWorkflow::appendSplitRegionsJob(int processors) {
  if (!meshingSnappy().multiRegion())
    return;
  Job split;
  split.step = Step::SplitRegions;
  split.program = QStringLiteral("splitMeshRegions");
  split.arguments = {QStringLiteral("-cellZones"), QStringLiteral("-overwrite")};
  if (processors > 1) {
    split.arguments << QStringLiteral("-parallel");
    split.processors = processors;
  }
  m_jobs.append(split);
}

void MeshWorkflow::splitRegions() {
  if (isBusy() || !hasMesh() || !meshingSnappy().multiRegion())
    return;
  if (m_runner->isRunning()) {
    emit errorOccurred(tr("Another OpenFOAM job is running. Stop it before splitting the regions."));
    return;
  }
  removeRegionMeshes();
  m_jobCase = m_project->caseDirectory();
  m_jobs.clear();
  appendSplitRegionsJob(meshDecomposed() ? int(processorDirectories(m_jobCase).size()) : 1);
  startNextJob();
  emit availabilityChanged();
}

void MeshWorkflow::finishSplitRegions(const QString &casePath, const QString &splitLogPath, bool reload) {
  const QDir caseDirectory(casePath);
  QFile splitFile(splitLogPath);
  QString splitLog;
  if (splitFile.open(QIODevice::ReadOnly))
    splitLog = QString::fromLocal8Bit(splitFile.readAll());
  // The latest snappyHexMesh run's log, which after a step-by-step mesh is not this session's
  QString snappyPath = m_snappyLog;
  if (snappyPath.isEmpty() || !QFile::exists(snappyPath)) {
    const QStringList logs = QDir(caseDirectory.filePath(QStringLiteral("logs")))
                                 .entryList({QStringLiteral("snappyHexMesh-*.log")}, QDir::Files, QDir::Name);
    if (!logs.isEmpty())
      snappyPath = caseDirectory.filePath(QStringLiteral("logs/") + logs.last());
  }
  QFile snappyFile(snappyPath);
  QString snappyLog;
  if (snappyFile.open(QIODevice::ReadOnly))
    snappyLog = QString::fromLocal8Bit(snappyFile.readAll());

  const QVector<MeshRegion> asked = meshingSnappy().meshedRegions(m_project->caseModel().blockMesh);
  const MeshRegionReport report = MeshRegionReport::parse(snappyLog, splitLog, asked, [&caseDirectory](const QString &name) {
    const QString owner = QStringLiteral("constant/%1/polyMesh/owner").arg(name);
    return caseDirectory.exists(owner) || caseDirectory.exists(QStringLiteral("processor0/") + owner);
  });

  // splitMeshRegions' map of each cell's region, which nothing here reads, out of 0/
  QStringList places{caseDirectory.path()};
  for (const QString &processor : processorDirectories(caseDirectory.path()))
    places << caseDirectory.filePath(processor);
  for (const QString &place : std::as_const(places)) {
    const QDir root(place);
    QFile::remove(root.filePath(QStringLiteral("constant/cellToRegion")));
    QFile::remove(root.filePath(QStringLiteral("0/cellToRegion")));
    for (const MeshRegionReport::Region &region : report.regions) {
      QFile::remove(root.filePath(QStringLiteral("0/%1/cellToRegion").arg(region.name)));
      root.rmdir(QStringLiteral("0/%1").arg(region.name));
    }
  }
  // splitMeshRegions also writes each region's fvSchemes and fvSolution with nothing in
  // them, which the solver's case would then have to ask before replacing, as files
  // changed outside STORM: an empty one goes, one with entries (the user's) stays
  for (const MeshRegionReport::Region &region : report.regions) {
    for (const char *name : {"fvSchemes", "fvSolution"}) {
      const QString path = caseDirectory.filePath(QStringLiteral("system/%1/%2").arg(region.name, QLatin1String(name)));
      if (isEmptyDictionary(path))
        QFile::remove(path);
    }
    caseDirectory.rmdir(QStringLiteral("system/") + region.name);
  }

  m_regionReport = report.toVariantMap();
  emit regionReportChanged();
  // The view shows the regions' meshes now, each in its colour
  if (reload && report.complete && casePath == m_project->caseDirectory())
    emit meshReady(casePath);
  QStringList counts;
  for (const MeshRegionReport::Region &region : report.regions)
    counts << QStringLiteral("%1 %2").arg(region.name).arg(region.cells);
  Logger::info(tr("Regions: %1; %2 interface(s)").arg(counts.join(QStringLiteral(", "))).arg(report.interfaces.size()));
  for (const MeshRegionReport::Issue &issue : report.issues) {
    if (issue.severity == QLatin1String("info"))
      Logger::info(issue.message);
    else
      Logger::warning(issue.message);
  }
}

// ── Merging patches of a split mesh ──

QMap<QString, QVector<MeshWorkflow::BoundaryPatch>> MeshWorkflow::regionBoundaries(const QString &casePath) const {
  QMap<QString, QVector<BoundaryPatch>> regions;
  const QDir caseDirectory(casePath);
  // A decomposed mesh has each region in every processor directory; the faces add up
  QStringList places;
  if (caseDirectory.exists(kPolyMesh) || !caseDirectory.exists(QStringLiteral("processor0/constant")))
    places << QStringLiteral("constant");
  else
    for (const QString &processor : processorDirectories(casePath))
      places << processor + QStringLiteral("/constant");
  static const QRegularExpression entry(QStringLiteral(R"(^\s*(\w+)\s*\{([^{}]*)\})"), QRegularExpression::MultilineOption);
  static const QRegularExpression type(QStringLiteral(R"(\btype\s+(\w+)\s*;)"));
  static const QRegularExpression faces(QStringLiteral(R"(\bnFaces\s+(\d+)\s*;)"));
  for (const QString &place : std::as_const(places)) {
    for (const QString &name : QDir(caseDirectory.filePath(place)).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
      const QString polyMesh = place + QLatin1Char('/') + name + QStringLiteral("/polyMesh/");
      if (!caseDirectory.exists(polyMesh + QStringLiteral("cellRegionAddressing")))
        continue;
      QFile file(caseDirectory.filePath(polyMesh + QStringLiteral("boundary")));
      if (!file.open(QIODevice::ReadOnly))
        continue;
      QVector<BoundaryPatch> &patches = regions[name];
      const QString text = QString::fromLatin1(file.readAll());
      for (auto it = entry.globalMatch(text); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        const QString patchType = type.match(match.captured(2)).captured(1);
        // The header, FoamFile, is a dictionary too
        if (!faces.match(match.captured(2)).hasMatch() || patchType.isEmpty())
          continue;
        if (patchType == QLatin1String("processor") || patchType == QLatin1String("processorCyclic"))
          continue;
        const qint64 count = faces.match(match.captured(2)).captured(1).toLongLong();
        auto found = std::find_if(patches.begin(), patches.end(), [&](const BoundaryPatch &p) { return p.name == match.captured(1); });
        if (found != patches.end())
          found->faces += count;
        else
          patches.append({match.captured(1), patchType, count});
      }
    }
  }
  return regions;
}

bool MeshWorkflow::patchHasConditions(const QString &region, const QString &patch) const {
  const QString scope = QStringLiteral("regions/%1/patches/%2").arg(region, patch);
  const QStringList paths = m_project->caseModel().setup.values.paths(scope);
  return std::any_of(paths.cbegin(), paths.cend(), [&](const QString &path) { return path != scope + QStringLiteral("/role"); });
}

namespace {
bool isInterfacePatch(const QString &type) { return type.startsWith(QLatin1String("mapped")); }
} // namespace

// A wall for merging: its role in the setup says so, or, without one, its type in the
// mesh. A split's patches have the whole mesh's types (an STL's outlet is a patch even
// in a solid), which only writing the case sets from their roles
// Its role in the setup, or its type in the mesh without one
QString MeshWorkflow::patchKind(const QString &region, const BoundaryPatch &patch) const {
  const QJsonValue role = m_project->caseModel().setup.values.value(QStringLiteral("regions/%1/patches/%2/role").arg(region, patch.name));
  return role.isString() && !role.toString().isEmpty() ? role.toString() : patch.type;
}

bool MeshWorkflow::isWallPatch(const QString &region, const BoundaryPatch &patch) const {
  if (isInterfacePatch(patch.type))
    return false;
  const QJsonValue role = m_project->caseModel().setup.values.value(QStringLiteral("regions/%1/patches/%2/role").arg(region, patch.name));
  if (role.isString())
    return role.toString() == QLatin1String("wall");
  return patch.type == QLatin1String("wall");
}

QVector<PatchMerge> MeshWorkflow::mergesDue(const QString &casePath) const {
  const SnappySettings &settings = m_project->caseModel().snappy;
  QVector<PatchMerge> due;
  if (!settings.multiRegion())
    return due;
  const auto regions = regionBoundaries(casePath);
  QMap<QString, QSet<QString>> taken;
  const auto add = [&](const QString &region, const QString &into, const QStringList &patches) {
    for (PatchMerge &merge : due) {
      if (merge.region == region && merge.into == into) {
        merge.patches << patches;
        return;
      }
    }
    due.append({region, into, patches});
  };
  for (const PatchMerge &merge : settings.patchMerges) {
    const QVector<BoundaryPatch> patches = regions.value(merge.region);
    QStringList sources;
    for (const BoundaryPatch &patch : patches) {
      if (patch.name != merge.into && merge.patches.contains(patch.name) && !isInterfacePatch(patch.type) &&
          !taken[merge.region].contains(patch.name))
        sources << patch.name;
    }
    if (sources.isEmpty())
      continue;
    for (const QString &name : std::as_const(sources))
      taken[merge.region].insert(name);
    add(merge.region, merge.into, sources);
  }
  if (settings.mergeSmallWalls) {
    const QString walls = QStringLiteral("walls");
    for (auto it = regions.cbegin(); it != regions.cend(); ++it) {
      QStringList sources;
      bool hasWalls = false;
      for (const BoundaryPatch &patch : it.value()) {
        hasWalls = hasWalls || patch.name == walls;
        if (patch.name != walls && isWallPatch(it.key(), patch) && patch.faces < settings.smallWallFaces &&
            !taken[it.key()].contains(patch.name) && !patchHasConditions(it.key(), patch.name))
          sources << patch.name;
      }
      // A lone small wall would only be renamed
      if (sources.size() > 1 || (hasWalls && !sources.isEmpty()))
        add(it.key(), walls, sources);
    }
  }
  return due;
}

bool MeshWorkflow::queueMergeJobs(const QVector<PatchMerge> &merges, int processors) {
  const QDir caseDirectory(m_jobCase);
  const auto regions = regionBoundaries(m_jobCase);
  QStringList order;
  for (const PatchMerge &merge : merges)
    if (!order.contains(merge.region))
      order << merge.region;
  QVector<Job> jobs;
  for (const QString &region : std::as_const(order)) {
    QVector<PatchMerge> own;
    QMap<QString, QString> types;
    for (const PatchMerge &merge : merges) {
      if (merge.region != region)
        continue;
      own << merge;
      // Walls stay walls; otherwise an existing patch keeps its type, a new one takes its
      // first patch's
      bool walls = true;
      QString type;
      for (const BoundaryPatch &patch : regions.value(region)) {
        if (patch.name == merge.into || merge.patches.contains(patch.name))
          walls = walls && isWallPatch(region, patch);
        if (patch.name == merge.into)
          type = patch.type;
      }
      for (const BoundaryPatch &patch : regions.value(region))
        if (type.isEmpty() && patch.name == merge.patches.value(0))
          type = patch.type;
      types.insert(merge.into, walls || type.isEmpty() ? QStringLiteral("wall") : type);
    }
    QString error;
    const QString system = QStringLiteral("system/") + region;
    if (!writeCaseFile(m_jobCase, system + QStringLiteral("/createPatchDict"), renderCreatePatchDict(region, own, types), &error)) {
      emit errorOccurred(error);
      return false;
    }
    // createPatch reads the region's schemes and solution, which a new split has not
    const QPair<QString, QByteArray> scaffolds[] = {
        {QStringLiteral("fvSchemes"),
         QByteArrayLiteral("FoamFile { version 2.0; format ascii; class dictionary; object fvSchemes; }\n"
                           "ddtSchemes {}\ngradSchemes {}\ndivSchemes {}\nlaplacianSchemes {}\ninterpolationSchemes {}\nsnGradSchemes {}\n")},
        {QStringLiteral("fvSolution"), QByteArrayLiteral("FoamFile { version 2.0; format ascii; class dictionary; object fvSolution; }\n")}};
    for (const auto &[name, contents] : scaffolds) {
      const QString path = caseDirectory.filePath(system + QLatin1Char('/') + name);
      if (QFile::exists(path))
        continue;
      QFile file(path);
      if (file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size())
        m_mergeScaffolds << path;
    }
    QStringList names;
    for (const PatchMerge &merge : std::as_const(own))
      names << tr("%1 into %2").arg(shortList(merge.patches), merge.into);
    Logger::info(tr("Merging patches of %1: %2").arg(region, names.join(QStringLiteral("; "))));
    Job job;
    job.step = Step::MergePatches;
    job.program = QStringLiteral("createPatch");
    job.arguments = {QStringLiteral("-region"), region, QStringLiteral("-overwrite")};
    if (processors > 1) {
      job.arguments << QStringLiteral("-parallel");
      job.processors = processors;
    }
    jobs << job;
  }
  m_jobs = jobs + m_jobs;
  return true;
}

QVariantMap MeshWorkflow::patchMerging() const {
  const SnappySettings &settings = m_project->caseModel().snappy;
  QVariantMap map{{QStringLiteral("enabled"), settings.mergeSmallWalls}, {QStringLiteral("faces"), settings.smallWallFaces}};
  QVariantList saved;
  for (const PatchMerge &merge : settings.patchMerges)
    saved.append(QVariantMap{{QStringLiteral("region"), merge.region},
                             {QStringLiteral("into"), merge.into},
                             {QStringLiteral("patches"), merge.patches}});
  map[QStringLiteral("saved")] = saved;
  if (!m_project->hasCase() || !settings.multiRegion())
    return map;
  const QString casePath = m_project->caseDirectory();
  const auto boundaries = regionBoundaries(casePath);
  QVariantList regions;
  for (auto it = boundaries.cbegin(); it != boundaries.cend(); ++it) {
    QVariantList patches;
    for (const BoundaryPatch &patch : it.value())
      patches.append(QVariantMap{{QStringLiteral("name"), patch.name},
                                 {QStringLiteral("type"), patch.type},
                                 {QStringLiteral("faces"), patch.faces},
                                 {QStringLiteral("interface"), isInterfacePatch(patch.type)},
                                 {QStringLiteral("conditions"), patchHasConditions(it.key(), patch.name)},
                                 {QStringLiteral("wall"), isWallPatch(it.key(), patch)},
                                 {QStringLiteral("small"), isWallPatch(it.key(), patch) && patch.faces < settings.smallWallFaces}});
    regions.append(QVariantMap{{QStringLiteral("name"), it.key()}, {QStringLiteral("patches"), patches}});
  }
  map[QStringLiteral("regions")] = regions;
  map[QStringLiteral("split")] = !boundaries.isEmpty();
  QVariantList due;
  for (const PatchMerge &merge : mergesDue(casePath))
    due.append(QVariantMap{{QStringLiteral("region"), merge.region},
                           {QStringLiteral("into"), merge.into},
                           {QStringLiteral("patches"), merge.patches}});
  map[QStringLiteral("due")] = due;
  return map;
}

void MeshWorkflow::setMergeSmallWalls(bool enabled, int faces) {
  SnappySettings settings = m_project->caseModel().snappy;
  faces = qBound(1, faces, 1000000);
  if (settings.mergeSmallWalls == enabled && settings.smallWallFaces == faces)
    return;
  settings.mergeSmallWalls = enabled;
  settings.smallWallFaces = faces;
  m_project->setSnappy(settings);
  m_project->saveProject();
  emit patchMergingChanged();
}

void MeshWorkflow::forgetPatchMerge(int index) {
  SnappySettings settings = m_project->caseModel().snappy;
  if (index < 0 || index >= settings.patchMerges.size())
    return;
  settings.patchMerges.removeAt(index);
  m_project->setSnappy(settings);
  m_project->saveProject();
  emit patchMergingChanged();
}

void MeshWorkflow::mergePatchesNow() { startPatchMerges({}); }

bool MeshWorkflow::startPatchMerges(const std::function<void()> &beforeMerging) {
  if (isBusy() || m_runner->isRunning()) {
    emit errorOccurred(tr("Another job is running. Wait for it to end before merging patches."));
    return false;
  }
  // The solution's fields would keep the patches that go
  if (hasResults()) {
    emit errorOccurred(tr("The case holds a solution, whose fields have the patches as they are. Delete it (Run from the start) "
                          "before merging patches."));
    return false;
  }
  m_jobCase = m_project->caseDirectory();
  QVector<PatchMerge> merges = mergesDue(m_jobCase);
  if (merges.isEmpty() && !beforeMerging) {
    Logger::info(tr("No patches to merge."));
    return false;
  }
  // The snapshot comes first, so undoing also takes back the merge saved with the project
  m_jobs.clear();
  beginOperation(std::make_unique<MergePatchesOperation>());
  if (beforeMerging) {
    beforeMerging();
    merges = mergesDue(m_jobCase);
  }
  QJsonArray list, regions;
  for (const PatchMerge &merge : std::as_const(merges)) {
    list.append(QJsonObject{{QStringLiteral("region"), merge.region},
                            {QStringLiteral("into"), merge.into},
                            {QStringLiteral("patches"), QJsonArray::fromStringList(merge.patches)}});
    if (!regions.contains(merge.region))
      regions.append(merge.region);
  }
  const int processors = meshDecomposed() ? int(processorDirectories(m_jobCase).size()) : 1;
  if (merges.isEmpty() || !queueMergeJobs(merges, processors)) {
    m_jobs.clear();
    endOperation(false);
    return false;
  }
  startNextJob();
  emit availabilityChanged();
  return true;
}

bool MeshWorkflow::mergeMeshPatches(const QString &region, const QStringList &patches, const QString &into) {
  static const QRegularExpression valid(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
  const QString target = into.trimmed();
  if (!valid.match(target).hasMatch()) {
    emit errorOccurred(tr("%1 is not a name OpenFOAM can read: letters, digits, and _, not starting with a digit.").arg(target));
    return false;
  }
  const QVector<BoundaryPatch> existing = regionBoundaries(m_project->caseDirectory()).value(region);
  QStringList sources;
  QSet<QString> types;
  for (const BoundaryPatch &patch : existing) {
    if (patch.name == target && isInterfacePatch(patch.type)) {
      emit errorOccurred(tr("%1 is an interface between regions, which cannot take other patches.").arg(target));
      return false;
    }
    if (!patches.contains(patch.name) || patch.name == target)
      continue;
    if (isInterfacePatch(patch.type)) {
      emit errorOccurred(tr("%1 is an interface between regions, which cannot be merged.").arg(patch.name));
      return false;
    }
    sources << patch.name;
    types.insert(patchKind(region, patch));
  }
  for (const BoundaryPatch &patch : existing)
    if (patch.name == target)
      types.insert(patchKind(region, patch));
  if (sources.isEmpty()) {
    emit errorOccurred(tr("Choose the patches of %1 to merge into %2.").arg(region, target));
    return false;
  }
  if (types.size() > 1) {
    emit errorOccurred(tr("These patches are of different kinds (%1): merge patches of one kind.").arg(QStringList(types.values()).join(QStringLiteral(", "))));
    return false;
  }
  return startPatchMerges([&] {
    SnappySettings settings = m_project->caseModel().snappy;
    bool joined = false;
    for (PatchMerge &merge : settings.patchMerges) {
      if (merge.region == region && merge.into == target) {
        for (const QString &name : std::as_const(sources))
          if (!merge.patches.contains(name))
            merge.patches << name;
        joined = true;
      }
    }
    if (!joined)
      settings.patchMerges.append({region, target, sources});
    m_project->setSnappy(settings);
    m_project->saveProject();
    emit patchMergingChanged();
  });
}

bool MeshWorkflow::isEmptyDictionary(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly))
    return false;
  QString text = QString::fromUtf8(file.readAll());
  // Comments, then the header, then empty sub-dictionaries
  text.remove(QRegularExpression(QStringLiteral(R"(/\*.*?\*/)"), QRegularExpression::DotMatchesEverythingOption));
  text.remove(QRegularExpression(QStringLiteral(R"(//[^\n]*)")));
  text.remove(QRegularExpression(QStringLiteral(R"(\bFoamFile\s*\{[^}]*\})")));
  const QRegularExpression emptyBlock(QStringLiteral(R"(\b[A-Za-z]\w*\s*\{\s*\})"));
  while (text.contains(emptyBlock))
    text.remove(emptyBlock);
  return text.trimmed().isEmpty();
}

void MeshWorkflow::removeRegionMeshes() {
  const QDir caseDirectory(m_project->caseDirectory());
  const QDir constant(caseDirectory.filePath(QStringLiteral("constant")));
  // A region's mesh is splitMeshRegions', which writes its addressing to the whole mesh
  for (const QString &name : constant.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
    const QString polyMesh = constant.filePath(name + QStringLiteral("/polyMesh"));
    if (!QFile::exists(polyMesh + QStringLiteral("/cellRegionAddressing")))
      continue;
    QDir(polyMesh).removeRecursively();
    constant.rmdir(name);
  }
  QFile::remove(constant.filePath(QStringLiteral("cellToRegion")));
  QFile::remove(caseDirectory.filePath(QStringLiteral("0/cellToRegion")));
}

// ── Bodies of a CAD item as a part of their own ──

namespace {

QString cadBodiesKey(const QString &path) {
  const QFileInfo info(path);
  return QStringLiteral("%1|%2|%3").arg(info.absoluteFilePath()).arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
}

} // namespace

void MeshWorkflow::listCadBodies(const QString &id) {
  const CadItem *item = m_project->cadItem(id);
  if (!item)
    return;
  const QString path = m_project->projectPath(item->file);
  const QString key = cadBodiesKey(path);
  if (m_cadBodies.contains(key)) {
    emit cadBodiesListed(id, m_cadBodies.value(key));
    return;
  }
  auto listed = std::make_shared<GeometryConverter::StepBodies>();
  QThread *thread = QThread::create([path, listed] { *listed = GeometryConverter::listStepBodies(path); });
  connect(thread, &QThread::finished, this, [this, thread, id, key, listed] {
    thread->deleteLater();
    if (!listed->error.isEmpty()) {
      emit errorOccurred(tr("Cannot list the bodies of %1: %2").arg(id, listed->error));
      return;
    }
    QVariantList bodies;
    for (int i = 0; i < listed->bodies.size(); ++i)
      bodies.append(QVariantMap{{QStringLiteral("index"), i},
                                {QStringLiteral("name"), listed->bodies[i].name},
                                {QStringLiteral("volume"), listed->bodies[i].volume}});
    m_cadBodies.insert(key, bodies);
    emit cadBodiesListed(id, bodies);
  });
  thread->start();
}

void MeshWorkflow::addCadBodies(const QString &id, const QVariantList &indices, const QString &name, const QString &region, bool merge) {
  if (isBusy())
    return;
  const CadItem *item = m_project->cadItem(id);
  if (!item) {
    emit errorOccurred(tr("The project has no CAD item named %1.").arg(id));
    return;
  }
  static const QRegularExpression fileName(QStringLiteral("^[A-Za-z][A-Za-z0-9_]*$"));
  const QString trimmed = name.trimmed();
  if (!fileName.match(trimmed).hasMatch()) {
    emit errorOccurred(tr("\"%1\" cannot name a part: use letters, digits, and _, starting with a letter.").arg(trimmed));
    return;
  }
  if (m_project->cadItem(trimmed) || !stlFile(trimmed).isEmpty()) {
    emit errorOccurred(tr("The project has %1 already: give the part another name.").arg(trimmed));
    return;
  }
  QList<int> chosen;
  for (const QVariant &index : indices)
    chosen << index.toInt();
  if (chosen.isEmpty()) {
    emit errorOccurred(tr("Choose at least one body."));
    return;
  }
  auto directory = std::make_shared<QTemporaryDir>();
  if (!directory->isValid()) {
    emit errorOccurred(tr("Cannot create a temporary directory: %1").arg(directory->errorString()));
    return;
  }
  const QString source = m_project->projectPath(item->file);
  const QString target = QDir(directory->path()).filePath(trimmed + QStringLiteral(".step"));
  auto error = std::make_shared<QString>();
  m_cadProject = m_project->filePath();
  m_step = Step::CadBodies;
  emit availabilityChanged();
  Logger::info(tr("Adding %n body(ies) of %1 as %2…", "", int(chosen.size())).arg(id, trimmed));
  m_cadThread = QThread::create([source, target, chosen, error, merged = merge ? trimmed : QString()] {
    *error = GeometryConverter::extractStepBodies(source, target, chosen, merged);
  });
  connect(m_cadThread, &QThread::finished, this, [this, directory, error, id, trimmed, region, count = chosen.size()] {
    m_cadThread->deleteLater();
    m_cadThread = nullptr;
    m_step = Step::None;
    emit availabilityChanged();
    if (m_project->filePath() != m_cadProject)
      return;
    if (!error->isEmpty()) {
      emit errorOccurred(tr("Cannot add the bodies of %1: %2").arg(id, *error));
      emit cadBodiesAdded({});
      return;
    }
    bool added = false;
    m_project->runOperation(std::make_unique<ExtractBodiesOperation>(QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("name"), trimmed}}),
                            [&] {
                              CadItem part;
                              part.id = trimmed;
                              part.kind = QStringLiteral("part");
                              QString failure;
                              added = m_project->addSplitCad(id, part, directory->path(), &failure);
                              if (!added)
                                emit errorOccurred(failure);
                              if (added && MeshRegion::types().contains(region))
                                setGeometryRegion(trimmed, region);
                              return added;
                            });
    if (added)
      Logger::info(tr("%1: %n body(ies) of %2%3; %2 is no longer meshed", "", int(count))
                       .arg(trimmed, id, MeshRegion::types().contains(region) ? tr(", a %1 region").arg(region) : QString()));
    emit cadBodiesAdded(added ? trimmed : QString());
  });
  m_cadThread->start();
}

void MeshWorkflow::addCadBodiesApart(const QString &id, const QVariantList &indices, const QString &region) {
  if (isBusy())
    return;
  const CadItem *item = m_project->cadItem(id);
  if (!item) {
    emit errorOccurred(tr("The project has no CAD item named %1.").arg(id));
    return;
  }
  const QString source = m_project->projectPath(item->file);
  const QVariantList listed = m_cadBodies.value(cadBodiesKey(source));
  if (listed.isEmpty()) {
    emit errorOccurred(tr("The bodies of %1 have not been read yet.").arg(id));
    return;
  }
  auto directory = std::make_shared<QTemporaryDir>();
  if (!directory->isValid()) {
    emit errorOccurred(tr("Cannot create a temporary directory: %1").arg(directory->errorString()));
    return;
  }
  // Each body's name from the CAD, as an OpenFOAM word unique among them and in the project
  QList<QPair<int, QPair<QString, QString>>> targets;
  QStringList names;
  QStringList taken;
  for (const QVariant &value : indices) {
    const int index = value.toInt();
    if (index < 0 || index >= listed.size())
      continue;
    const QString wanted = GeometryConverter::partName(listed[index].toMap().value(QStringLiteral("name")).toString(), taken,
                                                       QStringLiteral("body"));
    QString name = m_project->uniqueGeometryId(wanted);
    for (int n = 2; names.contains(name); ++n)
      name = m_project->uniqueGeometryId(QStringLiteral("%1_%2").arg(wanted).arg(n));
    names << name;
    taken << name;
    targets.append({index, {QDir(directory->path()).filePath(name + QStringLiteral(".step")), name}});
  }
  if (targets.isEmpty()) {
    emit errorOccurred(tr("Choose at least one body."));
    return;
  }
  auto error = std::make_shared<QString>();
  m_cadProject = m_project->filePath();
  m_step = Step::CadBodies;
  emit availabilityChanged();
  Logger::info(tr("Adding %n body(ies) of %1 as parts of their own…", "", int(names.size())).arg(id));
  m_cadThread = QThread::create([source, targets, error] { *error = GeometryConverter::extractStepBodiesApart(source, targets); });
  connect(m_cadThread, &QThread::finished, this, [this, directory, error, id, names, region] {
    m_cadThread->deleteLater();
    m_cadThread = nullptr;
    m_step = Step::None;
    emit availabilityChanged();
    if (m_project->filePath() != m_cadProject)
      return;
    if (!error->isEmpty()) {
      emit errorOccurred(tr("Cannot add the bodies of %1: %2").arg(id, *error));
      emit cadBodiesAddedApart({});
      return;
    }
    bool added = false;
    m_project->runOperation(std::make_unique<ExtractBodiesOperation>(QJsonObject{{QStringLiteral("id"), id},
                                                                                 {QStringLiteral("names"), QJsonArray::fromStringList(names)}}),
                            [&] {
                              QVector<CadItem> parts;
                              for (const QString &name : names) {
                                CadItem part;
                                part.id = name;
                                part.kind = QStringLiteral("part");
                                parts << part;
                              }
                              QString failure;
                              added = m_project->addSplitCads(id, parts, directory->path(), &failure);
                              if (!added)
                                emit errorOccurred(failure);
                              if (added && MeshRegion::types().contains(region))
                                setGeometryRegions(names, region);
                              return added;
                            });
    if (added)
      Logger::info(tr("%n part(s) from the bodies of %1%2: %3; %1 is no longer meshed", "", int(names.size()))
                       .arg(id, MeshRegion::types().contains(region) ? tr(", each a %1 region").arg(region) : QString(),
                            shortList(names)));
    emit cadBodiesAddedApart(added ? names : QStringList());
  });
  m_cadThread->start();
}

void MeshWorkflow::removeCadBodies(const QString &id, const QVariantList &indices) { editCadBodies(id, indices, false); }

void MeshWorkflow::combineCadBodies(const QString &id, const QVariantList &indices) { editCadBodies(id, indices, true); }

void MeshWorkflow::editCadBodies(const QString &id, const QVariantList &indices, bool combine) {
  if (isBusy())
    return;
  const CadItem *item = m_project->cadItem(id);
  if (!item) {
    emit errorOccurred(tr("The project has no CAD item named %1.").arg(id));
    return;
  }
  if (item->kind != QLatin1String("part")) {
    emit errorOccurred(tr("%1 is a fluid domain: its bodies are what fluidx extracted, and are not edited.").arg(id));
    return;
  }
  QList<int> chosen;
  for (const QVariant &index : indices) {
    if (!chosen.contains(index.toInt()))
      chosen << index.toInt();
  }
  std::sort(chosen.begin(), chosen.end());
  if (chosen.isEmpty() || (combine && chosen.size() < 2)) {
    emit errorOccurred(combine ? tr("Choose at least two bodies to combine.") : tr("Choose at least one body to delete."));
    return;
  }
  auto directory = std::make_shared<QTemporaryDir>();
  if (!directory->isValid()) {
    emit errorOccurred(tr("Cannot create a temporary directory: %1").arg(directory->errorString()));
    return;
  }
  const QString source = m_project->projectPath(item->file);
  const QString target = QDir(directory->path()).filePath(QFileInfo(source).fileName());
  const QString file = item->file;
  auto edit = std::make_shared<GeometryConverter::StepBodiesEdit>();
  m_cadProject = m_project->filePath();
  m_step = Step::CadBodies;
  emit availabilityChanged();
  Logger::info(combine ? tr("Combining %1 bodies of %2…").arg(chosen.size()).arg(id)
                       : chosen.size() == 1 ? tr("Deleting a body of %1…").arg(id)
                                            : tr("Deleting %1 bodies of %2…").arg(chosen.size()).arg(id));
  m_cadThread = QThread::create([source, target, chosen, combine, edit] {
    *edit = combine ? GeometryConverter::editStepBodies(source, target, {}, chosen)
                    : GeometryConverter::editStepBodies(source, target, chosen, {});
  });
  connect(m_cadThread, &QThread::finished, this, [this, directory, target, edit, id, file, combine, count = int(chosen.size())] {
    m_cadThread->deleteLater();
    m_cadThread = nullptr;
    m_step = Step::None;
    emit availabilityChanged();
    if (m_project->filePath() != m_cadProject)
      return;
    if (!edit->error.isEmpty()) {
      emit errorOccurred(tr("Cannot edit the bodies of %1: %2").arg(id, edit->error));
      emit cadBodiesEdited(id, {});
      return;
    }
    bool done = false;
    m_project->runOperation(std::make_unique<EditCadBodiesOperation>(QJsonObject{{QStringLiteral("id"), id},
                                                                                 {QStringLiteral("file"), file},
                                                                                 {QStringLiteral("action"), combine ? QStringLiteral("combine") : QStringLiteral("remove")},
                                                                                 {QStringLiteral("count"), count}}),
                            [&] {
                              QString failure;
                              done = m_project->replaceCadFile(id, target, &failure);
                              if (!done)
                                emit errorOccurred(failure);
                              return done;
                            });
    if (!done) {
      emit cadBodiesEdited(id, {});
      return;
    }
    QString message;
    if (!combine)
      message = (count == 1 ? tr("A body deleted from %1").arg(id) : tr("%1 bodies deleted from %2").arg(count).arg(id))
                + tr(", which has %1 now.").arg(edit->bodies);
    else if (edit->pieces > 1)
      message = tr("%1 bodies of %2 combined, but not all of them touch: the union is %3 separate bodies, %4 has %5 now.")
                    .arg(count).arg(id).arg(edit->pieces).arg(id).arg(edit->bodies);
    else
      message = tr("%1 bodies of %2 combined into one; %2 has %3 now.").arg(count).arg(id).arg(edit->bodies);
    if (m_project->cadItem(id) && !m_project->cadItem(id)->stl.isEmpty())
      message += QLatin1Char(' ') + tr("Its STL is older than it now: convert it again to mesh the change.");
    Logger::info(message);
    emit cadBodiesEdited(id, message);
  });
  m_cadThread->start();
}

void MeshWorkflow::turnImportedCad(const QString &id) {
  const CadItem *item = m_project->cadItem(id);
  if (!item || item->kind != QLatin1String("part"))
    return;
  const CadOrientation::Origin origin = CadOrientation::detect(m_project->projectPath(item->file));
  if (origin.software.isEmpty())
    return;
  if (origin.up.isEmpty()) {
    Logger::info(tr("%1 was written by %2, whose up axis is not known: it is kept as it is. If it lies on its side, turn it in its Geometry panel.")
                     .arg(id, origin.software));
    return;
  }
  if (origin.up == QLatin1String("+z") || !CadOrientation::isIdentity(item->turn))
    return;
  if (isBusy()) {
    if (!m_pendingTurns.contains(id))
      m_pendingTurns << id;
    Logger::info(tr("%1 came from %2, whose up is %3: it will be turned once the job under way ends.")
                     .arg(id, origin.software, CadOrientation::describe(origin.up).section(QLatin1Char(' '), 0, 0)));
    return;
  }
  turnCad(id, origin.up, origin.software);
}

void MeshWorkflow::turnCadUp(const QString &id, const QString &axis) {
  if (!CadOrientation::validAxis(axis) || axis == QLatin1String("+z"))
    return;
  turnCad(id, axis, {});
}

void MeshWorkflow::rotateCad(const QString &id, const QString &about, int degrees) {
  const CadOrientation::Rotation rotation = CadOrientation::quarterTurn(about, degrees);
  if (CadOrientation::isIdentity(rotation)) {
    emit errorOccurred(tr("A CAD part turns by 90, -90, or 180 degrees about x, y, or z."));
    return;
  }
  const QString turn = tr("%1° about %2").arg(degrees > 0 ? QStringLiteral("+%1").arg(degrees) : QString::number(degrees), about.toUpper());
  rotateCad(id, rotation,
            QJsonObject{{QStringLiteral("about"), about.toLower()}, {QStringLiteral("degrees"), degrees}},
            tr("Turning %1 by %2…").arg(id, turn), tr("%1 turned by %2.").arg(id, turn));
}

void MeshWorkflow::turnCad(const QString &id, const QString &axis, const QString &software) {
  const QString was = CadOrientation::describe(axis).section(QLatin1Char(' '), 0, 0);
  rotateCad(id, CadOrientation::turnToZ(axis),
            QJsonObject{{QStringLiteral("axis"), axis}, {QStringLiteral("software"), software}},
            software.isEmpty() ? tr("Turning %1 so its %2 is up…").arg(id, was)
                               : tr("%1 came from %2, whose up is %3: turning it so it is up here too…").arg(id, software, was),
            software.isEmpty() ? tr("%1 turned so its %2 is up.").arg(id, was)
                               : tr("%1 came from %2, whose up is %3: it is turned so it is up here too (Undo keeps it as it was).").arg(id, software, was));
}

void MeshWorkflow::rotateCad(const QString &id, const CadOrientation::Rotation &rotation, QJsonObject params,
                             const QString &starting, const QString &finished) {
  if (isBusy()) {
    emit errorOccurred(tr("Wait for the job under way to end before turning %1.").arg(id));
    emit cadTurned(id, {});
    return;
  }
  const CadItem *item = m_project->cadItem(id);
  if (!item) {
    emit errorOccurred(tr("The project has no CAD item named %1.").arg(id));
    return;
  }
  if (item->kind != QLatin1String("part")) {
    emit errorOccurred(tr("%1 is a fluid domain, placed where its part is: turn the part, then extract the fluid again.").arg(id));
    emit cadTurned(id, {});
    return;
  }
  auto directory = std::make_shared<QTemporaryDir>();
  if (!directory->isValid()) {
    emit errorOccurred(tr("Cannot create a temporary directory: %1").arg(directory->errorString()));
    return;
  }
  const QString source = m_project->projectPath(item->file);
  const QString target = QDir(directory->path()).filePath(QFileInfo(source).fileName());
  params.insert(QStringLiteral("id"), id);
  params.insert(QStringLiteral("file"), item->file);
  auto error = std::make_shared<QString>();
  m_cadProject = m_project->filePath();
  m_step = Step::CadTurn;
  emit availabilityChanged();
  Logger::info(starting);
  m_cadThread = QThread::create([source, target, rotation, error] { *error = GeometryConverter::turnStep(source, target, rotation); });
  connect(m_cadThread, &QThread::finished, this, [this, directory, target, error, id, params, rotation, finished] {
    m_cadThread->deleteLater();
    m_cadThread = nullptr;
    m_step = Step::None;
    if (m_project->filePath() != m_cadProject) {
      emit availabilityChanged();
      return;
    }
    if (!error->isEmpty()) {
      emit errorOccurred(tr("Cannot turn %1: %2").arg(id, *error));
      emit cadTurned(id, {});
      emit availabilityChanged();
      return;
    }
    bool done = false;
    m_project->runOperation(std::make_unique<TurnCadOperation>(params), [&] {
      QString failure;
      done = m_project->turnCadFile(id, target, rotation, &failure);
      if (!done)
        emit errorOccurred(failure);
      return done;
    });
    if (!done) {
      emit cadTurned(id, {});
      emit availabilityChanged();
      return;
    }
    QString message = finished;
    if (m_project->cadItem(id) && !m_project->cadItem(id)->stl.isEmpty())
      message += QLatin1Char(' ') + tr("Its STL is older than it now: convert it again to mesh the change.");
    Logger::info(message);
    emit cadTurned(id, message);
    emit availabilityChanged();
  });
  m_cadThread->start();
}

QVariantList MeshWorkflow::meshRegionPatches() const {
  QVariantList regions;
  if (!m_project->hasCase())
    return regions;
  const QDir caseDirectory(m_project->caseDirectory());
  // A decomposed case has them in each processor directory
  QString constant = QStringLiteral("constant");
  if (!caseDirectory.exists(constant + QStringLiteral("/polyMesh")) && caseDirectory.exists(QStringLiteral("processor0/constant")))
    constant = QStringLiteral("processor0/constant");
  QMap<QString, QString> types;
  for (const MeshRegion &region : m_project->caseModel().snappy.meshedRegions(m_project->caseModel().blockMesh))
    types.insert(region.name, region.type);
  static const QRegularExpression patch(QStringLiteral(R"(^\s*(\S+)\s*\{[^{}]*?\btype\s+(\w+)\s*;)"), QRegularExpression::MultilineOption);
  for (const QString &name : QDir(caseDirectory.filePath(constant)).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
    const QString polyMesh = constant + QLatin1Char('/') + name + QStringLiteral("/polyMesh/");
    if (!caseDirectory.exists(polyMesh + QStringLiteral("cellRegionAddressing")))
      continue;
    QFile file(caseDirectory.filePath(polyMesh + QStringLiteral("boundary")));
    if (!file.open(QIODevice::ReadOnly))
      continue;
    QStringList patches;
    QVariantMap patchTypes;
    const QString text = QString::fromLatin1(file.readAll());
    for (auto it = patch.globalMatch(text); it.hasNext();) {
      const QRegularExpressionMatch match = it.next();
      if (match.captured(1).startsWith(QLatin1String("procBoundary")))
        continue;
      patches << match.captured(1);
      patchTypes.insert(match.captured(1), match.captured(2));
    }
    regions.append(QVariantMap{{QStringLiteral("name"), name},
                               {QStringLiteral("type"), types.value(name, QStringLiteral("fluid"))},
                               {QStringLiteral("patches"), patches},
                               {QStringLiteral("patchTypes"), patchTypes}});
  }
  return regions;
}
