#include "Operation.h"
#include "Operations.h"

#include "ProjectManager.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>

#include <functional>

namespace CasePaths {

const QString polyMesh = QStringLiteral("constant/polyMesh");
const QString meshSteps = QStringLiteral("meshSteps");
const QStringList stepNames = {QStringLiteral("block"), QStringLiteral("castellated"), QStringLiteral("snapped"), QStringLiteral("layers")};

QString caseRelative(const ProjectManager &project, const QString &path) {
  const QString relative = QDir(project.projectDirectory()).relativeFilePath(project.caseDirectory());
  return path.isEmpty() ? relative : relative + QLatin1Char('/') + path;
}

QString geometryFile(const ProjectManager &project, const QString &id) {
  for (const QString &file : project.caseModel().geometry) {
    if (QFileInfo(file).completeBaseName() == id)
      return QDir::cleanPath(file);
  }
  return {};
}

QStringList processorDirectories(const ProjectManager &project) {
  QStringList directories;
  for (const QString &name : QDir(project.caseDirectory()).entryList({QStringLiteral("processor*")}, QDir::Dirs | QDir::NoDotAndDotDot))
    directories.append(caseRelative(project, name));
  return directories;
}

} // namespace CasePaths

QJsonObject RecordedCommand::toJson() const {
  QJsonObject files;
  for (auto it = this->files.cbegin(); it != this->files.cend(); ++it)
    files.insert(it.key(), it.value());
  QJsonObject json{{QStringLiteral("program"), program}, {QStringLiteral("arguments"), QJsonArray::fromStringList(arguments)},
                   {QStringLiteral("files"), files}};
  if (processors > 1)
    json.insert(QStringLiteral("processors"), processors);
  return json;
}

RecordedCommand RecordedCommand::fromJson(const QJsonObject &json) {
  RecordedCommand command;
  command.program = json.value(QStringLiteral("program")).toString();
  for (const QJsonValue &argument : json.value(QStringLiteral("arguments")).toArray())
    command.arguments.append(argument.toString());
  command.processors = qMax(1, json.value(QStringLiteral("processors")).toInt(1));
  const QJsonObject files = json.value(QStringLiteral("files")).toObject();
  for (auto it = files.constBegin(); it != files.constEnd(); ++it)
    command.files.insert(it.key(), it.value().toString());
  return command;
}

QStringList Operation::documentPaths(const ProjectManager &) const { return {}; }
QStringList Operation::copiedPaths(const ProjectManager &) const { return {}; }
QStringList Operation::movedPaths(const ProjectManager &) const { return {}; }
bool Operation::afterRestore(ProjectManager &, QString *) const { return true; }
bool Operation::supersedes(const Operation &) const { return false; }

std::unique_ptr<Operation> Operation::create(const QString &kind, const QJsonObject &params) {
  using Make = std::function<std::unique_ptr<Operation>(const QJsonObject &)>;
  static const QMap<QString, Make> kinds = [] {
    QMap<QString, Make> map;
    const auto add = [&map](auto make) {
      const std::unique_ptr<Operation> sample = make(QJsonObject());
      map.insert(sample->kind(), make);
    };
    add([](const QJsonObject &p) { return std::make_unique<ImportStlOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<StlFileOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<RenameStlOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<RenameStlPartOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<ImportCadOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<FluidDomainOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<ConvertCadOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<SplitGeometryOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<ExtractBodiesOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<EditCadBodiesOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<TurnCadOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<StlPatchOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<BlockMeshOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<SnappyOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<SnappyStepOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<MergeStepsOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<CfMeshOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<ImproveMeshOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<RenumberMeshOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<ImportMeshOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<ReconstructOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<DeleteMeshOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<RenameMeshPatchOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<MergePatchesOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<FeatureEdgesOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<WriteCaseOperation>(p); });
    add([](const QJsonObject &p) { return std::make_unique<SolveOperation>(p); });
    return map;
  }();
  const auto make = kinds.find(kind);
  return make == kinds.end() ? nullptr : (*make)(params);
}
