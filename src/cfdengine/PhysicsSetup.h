#ifndef PHYSICSSETUP_H
#define PHYSICSSETUP_H

#include "solvers/EffectiveCase.h"
#include "solvers/ForkAdapter.h"
#include "solvers/SolverRegistry.h"

#include <QObject>
#include <QVariantList>
#include <QVariantMap>

#include <memory>

class ProjectManager;

/**
 * PhysicsSetup — the Physics tab's view of the solver registry and the project's
 * physics (its CaseSetup): the facets to choose from, the solvers they leave, the
 * chosen solver and what it needs, and the case's scopes and values as the chosen
 * solver sees them. Edits apply to the project at once and save it.
 *
 * Values are read and written by scope path (solvers/scope/ScopePath.h). A value the
 * chosen solver has no place for is dormant: kept, hidden, and used again under a
 * solver that has one. regionValues and setRegionValue are the first region's module
 * settings as "<module>.<setting>", which the current panels use.
 */
// TODO: the panels that use the scope facade (a scope bar, boundary conditions by patch
// with presets, phases and materials, initialization items) are not built yet; the
// current Physics panels use regionValues and setRegionValue.
class PhysicsSetup : public QObject {
  Q_OBJECT
  // The facets that narrow the solvers, in order: {id, label, multi, values}
  Q_PROPERTY(QVariantList facets READ facets CONSTANT)
  // Every solver of solvers.json: {id, displayName, family, algorithm, tags, hidden, role, tier}
  Q_PROPERTY(QVariantList solvers READ solvers CONSTANT)
  Q_PROPERTY(QStringList registryErrors READ registryErrors CONSTANT)
  Q_PROPERTY(QString solver READ solver NOTIFY solverChanged)
  Q_PROPERTY(bool hasSolver READ hasSolver NOTIFY solverChanged)
  // The chosen solver: its definition, modules, fields, run steps, the models it allows,
  // and "unfinished": what of its case STORM cannot generate yet. Empty with none.
  Q_PROPERTY(QVariantMap solverInfo READ solverInfo NOTIFY solverChanged)
  // The first region's module settings as the solver uses them, "<module>.<setting>"
  Q_PROPERTY(QVariantMap regionValues READ regionValues NOTIFY regionChanged)
  // The case's regions as {name, type}, and the one the panels show (several in a conjugate
  // heat transfer case, from the split mesh)
  Q_PROPERTY(QVariantList regions READ regions NOTIFY regionChanged)
  Q_PROPERTY(QString currentRegion READ currentRegion WRITE setCurrentRegion NOTIFY regionChanged)
  // The OpenFOAM the case is set up for, "OpenFOAM v2606": what it offers decides which
  // monitors can be added
  Q_PROPERTY(QString openFoamRelease READ openFoamRelease NOTIFY regionChanged)

public:
  explicit PhysicsSetup(ProjectManager *project, QObject *parent = nullptr);

  QVariantList facets() const;
  QVariantList solvers() const;
  QStringList registryErrors() const { return m_registry.errors(); }
  QString solver() const;
  bool hasSolver() const;
  QVariantMap solverInfo() const;
  QVariantMap regionValues() const;
  QString openFoamRelease() const { return m_adapter->releaseName(); }
  // The installation the case runs with, from its etc/bashrc (read, not sourced); one
  // that does not say keeps the newest ESI release's names and features
  void setInstallation(const QString &path);
  const IForkAdapter &adapter() const { return *m_adapter; }
  const Catalog &catalog() const { return m_registry.catalog(); }
  // What the chosen solver makes of the project now
  EffectiveCase effective() const;

  Q_INVOKABLE QStringList availableTagValues(const QString &facet, const QVariantMap &selectedTags) const;
  Q_INVOKABLE QVariantMap resolveSolver(const QVariantMap &selectedTags) const;
  Q_INVOKABLE QStringList matchingSolvers(const QVariantMap &selectedTags) const;
  // A main solver of the registry, or "" for none. Settings it cannot take stay, dormant.
  Q_INVOKABLE bool setSolver(const QString &id);
  Q_INVOKABLE void setRegionValue(const QString &key, const QVariant &value);
  // The conditions a field can take on the first region's patches, any role
  Q_INVOKABLE QStringList bcTypes(const QString &field) const;

