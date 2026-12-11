#ifndef OPERATIONS_H
#define OPERATIONS_H

#include "Operation.h"

/*
 * One class per operation. Each declares what its snapshot keeps and, where
 * undoing needs more than the snapshot, the rule for the mesh.
 */

// ── Geometry: no chain, as their result is exported as the final STL ──

// {id, file}: a new STL, or one replacing an STL of the same name
class ImportStlOperation : public Operation {
public:
  using Operation::Operation;
  QString kind() const override { return QStringLiteral("importStl"); }
  QString label() const override;
  QString tab() const override { return QStringLiteral("geometry"); }
  QString tool() const override { return QStringLiteral("surfaces"); }
  QStringList documentPaths(const ProjectManager &project) const override;
  QStringList copiedPaths(const ProjectManager &project) const override;
};

// {id, tool}: scale, unit, translate, rotate, split, clean, or subset
class StlFileOperation : public Operation {
public:
  using Operation::Operation;
  QString kind() const override { return QStringLiteral("stlFile"); }
  QString label() const override;
  QString tab() const override { return QStringLiteral("geometry"); }
  QString tool() const override;
  QStringList documentPaths(const ProjectManager &project) const override;
  QStringList copiedPaths(const ProjectManager &project) const override;
};

// {id, newId}
class RenameStlOperation : public Operation {
public:
  using Operation::Operation;
  QString kind() const override { return QStringLiteral("renameStl"); }
  QString label() const override;
  QString tab() const override { return QStringLiteral("geometry"); }
  QString tool() const override { return QStringLiteral("surfaces"); }
  QStringList documentPaths(const ProjectManager &project) const override;
  QStringList copiedPaths(const ProjectManager &project) const override;
};

// {id, part, newName}
class RenameStlPartOperation : public Operation {
public:
  using Operation::Operation;
  QString kind() const override { return QStringLiteral("renameStlPart"); }
  QString label() const override;
  QString tab() const override { return QStringLiteral("geometry"); }
  QString tool() const override { return QStringLiteral("surfaces"); }
  QStringList documentPaths(const ProjectManager &project) const override;
  QStringList copiedPaths(const ProjectManager &project) const override;
};

// {id, file}: a STEP part kept as CAD, or one replacing a part of the same name
class ImportCadOperation : public Operation {
public:
  using Operation::Operation;
  QString kind() const override { return QStringLiteral("importCad"); }
  QString label() const override;
  QString tab() const override { return QStringLiteral("geometry"); }
  QString tool() const override { return QStringLiteral("surfaces"); }
  QStringList documentPaths(const ProjectManager &project) const override;
  QStringList copiedPaths(const ProjectManager &project) const override;
};

// {id, name}: the fluid domain `name` extracted from the part `id`
class FluidDomainOperation : public Operation {
public:
  using Operation::Operation;
  QString kind() const override { return QStringLiteral("fluidDomain"); }
  QString label() const override;
  QString tab() const override { return QStringLiteral("geometry"); }
  QString tool() const override { return QStringLiteral("fluid-domain"); }
  QStringList documentPaths(const ProjectManager &project) const override;
  QStringList copiedPaths(const ProjectManager &project) const override;
};

// {ids}: CAD turned into the STLs meshing reads, with their patches and, for a fluid,
// the location in mesh
class ConvertCadOperation : public Operation {
public:
  using Operation::Operation;
  QString kind() const override { return QStringLiteral("convertCad"); }
  QString label() const override;
  QString tab() const override { return QStringLiteral("geometry"); }
  QString tool() const override { return QStringLiteral("surfaces"); }
  QStringList documentPaths(const ProjectManager &project) const override;
  QStringList copiedPaths(const ProjectManager &project) const override;
};

// {id, name}: the part of the STL or CAD item `id` on one side of a plane, added as `name`,
// with `id` suppressed
class SplitGeometryOperation : public Operation {
public:
  using Operation::Operation;
  QString kind() const override { return QStringLiteral("splitGeometry"); }
  QString label() const override;
  QString tab() const override { return QStringLiteral("geometry"); }
  QString tool() const override { return QStringLiteral("split-plane"); }
  QStringList documentPaths(const ProjectManager &project) const override;
  QStringList copiedPaths(const ProjectManager &project) const override;
};

// {id, name}: bodies of the CAD item id added to the project as the part name, its region
// with it; undoing removes the part, and meshes the source again if it was
class ExtractBodiesOperation : public Operation {
public:
  using Operation::Operation;
  QString kind() const override { return QStringLiteral("extractBodies"); }
  QString label() const override;
  QString tab() const override { return QStringLiteral("geometry"); }
  QString tool() const override { return QStringLiteral("surfaces"); }
  QStringList documentPaths(const ProjectManager &project) const override;
  QStringList copiedPaths(const ProjectManager &project) const override;
};

