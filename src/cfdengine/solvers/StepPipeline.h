#ifndef STEPPIPELINE_H
#define STEPPIPELINE_H

#include "Command.h"

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

class DictBuilder;

/** One step of running a case. */
struct PipelineStep {
  // Unique in the pipeline: "setFields", "setFields:heater", "solve"
  QString id;
  // mesh, patches, zones, regions, init, decompose, solve, or post
  QString stage;
  Command command;
  // Case files the step reads, as written (after the layout)
  QStringList inputFiles;
  // Of the command line and the inputs' contents; see StepPipeline::hashInputs
  QString inputsHash;
};

enum class StepState {
  // Never completed
  Pending,
  // Completed with the inputs it has now, after every earlier step did
  Done,
  // Completed, but its inputs changed since, or an earlier step must run again
  Stale,
};

/**
 * StepPipeline — the steps that take a case from its mesh to its results, from the
 * blueprint, modules, addons, and initialization: in the order of their stages
 * (mesh < patches < zones < regions < init < decompose < solve < post), each stage's in the order
 * added. A step's state comes from the hash of its inputs when it last completed, as
 * the project records them: a changed input makes it, and everything after it, stale.
 * The mesh stage is listed for its state only: MeshWorkflow runs meshing.
 */
class StepPipeline {
public:
  static const QStringList &stages();

  void add(const PipelineStep &step);
  const QVector<PipelineStep> &steps() const { return m_steps; }
  const PipelineStep *step(const QString &id) const;
  // The commands to run, in order; the mesh stage's only if asked for
  QList<Command> commands(bool includeMesh = false) const;

  // Sets each step's hash from its command and the rendered contents of its input
  // files among files; an input files does not have counts as missing
  void hashInputs(const DictBuilder &files);
  // Each step's state, from the hashes recorded when steps completed
  QMap<QString, StepState> states(const QMap<QString, QString> &recorded) const;
  // Records the step as completed with its current inputs
  void markDone(const QString &id, QMap<QString, QString> &recorded) const;

private:
  QVector<PipelineStep> m_steps;
};

#endif // !STEPPIPELINE_H
