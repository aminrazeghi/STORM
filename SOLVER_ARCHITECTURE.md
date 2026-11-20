# Solver configuration: current design and assessment

## Scope

This note describes the solver and configuration path in `src/cfdengine`, read alongside `CLAUDE.md`. Ryujin's documented project direction and current implementation are separate: the registry can describe many solver candidates, but only `simpleFoam` and `interFoam` are documented as complete workflows; multi-region cases have structure without their physics, and other solvers stop at “not implemented yet.” The primary target is OpenCFD/ESI OpenFOAM v2306/v2606. Foundation 12 has case-generation adapter coverage, but is not an interchangeable supported app installation because meshing still relies on ESI utilities. The app does not discover arbitrary solvers from an installation.

## Current strategy

The design separates a solver's identity, case shape, reusable physics, and file generation:

1. **`solvers.json` is the solver registry.** Each entry gives an ID/name, a fixed C++ `family`, algorithm, facets/tags for solver selection, executable commands by fork (`esi` and `foundation`), visibility/tier, and a blueprint or shared `blueprintRef` plus merge-patch overrides. The JSON is bundled into the app resources.
2. **Blueprints describe the case shape.** They declare fluid/solid regions and their modules, phase or other collections, interface conditions, initialization fields/tool, case layout, and extra run steps. `BlueprintInterpreter` applies a blueprint to `CaseSetup` and produces an `EffectiveCase`.
3. **Catalog JSON describes reusable options and case entities.** `catalog/modules.json` declares module fields, options and conditions; `fields.json` describes field files and boundary choices; other catalogs cover BC types/presets, materials, addons and numerics. Catalog data is validated against the matching `*.schema.json` and cross-checked (for example, module fields must exist).
4. **C++ modules write actual dictionaries.** An `IPhysicsModule` implementation contributes its physics entries; `ModuleFactory.cpp` maps known module IDs to those implementations. The generic field writer handles `0/` files from the field catalog.
5. **C++ families write solver-specific structures.** `SolverRegistry::createSolver()` maps the schema's closed family enum (`segregated`, `densityBased`, `multiRegion`, `solid`, `init`) to a family class. `SolverBase` handles shared files, modules, fields and pipeline; family overrides write algorithm blocks and family-specific behavior.
6. **Fork adapters handle distribution differences.** `IForkAdapter` owns fork/version naming, commands, algorithm names, and feature support. Solver entries currently require both `esi` and `foundation` executable declarations; a command can use `foamRun`/`foamMultiRun` where that fork exposes solver modules.
7. **Schemas and runtime checks are both used.** The bundled `solvers.json` is checked against `solvers.schema.json`; the registry then checks semantic relationships such as valid tags, known modules/fields/steps, and family/layout consistency. Catalog files receive schema validation and catalog cross-checks. The in-house `JsonSchema` validator implements the subset of JSON Schema used here, not the whole 2020-12 standard. `_todo` notes are intentionally ignored by schemas and collected for diagnostics.

## What this means for adding solvers

Adding another solver that fits an existing family and existing modules is mostly data work: add or reuse a blueprint, add a solver entry with its executable and tags, and ensure its fields, BCs, options and fork behavior are already represented. The registry and selection UI are built around those data entries.

Adding genuinely new physics is a mixed data/C++ change: catalog declarations alone do not write dictionaries. It generally needs a new `IPhysicsModule`, a factory registration, catalog/schema data, and tests. Adding a solver with a new algorithm or case structure may also need a new family implementation, registry factory branch, schema enum update, and possibly layout/interpreter support. Therefore the system is extensible, but it is not yet a drop-in, user-installable solver plugin system.

Several requested solver names already appear in the registry, including `simpleFoam`, `chtMultiRegionFoam`, `interFoam` and `multiphaseInterFoam`. Their presence means definitions exist, not that their generated cases and end-to-end workflows are implemented. This matches `CLAUDE.md`: `simpleFoam` and `interFoam` are complete on ESI v2606 and Foundation 12; multi-region solvers have structure but lack physics; other solvers are not implemented. Catalog TODOs also identify missing thermophysical options and multiphase per-phase/interphase models. Treat a registry definition as a candidate description, not a support claim.

## Feedback and recommendations

1. **Keep the capability registry as a long-term direction, not the next milestone.** `CLAUDE.md` explicitly puts the broader registry beyond the simpleFoam milestone. First preserve the working `simpleFoam` and `interFoam` workflows and close the documented simpleFoam acceptance gaps, especially end-to-end Cases A/B and checking field coverage against real mesh patches.
2. **Separate definition from support status.** Since the UI can browse registry entries that are not implemented, make implementation status clear to users (or keep unfinished entries hidden) and avoid presenting a solver as usable based only on its JSON definition. This aligns with the guide's rule not to claim a feature from a placeholder or menu item.
3. **Extend one complete workflow at a time on the primary target.** For each next solver, verify the ESI v2606 tutorial/case, generated dictionaries, actual utilities and a short run. Record the Foundation 12 result separately; its adapter tests do not mean the full app installation is supported there.
4. **Retain the data/C++ boundary.** Keep solver variants and supported combinations in `solvers.json` and catalogs. Keep C++ responsible for case generation and validation, and add a module/family/layout implementation only when a real solver requires behavior the current abstractions cannot express. This is consistent with the intended architecture's capability registry while avoiding premature generalization.
5. **Make validators protect the data boundary.** JSON Schema checks object shape and `SolverRegistry`/`Catalog` check cross-file semantics. Continue using both, add targeted tests for any new invariant, and keep the custom validator's supported JSON Schema subset explicit. Schema-valid data alone must not be treated as proof that OpenFOAM accepts the case.
6. **Defer external solver packs and custom solver plugins.** They are outside the stated scope until the simpleFoam workflow works, and the project constraints say no custom/generated solvers or requirement to compile OpenFOAM. For the current goal, adding built-in OpenFOAM solvers to the bundled registry is the appropriate path.

## Suggested onboarding path

For each next built-in solver: (1) finish the current documented simpleFoam acceptance work; (2) choose one solver and verify its ESI v2606 tutorial, command and required dictionaries; (3) classify it against an existing family and blueprint; (4) reuse or add catalog modules and field/BC data; (5) add C++ generation behavior only where required; (6) add a focused fixture and a real-installation test when available; (7) update `CLAUDE.md` current implementation/status only after the workflow is actually complete.
