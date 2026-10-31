#include "MeshWorkflow.h"

#include "CaseWriter.h"
#include "DictRenderer.h"
#include "FoamJobRunner.h"
#include "FoamVariant.h"
#include "ProjectManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace {

const QString kBlockMeshDict = QStringLiteral("system/blockMeshDict");
const QString kPolyMesh = QStringLiteral("constant/polyMesh");
const QString kPolyMeshBackup = QStringLiteral("constant/polyMesh.beforeImport");
// A source file whose path OpenFOAM cannot read is converted from this copy
const QString kImportCopy = QStringLiteral("importing.msh");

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

} // namespace

MeshWorkflow::MeshWorkflow(ProjectManager *project, FoamJobRunner *runner, QObject *parent)
    : QObject(parent), m_project(project), m_runner(runner) {
  connect(m_project, &ProjectManager::projectOpened, this, &MeshWorkflow::onProjectOpened);
  connect(m_runner, &FoamJobRunner::stateChanged, this, &MeshWorkflow::onJobStateChanged);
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
  return settings.hasDomain ? settings.validationError() : QString();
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
  return m_project->hasCase() &&
         QFile::exists(QDir(m_project->caseDirectory()).filePath(QStringLiteral("constant/polyMesh/boundary")));
}

QVariantMap MeshWorkflow::importedMesh() const {
  const ImportedMesh &mesh = m_project->caseModel().importedMesh;
  if (!mesh.exists())
    return {};
  return {{QStringLiteral("file"), mesh.file}, {QStringLiteral("scale"), mesh.scale}};
}

void MeshWorkflow::setStlBounds(const QVariantMap &bounds) {
  const QVariant previous = m_stlBounds.value(m_selectedStl);
  m_stlBounds = bounds;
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
  settings.patches[side] = name;
  m_project->setBlockMesh(settings);
  emit domainChanged();
  emit availabilityChanged();
}

bool MeshWorkflow::writeDictionaries(bool overwrite) {
  const QString caseDirectory = m_project->caseDirectory();
  const CaseModel &model = m_project->caseModel();
  const QByteArray dict = renderBlockMeshDict(model.blockMesh);

  if (!overwrite) {
    const QString conflict = overwriteConflict(caseDirectory, kBlockMeshDict, dict,
                                               model.generatedFiles.value(kBlockMeshDict));
    if (!conflict.isEmpty()) {
      emit overwriteConfirmationRequired(kBlockMeshDict, conflict);
      return false;
    }
  }

  QString error;
  if (!writeCaseFile(caseDirectory, kBlockMeshDict, dict, &error)) {
    emit errorOccurred(error);
    return false;
  }
  if (!writeSupportingFiles())
    return false;

  // The hash must reach the disk with the file, or a reopened project would
  // report its own dictionary as edited
  m_project->recordGeneratedFile(kBlockMeshDict, contentHash(dict));
  return m_project->saveProject();
}

bool MeshWorkflow::writeSupportingFiles() {
  const QString caseDirectory = m_project->caseDirectory();
  const CaseModel &model = m_project->caseModel();
  QString error;
  // Needed for the tools to start. Only ever created, so meshing never touches
  // a solver setup that exists already.
  const std::pair<QString, QByteArray> supporting[] = {
      {QStringLiteral("system/controlDict"), renderDefaultControlDict(model.solver)},
      {QStringLiteral("system/fvSchemes"), renderDefaultFvSchemes()},
      {QStringLiteral("system/fvSolution"), renderDefaultFvSolution()}};
  for (const auto &[path, contents] : supporting) {
    if (QFile::exists(QDir(caseDirectory).filePath(path)))
      continue;
    if (!writeCaseFile(caseDirectory, path, contents, &error)) {
      emit errorOccurred(error);
      return false;
    }
  }
  return true;
}

void MeshWorkflow::generateMesh(bool overwrite) {
  if (isBusy())
    return;
  if (const QString reason = blockedReason(); !reason.isEmpty()) {
    emit errorOccurred(reason);
    return;
  }
  if (m_runner->isRunning()) {
    emit errorOccurred(tr("Another OpenFOAM job is running. Stop it before meshing."));
    return;
  }
  if (!writeDictionaries(overwrite))
    return;

  setReport({});
  m_jobCase = m_project->caseDirectory();
  m_step = Step::BlockMesh;
  emit availabilityChanged();
  m_runner->run(QStringLiteral("blockMesh"), {}, m_jobCase);
}

void MeshWorkflow::checkMesh() {
  if (isBusy() || !hasMesh())
    return;
  if (m_runner->isRunning()) {
    emit errorOccurred(tr("Another OpenFOAM job is running. Stop it before checking the mesh."));
    return;
  }
  setReport({});
  m_jobCase = m_project->caseDirectory();
  m_step = Step::CheckMesh;
  emit availabilityChanged();
  m_runner->run(QStringLiteral("checkMesh"), {}, m_jobCase);
}