// {id, file, action (remove or combine), count}: bodies of the CAD part id removed from its
// STEP file, or combined into one; undoing brings back the file
class EditCadBodiesOperation : public Operation {
public:
  using Operation::Operation;
  QString kind() const override { return QStringLiteral("editCadBodies"); }
  QString label() const override;
  QString tab() const override { return QStringLiteral("geometry"); }
  QString tool() const override { return QStringLiteral("surfaces"); }
  QStringList documentPaths(const ProjectManager &) const override { return {QStringLiteral("cad")}; }
  QStringList copiedPaths(const ProjectManager &) const override { return {param(QStringLiteral("file"))}; }
};

// {id, file, axis, software}: a CAD part's STEP file turned so that its axis (the program's up,
// such as "+y") is +z, STORM's up; software is empty for a turn asked for by hand. Or {id,
// file, about, degrees}: turned by a quarter or half turn about x, y, or z
class TurnCadOperation : public Operation {
public:
  using Operation::Operation;
  QString kind() const override { return QStringLiteral("turnCad"); }
  QString label() const override;
  QString tab() const override { return QStringLiteral("geometry"); }
  QString tool() const override { return QStringLiteral("surfaces"); }
  QStringList documentPaths(const ProjectManager &) const override { return {QStringLiteral("cad")}; }
  QStringList copiedPaths(const ProjectManager &) const override { return {param(QStringLiteral("file"))}; }
};

// {id, action (create, rename, type, remove), name}
class StlPatchOperation : public Operation {
public:
  using Operation::Operation;
  QString kind() const override { return QStringLiteral("stlPatch"); }
  QString label() const override;
  QString tab() const override { return QStringLiteral("geometry"); }
  QString tool() const override { return QStringLiteral("surfaces"); }
  QStringList documentPaths(const ProjectManager &project) const override;
};

// ── Meshing: the chain "mesh" ──

class MeshOperation : public Operation {
public:
  using Operation::Operation;
  QString tab() const override { return QStringLiteral("mesh"); }
  QString chain() const override { return QStringLiteral("mesh"); }
  QStringList documentPaths(const ProjectManager &project) const override;
  QStringList copiedPaths(const ProjectManager &project) const override;
};

// Undone, the mesh is removed
class BlockMeshOperation : public MeshOperation {
public:
  using MeshOperation::MeshOperation;
  QString kind() const override { return QStringLiteral("blockMesh"); }
  QString label() const override;
  bool resetsChain() const override { return true; }
  bool afterRestore(ProjectManager &project, QString *error) const override;
};

// One snappyHexMesh run; undone, the block it started from is the mesh again
class SnappyOperation : public MeshOperation {
public:
  using MeshOperation::MeshOperation;
  QString kind() const override { return QStringLiteral("snappy"); }
  QString label() const override;
  bool resetsChain() const override { return true; }
  bool afterRestore(ProjectManager &project, QString *error) const override;
};

// {step}: one of the separate steps; undone, the step before it is the mesh again
class SnappyStepOperation : public MeshOperation {
public:
  using MeshOperation::MeshOperation;
  QString kind() const override { return QStringLiteral("snappyStep"); }
  QString label() const override;
  bool resetsChain() const override { return stepIndex() == 0; }
  bool supersedes(const Operation &earlier) const override;
  QStringList movedPaths(const ProjectManager &project) const override;
  bool afterRestore(ProjectManager &project, QString *error) const override;
  int stepIndex() const;
};

// The steps' copies are moved, not deleted, so they come back
class MergeStepsOperation : public MeshOperation {
public:
  using MeshOperation::MeshOperation;
  QString kind() const override { return QStringLiteral("mergeSteps"); }
  QString label() const override;
  QStringList documentPaths(const ProjectManager &) const override { return {}; }
  QStringList copiedPaths(const ProjectManager &) const override { return {}; }
  QStringList movedPaths(const ProjectManager &project) const override;
};

class CfMeshOperation : public MeshOperation {
public:
  using MeshOperation::MeshOperation;
  QString kind() const override { return QStringLiteral("cfMesh"); }
  QString label() const override;
  bool resetsChain() const override { return true; }
  bool afterRestore(ProjectManager &project, QString *error) const override;
};

// improveMeshQuality changes the mesh in place, so it alone is copied
class ImproveMeshOperation : public MeshOperation {
public:
  using MeshOperation::MeshOperation;
  QString kind() const override { return QStringLiteral("improveMesh"); }
  QString label() const override;
  QStringList documentPaths(const ProjectManager &) const override { return {}; }
  QStringList copiedPaths(const ProjectManager &project) const override;
  QStringList movedPaths(const ProjectManager &project) const override;
};