  // ── The case by scope (for the panels to come) ──
  // Every scope of the case as the solver sees it: {path, kind (region, patch, item,
  // interface), name, type or role}
  Q_INVOKABLE QVariantList scopes() const;
  // The fields of a region, "regions/<name>"
  Q_INVOKABLE QStringList fields(const QString &regionPath) const;
  // The conditions a patch, "regions/<r>/patches/<p>", allows for a field
  Q_INVOKABLE QStringList allowedBcs(const QString &patchPath, const QString &field) const;
  // A value as the solver uses it: set, or its default; invalid for a path it has no place for
  Q_INVOKABLE QVariant value(const QString &path) const;
  Q_INVOKABLE bool setValue(const QString &path, const QVariant &value);
  // setValue for QML: the value as JSON text, "" to remove it. A QVariant made from a
  // script's array or object loses its items on the way, so lists, vectors, and
  // selectors come this way.
  Q_INVOKABLE bool setValueJson(const QString &path, const QString &json);
  Q_INVOKABLE bool isDormant(const QString &path) const;
  Q_INVOKABLE QStringList dormantPaths() const;
  // Sets a patch, "regions/<r>/patches/<p>", from a preset of bcPresets.json
  Q_INVOKABLE bool applyPreset(const QString &patchPath, const QString &preset, const QVariantMap &inputs = {});
  // applyPreset with its inputs as JSON text, for QML (see setValueJson)
  Q_INVOKABLE bool applyPresetJson(const QString &patchPath, const QString &preset, const QString &inputs);
  // Adds or removes an item of a collection, "regions/<r>/<collection>"
  Q_INVOKABLE bool addItem(const QString &collectionPath, const QString &name);
  Q_INVOKABLE bool removeItem(const QString &collectionPath, const QString &name);
  // Moves an item to a place in its collection: the phases' order is the solver's, and
  // interFoam solves the first one's fraction
  Q_INVOKABLE bool moveItem(const QString &collectionPath, const QString &name, int index);
  // The STLs of the project's geometry/ a surface selector can name, by name
  Q_INVOKABLE QStringList selectorSurfaces() const;
  // Copies an STL into the project's geometry/ for selectors only (it is not meshed) under
  // a name OpenFOAM reads; returns that name, or empty if it could not
  Q_INVOKABLE QString importSelectorSurface(const QString &path);
  // {severity: "error"|"warning"|"info", message, target}
  Q_INVOKABLE QVariantList issues() const;
  // The issues whose target starts with this path, such as "case/time" (Run's controls) or
  // "regions/fluid/numerics" (Numerics), which no region view lists
  Q_INVOKABLE QVariantList issuesUnder(const QString &prefix) const;
  // What the viewport draws of a selector, given as JSON text: the selector's own keys,
  // and for a surface the STL's file (stl), the middle of its bounding box (stlCentre);
  // and the arrows that move and resize it (Selector::handles), handles: [{origin,
  // direction, role}]. Empty for a selector it cannot draw.
  Q_INVOKABLE QVariantMap selectorScene(const QString &selectorJson) const;
  // The selector, as JSON text, after its handle moved distance, landing on multiples of
  // step (Selector::dragged)
  Q_INVOKABLE QString dragSelector(const QString &selectorJson, int handle, double distance, double step = 0) const;