void MeshWorkflow::importFluentMesh(const QString &file, double scale) {
  if (isBusy())
    return;
  if (!m_project->hasCase()) {
    emit errorOccurred(tr("Create or open a project with an OpenFOAM case."));
    return;
  }
  if (!std::isfinite(scale) || scale <= 0) {
    emit errorOccurred(tr("The mesh's scale must be greater than zero."));
    return;
  }
  if (!QFileInfo(file).isFile()) {
    emit errorOccurred(tr("Cannot read the mesh file: %1").arg(file));
    return;
  }
  if (m_runner->isRunning()) {
    emit errorOccurred(tr("Another OpenFOAM job is running. Stop it before importing a mesh."));
    return;
  }
  if (!writeSupportingFiles())
    return;

  QDir caseDirectory(m_project->caseDirectory());
  QString source = QFileInfo(file).absoluteFilePath();
  if (!foamPathProblem(source).isEmpty()) {
    caseDirectory.remove(kImportCopy);
    if (!QFile::copy(source, caseDirectory.filePath(kImportCopy))) {
      emit errorOccurred(tr("Cannot copy the mesh file into the case: %1").arg(file));
      return;
    }
    source = kImportCopy;
  }
  // The converter writes a mesh even from an unreadable file, so the old one
  // stays safe until the new one is known to be good
  QDir(caseDirectory.filePath(kPolyMeshBackup)).removeRecursively();
  if (caseDirectory.exists(kPolyMesh) && !caseDirectory.rename(kPolyMesh, kPolyMeshBackup)) {
    caseDirectory.remove(kImportCopy);
    emit errorOccurred(tr("Cannot set the current mesh aside: %1").arg(caseDirectory.filePath(kPolyMesh)));
    return;
  }

  QStringList arguments;
  if (scale != 1)
    arguments << QStringLiteral("-scale") << QString::number(scale, 'g', 17);
  arguments << source;

  setReport({});
  m_importing = {QFileInfo(file).fileName(), scale};
  m_jobCase = caseDirectory.path();
  m_step = Step::ImportMesh;
  emit availabilityChanged();
  m_runner->run(QStringLiteral("fluentMeshToFoam"), arguments, m_jobCase);
}

void MeshWorkflow::finishImport() {
  QDir caseDirectory(m_jobCase);
  caseDirectory.remove(kImportCopy);

  const FoamJobRunner::State state = m_runner->state();
  const bool completed = state == FoamJobRunner::State::Completed;
  const bool hasCells = meshCells(m_jobCase) > 0;
  if (!completed || !hasCells || m_jobCase != m_project->caseDirectory()) {
    QDir(caseDirectory.filePath(kPolyMesh)).removeRecursively();
    caseDirectory.rename(kPolyMeshBackup, kPolyMesh);
    emit availabilityChanged();
    if (state == FoamJobRunner::State::Failed)
      emit errorOccurred(tr("%1 See the Console or the log: %2")
                             .arg(m_runner->errorString(), m_runner->logFilePath()));
    else if (completed && !hasCells)
      emit errorOccurred(tr("%1 holds no mesh that fluentMeshToFoam can read. It needs an ASCII Fluent mesh file.")
                             .arg(m_importing.file));
    return;
  }

  QDir(caseDirectory.filePath(kPolyMeshBackup)).removeRecursively();
  m_project->setImportedMesh(m_importing);
  m_project->saveProject();
  emit domainChanged();
  emit availabilityChanged();
  emit meshReady(m_jobCase);
}

void MeshWorkflow::removeImportedMesh() {
  if (isBusy() || !m_project->caseModel().importedMesh.exists())
    return;
  if (m_runner->isRunning()) {
    emit errorOccurred(tr("Another OpenFOAM job is running. Stop it before removing the mesh."));
    return;
  }
  QDir caseDirectory(m_project->caseDirectory());
  if (!QDir(caseDirectory.filePath(kPolyMesh)).removeRecursively()) {
    emit errorOccurred(tr("Cannot delete the mesh: %1").arg(caseDirectory.filePath(kPolyMesh)));
    return;
  }
  m_project->setImportedMesh({});
  setReport({});
  emit meshCleared();
  // STLs imported alongside the mesh did not set a domain
  if (!m_project->caseModel().blockMesh.hasDomain)
    applySelectedBounds();
  m_project->saveProject();
  emit domainChanged();
  emit availabilityChanged();
}

void MeshWorkflow::onProjectOpened() {
  setReport({});
  // The viewport is about to load this project's own STLs and report their bounds
  m_stlBounds.clear();
  m_selectedStl.clear();
  emit stlChanged();
  emit domainChanged();
  emit autosizePercentChanged();
  emit availabilityChanged();
  if (hasMesh())
    emit meshReady(m_project->caseDirectory());
  else
    emit meshCleared();
}

void MeshWorkflow::onJobStateChanged() {
  if (m_step == Step::None || m_runner->isRunning())
    return;
  const Step step = m_step;
  m_step = Step::None;
  if (step == Step::ImportMesh) {
    finishImport();
    return;
  }
  emit availabilityChanged();

  // The user may have moved on to another project while the job ran
  const bool sameCase = m_jobCase == m_project->caseDirectory();
  const FoamJobRunner::State state = m_runner->state();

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
    emit errorOccurred(tr("%1 See the Console or the log: %2")
                           .arg(m_runner->errorString(), m_runner->logFilePath()));
  } else if (step == Step::BlockMesh && state == FoamJobRunner::State::Completed && sameCase) {
    emit meshReady(m_jobCase);
  }
}

void MeshWorkflow::setReport(const QVariantMap &report) {
  m_report = report;
  emit checkReportChanged();
}
