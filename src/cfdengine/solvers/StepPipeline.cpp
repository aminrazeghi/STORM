#include "StepPipeline.h"

#include "../DictRenderer.h"
#include "DictBuilder.h"

#include <QCryptographicHash>

const QStringList &StepPipeline::stages() {
  static const QStringList kStages = {QStringLiteral("mesh"), QStringLiteral("patches"), QStringLiteral("zones"), QStringLiteral("regions"),
                                      QStringLiteral("init"), QStringLiteral("decompose"), QStringLiteral("solve"),
                                      QStringLiteral("post")};
  return kStages;
}

void StepPipeline::add(const PipelineStep &step) {
  const int stage = stages().indexOf(step.stage);
  // After every step of its stage or an earlier one
  int at = 0;
  while (at < m_steps.size() && stages().indexOf(m_steps[at].stage) <= stage)
    ++at;
  m_steps.insert(at, step);
}

const PipelineStep *StepPipeline::step(const QString &id) const {
  for (const PipelineStep &candidate : m_steps) {
    if (candidate.id == id)
      return &candidate;
  }
  return nullptr;
}

QList<Command> StepPipeline::commands(bool includeMesh) const {
  QList<Command> list;
  for (const PipelineStep &candidate : m_steps) {
    if (includeMesh || candidate.stage != QLatin1String("mesh"))
      list << candidate.command;
  }
  return list;
}

void StepPipeline::hashInputs(const DictBuilder &files) {
  for (PipelineStep &candidate : m_steps) {
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData((QStringList{candidate.command.program} + candidate.command.arguments).join(QLatin1Char(' ')).toUtf8());
    for (const QString &path : candidate.inputFiles) {
      hash.addData(QByteArrayView("\n--- "));
      hash.addData(path.toUtf8());
      const DictFile *file = files.find(path);
      hash.addData(file ? QByteArrayView(renderFoamDictionary(*file)) : QByteArrayView("(missing)"));
    }
    candidate.inputsHash = QString::fromLatin1(hash.result().toHex());
  }
}

QMap<QString, StepState> StepPipeline::states(const QMap<QString, QString> &recorded) const {
  QMap<QString, StepState> result;
  bool earlierNotDone = false;
  for (const PipelineStep &candidate : m_steps) {
    StepState state = StepState::Pending;
    if (recorded.contains(candidate.id))
      state = !earlierNotDone && recorded.value(candidate.id) == candidate.inputsHash ? StepState::Done : StepState::Stale;
    result.insert(candidate.id, state);
    earlierNotDone = earlierNotDone || state != StepState::Done;
  }
  return result;
}

void StepPipeline::markDone(const QString &id, QMap<QString, QString> &recorded) const {
  if (const PipelineStep *found = step(id))
    recorded.insert(id, found->inputsHash);
}