  // ── Views for the setup panels (PhysicsSetupViews.cpp) ──
  // A region as the solver sees it, "" for the first: its module options, material,
  // fields with their internal values, patches with each field's condition and its
  // parameters, presets, collections (phases), addons (monitors, Pa output) with their
  // instances, initialization items, operating conditions, and issues. Every value
  // comes with its catalog description and its scope path, for setValue.
  Q_INVOKABLE QVariantMap regionView(const QString &region = {}) const;
  // Volume of fluid: each phase fraction's colours in results, {"alpha.water": [low, high]}
  // (#rrggbb): its own phase's at 1, at 0 the phase that is the rest (interFoam's second,
  // multiphaseInterFoam's last); a phase's is its material's colour, or one of a palette
  Q_INVOKABLE QVariantMap phaseColours() const;
  // The phases in order, each {name, fraction (alpha.<phase>), solved (whether the solver
  // has that field), colour}: what Postprocessing's Phases colouring and interfaces draw
  Q_INVOKABLE QVariantList phaseList() const;
  QVariantList regions() const;
  QString currentRegion() const;
  void setCurrentRegion(const QString &region);
  // The regions of a split mesh (MeshWorkflow::meshRegionPatches) as the case's: each with its
  // patches, a role from stlTypes (an STL patch's type, by name) or the mesh's patch type, and
  // a starter material of its kind; the interfaces (<a>_to_<b>) are found by the interpreter
  void syncRegions(const QVariantList &regions, const QVariantMap &stlTypes);
  // The numerics the solver generates for a region, with the choices numerics.json
  // offers: schemes, linear solvers, the algorithm's controls, residuals, relaxation,
  // every entry (advanced), and overrides that do not apply (dormant)
  Q_INVOKABLE QVariantMap numerics(const QString &region = {}) const;
  // Sets a linear solver to a preset of numerics.json (solver, smoother, preconditioner)
  Q_INVOKABLE bool setLinearSolver(const QString &region, const QString &key, const QString &preset);
  // The user's and the catalog's materials of a kind: {name, user, properties}
  Q_INVOKABLE QVariantList materials(const QString &kind) const;
  // A property of the material of a region or item ("regions/<r>" or its item path);
  // a starter material is copied into one of the user's first
  Q_INVOKABLE bool setMaterialProperty(const QString &ownerPath, const QString &key, double value);
  // The case's run controls for this solver: {key, label, unit, type, path, value}
  Q_INVOKABLE QVariantList runControls() const;
  // The project's write settings (WriteSettings), for ParameterField, written by
  // setValueJson; with defaults true, every one at its default, for a new project
  Q_INVOKABLE QVariantList writeSettings(bool defaults = false) const;
  // A field's or term's name with Greek letters, for display: epsilon → ε (FieldSymbols.h)
  Q_INVOKABLE QString symbol(const QString &name) const;

  // The first region's patches, from the mesh; each new one takes its role from its
  // type ("inlet", "outlet", "wall", "symmetry", "empty"; "patch" has none). Values of
  // patches that went stay, dormant.
  void syncPatches(const QStringList &names, const QVariantMap &types);
  // A mesh patch renamed (MeshWorkflow::meshPatchRenamed; region empty for a mesh of one
  // region): its role and conditions are copied to the new name, replacing any there, and
  // monitors naming it name the new one. The old name's stay, dormant, for an undo.
  void followPatchRename(const QString &region, const QString &from, const QString &to);

private:
  // A region named, the current one, else the first
  QString regionOrCurrent(const QString &name) const;
  QString m_currentRegion;

signals:
  void solverChanged();
  void regionChanged();

private:
  std::unique_ptr<ISolver> createSolver() const;
  // A facet's tags the solver supports here: its own, and its ◐ ones the installation has
  QStringList supportedTags(const SolverDefinition &definition, const QString &facet) const;
  QStringList allowedModels(const SolverDefinition &definition, const QString &module) const;
  // Why an addon cannot be added to a region, or empty
  QString addonReason(const QString &addonId, const EffectiveRegion &region) const;
  void store(const CaseSetup &setup, bool solverInfoChanged);

  ProjectManager *m_project;
  SolverRegistry m_registry;
  // The installation's names and features (setInstallation); the newest ESI release's
  // until it is known
  std::unique_ptr<IForkAdapter> m_adapter;
};

#endif // !PHYSICSSETUP_H
