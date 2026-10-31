#include "MeshWorkflow.h"

#include "CaseWriter.h"
#include "DictRenderer.h"
#include "FoamJobRunner.h"
#include "ProjectManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <cmath>

namespace {

const QString kBlockMeshDict = QStringLiteral("system/blockMeshDict");

template <typename T> QVariantList toList(const std::array<T, 3> &values) {
  return {values[0], values[1], values[2]};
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
  return {{QStringLiteral("min"), toList(settings.min)},
          {QStringLiteral("max"), toList(settings.max)},
          {QStringLiteral("cells"), toList(settings.cells)},
          {QStringLiteral("grading"), toList(settings.grading)}};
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
  if (!settings.hasDomain || !settings.validationError().isEmpty())
    return {};
  QVariantMap preview;
  const char *const axes[] = {"x", "y", "z"};
  for (int axis = 0; axis < 3; ++axis) {
    QVariantList positions;
    for (const double position : settings.segmentPositions(axis))
      positions.append(position);
    preview[QLatin1String(axes[axis])] = positions;
  }
  return preview;
}

QString MeshWorkflow::blockedReason() const {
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
  if (m_selectedStl.isEmpty() || !m_project->hasCase())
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
  if (axis < 0 || axis > 2)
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

  // The hash must reach the disk with the file, or a reopened project would
  // report its own dictionary as edited
  m_project->recordGeneratedFile(kBlockMeshDict, contentHash(dict));
  return m_project->saveProject();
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