// renumberMesh changes the mesh in place, serial or decomposed, so both are copied; the
// cells are the same, so the steps' copies stay
class RenumberMeshOperation : public MeshOperation {
public:
  using MeshOperation::MeshOperation;
  QString kind() const override { return QStringLiteral("renumberMesh"); }
  QString label() const override;
  QStringList documentPaths(const ProjectManager &) const override { return {}; }
  QStringList copiedPaths(const ProjectManager &project) const override;
};

// {file, scale}: from a file outside the project, so Allrun cannot make it
class ImportMeshOperation : public MeshOperation {
public:
  using MeshOperation::MeshOperation;
  QString kind() const override { return QStringLiteral("importMesh"); }
  QString label() const override;
  bool resetsChain() const override { return true; }
  // A converter's file is outside the case; a blockMeshDict is in system/, recorded
  bool reproducible() const override { return param(QStringLiteral("format")) == QLatin1String("blockMesh"); }
  bool afterRestore(ProjectManager &project, QString *error) const override;
};

// Undone, the mesh is decomposed again
class ReconstructOperation : public MeshOperation {
public:
  using MeshOperation::MeshOperation;
  QString kind() const override { return QStringLiteral("reconstruct"); }
  QString label() const override;
  QStringList documentPaths(const ProjectManager &) const override { return {}; }
  QStringList copiedPaths(const ProjectManager &project) const override;
};

// The mesh, its steps, and processor* are moved, not deleted, so they come back
class DeleteMeshOperation : public MeshOperation {
public:
  using MeshOperation::MeshOperation;
  QString kind() const override { return QStringLiteral("deleteMesh"); }
  QString label() const override;
  bool resetsChain() const override { return true; }
  QStringList copiedPaths(const ProjectManager &) const override { return {}; }
  QStringList movedPaths(const ProjectManager &project) const override;
};

// {name, newName}: the boundary files are edited by STORM, which no command repeats
// {merges: [{region, into, patches}], regions}: createPatch on split regions' meshes, which
// it changes in place, so each region's mesh is copied; the merges are saved settings too
class MergePatchesOperation : public MeshOperation {
public:
  using MeshOperation::MeshOperation;
  QString kind() const override { return QStringLiteral("mergePatches"); }
  QString label() const override;
  QStringList documentPaths(const ProjectManager &) const override;
  QStringList copiedPaths(const ProjectManager &project) const override;
};

class RenameMeshPatchOperation : public MeshOperation {
public:
  using MeshOperation::MeshOperation;
  QString kind() const override { return QStringLiteral("renameMeshPatch"); }
  QString label() const override;
  bool reproducible() const override { return false; }
  QStringList documentPaths(const ProjectManager &) const override { return {}; }
  QStringList copiedPaths(const ProjectManager &project) const override;
  // The saved times' fields are renamed back, not copied: a run's results can be large
  bool afterRestore(ProjectManager &project, QString *error) const override;
};

// ── cfMesh's feature edges: the chain "featureEdges" ──

class FeatureEdgesOperation : public Operation {
public:
  using Operation::Operation;
  QString kind() const override { return QStringLiteral("featureEdges"); }
  QString label() const override;
  QString tab() const override { return QStringLiteral("mesh"); }
  QString chain() const override { return QStringLiteral("featureEdges"); }
  bool resetsChain() const override { return true; }
  QStringList copiedPaths(const ProjectManager &project) const override;
};

// ── The run: the chain "solve" (Phase 4 runs it) ──

// {files}: the case's dictionaries and fields the solver setup writes, relative to the
// case; undone, each is as it was, or gone if it was not there
class WriteCaseOperation : public Operation {
public:
  using Operation::Operation;
  QString kind() const override { return QStringLiteral("writeCase"); }
  QString label() const override;
  QString tab() const override { return QStringLiteral("run"); }
  QString tool() const override { return QStringLiteral("run"); }
  QStringList documentPaths(const ProjectManager &) const override { return {QStringLiteral("generatedFiles")}; }
  QStringList copiedPaths(const ProjectManager &project) const override;
};

// Undoing deletes the solution, its time directories, so it asks first
class SolveOperation : public Operation {
public:
  using Operation::Operation;
  QString kind() const override { return QStringLiteral("solve"); }
  QString label() const override;
  QString tab() const override { return QStringLiteral("run"); }
  QString chain() const override { return QStringLiteral("solve"); }
  bool resetsChain() const override { return true; }
  QString undoWarning() const override;
  bool afterRestore(ProjectManager &project, QString *error) const override;
};

#endif // !OPERATIONS_H
