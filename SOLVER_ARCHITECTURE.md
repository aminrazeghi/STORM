# Solver configuration: current design and assessment

## Scope

This note describes the solver and configuration path in `src/cfdengine`, read alongside `CLAUDE.md`. Ryujin's documented project direction and current implementation are separate: the registry can describe many solver candidates, but only `simpleFoam`, the transient incompressible solvers (`icoFoam`, `pisoFoam`, `pimpleFoam`), the single-region buoyant solvers (`buoyantSimpleFoam`, `buoyantPimpleFoam`), and the VoF solvers `interFoam` and `multiphaseInterFoam` are documented as complete workflows; multi-region cases have structure without their physics, and other solvers stop at “not implemented yet.” The primary target is OpenCFD/ESI OpenFOAM v2306/v2606. Foundation 12 has case-generation adapter coverage, but is not an interchangeable supported app installation because meshing still relies on ESI utilities. The app does not discover arbitrary solvers from an installation.

## Current strategy

The design separates a solver's identity, case shape, reusable physics, and file generation:

1. **`solvers.json` is the solver registry.** Each entry gives an ID/name, a fixed C++ `family`, algorithm, facets/tags for solver selection, executable commands by fork (`esi` and `foundation`), visibility/tier, a transient solver's `timeStep` (`fixed` or `adjustable`, adjustable when absent), and a blueprint or shared `blueprintRef` plus merge-patch overrides. The JSON is bundled into the app resources.
2. **Blueprints describe the case shape.** They declare fluid/solid regions and their modules, phase or other collections, interface conditions, initialization fields/tool, case layout, and extra run steps. `BlueprintInterpreter` applies a blueprint to `CaseSetup` and produces an `EffectiveCase`.
3. **Catalog JSON describes reusable options and case entities.** `catalog/modules.json` declares module fields, options and conditions; `fields.json` describes field files and boundary choices; other catalogs cover BC types/presets, materials, addons and numerics. Catalog data is validated against the matching `*.schema.json` and cross-checked (for example, module fields must exist).
4. **C++ modules write actual dictionaries.** An `IPhysicsModule` implementation contributes its physics entries; `ModuleFactory.cpp` maps known module IDs to those implementations. The generic field writer handles `0/` files from the field catalog.
5. **C++ families write solver-specific structures.** `SolverRegistry::createSolver()` maps the schema's closed family enum (`segregated`, `densityBased`, `multiRegion`, `solid`, `init`) to a family class. `SolverBase` handles shared files, modules, fields and pipeline; family overrides write algorithm blocks and family-specific behavior.
6. **Fork adapters handle distribution differences.** `IForkAdapter` owns fork/version naming, commands, algorithm names, and feature support. Solver entries currently require both `esi` and `foundation` executable declarations; a command can use `foamRun`/`foamMultiRun` where that fork exposes solver modules.
7. **Schemas and runtime checks are both used.** The bundled `solvers.json` is checked against `solvers.schema.json`; the registry then checks semantic relationships such as valid tags, known modules/fields/steps, and family/layout consistency. Catalog files receive schema validation and catalog cross-checks. The in-house `JsonSchema` validator implements the subset of JSON Schema used here, not the whole 2020-12 standard. `_todo` notes are intentionally ignored by schemas and collected for diagnostics.

## What this means for adding solvers

Adding another solver that fits an existing family and existing modules is mostly data work: add or reuse a blueprint, add a solver entry with its executable and tags, and ensure its fields, BCs, options and fork behavior are already represented. The registry and selection UI are built around those data entries.

Adding genuinely new physics is a mixed data/C++ change: catalog declarations alone do not write dictionaries. It generally needs a new `IPhysicsModule`, a factory registration, catalog/schema data, and tests. Adding a solver with a new algorithm or case structure may also need a new family implementation, registry factory branch, schema enum update, and possibly layout/interpreter support. Therefore the system is extensible, but it is not yet a drop-in, user-installable solver plugin system.

Several requested solver names already appear in the registry, including `simpleFoam`, `chtMultiRegionFoam`, `interFoam` and `multiphaseInterFoam`. Their presence means definitions exist, not that their generated cases and end-to-end workflows are implemented. This matches `CLAUDE.md`: `simpleFoam`, `icoFoam`, `pisoFoam`, `pimpleFoam`, `buoyantSimpleFoam`, `buoyantPimpleFoam`, `interFoam` and `multiphaseInterFoam` are complete on ESI v2606 and Foundation 12; multi-region solvers have structure but lack physics; other solvers are not implemented. Catalog TODOs also identify missing thermophysical options and multiphase per-phase/interphase models. Treat a registry definition as a candidate description, not a support claim.

## Transient incompressible solvers (icoFoam, pisoFoam, pimpleFoam)

These three fit the existing `segregated` family and `incompressibleSinglePhase` blueprint; nothing needed a new family. What differs between them is data:

- **Visibility:** none is hidden, so the wizard suggests all three for a transient, incompressible, single-phase flow.
- **icoFoam is laminar and Newtonian:** its entry overrides the blueprint's region to the `incompressibleFlow` module alone, and its initial fields to `U` and `p`. It therefore has no turbulence or viscosity model to offer; the material's ν remains.
  - ESI v2606's `icoFoam` reads `transportProperties`' `nu` and nothing else, so no `turbulenceProperties` and no `transportModel` are written.
  - Foundation 12 runs all three as `foamRun -solver incompressibleFluid`, which always reads `momentumTransport` (`MUST_READ` in `momentumTransportModel::readModelDict`) and `viscosityModel` (`viscosityModelNew.C`). The flow module writes them as `laminar` and `constant` when the region lacks the turbulence or rheology module. Whether to write them is a fork adapter feature, `incompressibleFlow:laminarDefaults`, which only Foundation's adapter answers.
- **Time step:** `timeStep` in `solvers.json` (`SolverDefinition::adjustableTimeStep`) decides both controlDict and the Run controls.
  - `icoFoam` and `pisoFoam` are `fixed`. Their v2606 sources never call `setDeltaT`, and the tutorials fix the step: v2606 `icoFoam/cavity` and `pisoFoam/*`, and 12's `incompressibleFluid/cavity` and `pitzDailyLES`. They get no `adjustTimeStep` or `maxCo`, `writeControl runTime`, and no Courant control in the Run tab.
  - `pimpleFoam` is `adjustable`, as `pitzDaily` has it in both forks.
  - Foundation's `incompressibleFluid` could adjust the step for all three; Ryujin keeps it fixed for icoFoam and pisoFoam so each solver behaves the same on both forks.
- **Algorithm blocks:**
  - On ESI, `PISO` holds `nCorrectors` and `nNonOrthogonalCorrectors` only. Its `pisoControl` is a `pimpleControl` reading `PISO`, with one outer corrector by default.
  - `PIMPLE` also gets `nOuterCorrectors 1`.
  - Foundation writes a `PIMPLE` block for all three.
- **Wall shear stress** is offered only with the turbulence module, because ESI's `wallShearStress` function object fails without a turbulence model object.
- **Validated:**
  - generated cases unit-tested on both forks;
  - `icoFoam` on its cavity, and `pisoFoam` and `pimpleFoam` on pitzDaily with k-ε, run for five steps on v2306, v2606 and Foundation 12 (`CaseSliceInstallTest`).
- **Not validated:**
  - LES with either solver;
  - Foundation 13 (not built on the test machine);
  - running them from the app's window rather than the tests.
- **Still not implemented:** non-Newtonian viscosity.

## Buoyant heat transfer in one fluid region (buoyantSimpleFoam, buoyantPimpleFoam)

Both fit the `segregated` family and the shared `thermoSinglePhase` blueprint (`compressibleFlow`, `energy`, `gravity`, `turbulence`, `rheology`). No new family was needed. The C++ added is the two modules' writers and a few generic rules the catalogs could not express.

- **Sources checked:**
  - ESI v2606's solver sources (`buoyantSimpleFoam`, `buoyantPimpleFoam` `createFields.H` and `pEqn.H`) and tutorials (`heatTransfer/buoyantSimpleFoam/buoyantCavity`, `comfortHotRoom`, `heatTransfer/buoyantPimpleFoam/hotRoom`);
  - Foundation 12's `fluid` module sources (`buoyancy.C`, `hydrostaticInitialisation.C`, `pressureReference.C`, `forGases.H`) and tutorials (`fluid/buoyantCavity`, `hotRoom`, `hotRoomBoussinesq`).
- **Commands:** ESI runs `buoyantSimpleFoam` and `buoyantPimpleFoam`. Foundation runs `foamRun -solver fluid` for both, steady by `ddtSchemes steadyState`. Its solution control reads `SIMPLE` when steady and the block exists, which the log confirms ("SIMPLE: Operating solver in SIMPLE mode").
- **Thermophysics (`CompressibleFlowModule`):**
  - The thermo type is `heRhoThermo`, `pureMixture`, `const`, `hConst`, `sensibleEnthalpy`. The density is the region's `equationOfState` option: `perfectGas` or `Boussinesq`, both built with `hConst` and `sensibleEnthalpy` in both forks.
  - The file is ESI's `thermophysicalProperties` or Foundation's `physicalProperties`.
  - The heat of formation is `Hf` on ESI (`hConstThermo.C` reads only that) and `hf` on Foundation (`ForkName::HeatOfFormationKey`).
  - Each value of the option lists the material properties it reads (`materialProperties`). The Physics panel shows only those, and `CatalogTest` checks that they match what the module writes.
- **Pressure:**
  - `p` is calculated everywhere (`p_buoyant`). `p_rgh` (`p_rgh_buoyant`) is absolute in both forks: ESI has no pRef, and Ryujin writes no `constant/pRef` for Foundation, whose `buoyancy.C` then takes 0.
  - So the outlet's `prghPressure` `p` and `prghTotalPressure` `p0` are absolute pressures, and the presets default to 100000 Pa (`inputDefaults`).
  - Both forks set `p_rgh` from `p` before the first step, so `p_rgh` starts from `p` (`initialFrom`) and is not offered as an initial value.
  - A closed domain's `pRefValue` defaults to p's initial value, because v2606's buoyantPimpleFoam sets p at the reference cell to it.
  - The gravity module replaces `p` with `p_buoyant`, and the compressibleFlow module replaces `p_rgh` with `p_rgh_buoyant`. Incompressible solvers keep their own fields.
- **Energy (`EnergyModule`):**
  - T is solved as `h` (`EffectiveRegion::equationOf`). fvSolution's solvers, residuals and relaxation, and the residuals function object, name `h` and `p_rgh`, never `T` or the computed `p`.
  - `alphat` takes `compressible::alphatWallFunction`, which both forks' tutorials use.
- **Algorithms:**
  - **Steady:** buoyantCavity's SIMPLE, the same in both forks: no `consistent` (ESI's buoyantSimpleFoam has no SIMPLEC), `momentumPredictor no`, and relaxation ρ 1, p_rgh 0.7, U and h 0.3, turbulence 0.7. The family's factors became defaults, so a module's own factors stay.
  - **Transient:** hotRoom's PIMPLE with a momentum predictor, a `"rho.*"` solver, Final solvers, and `timeStep: adjustable`, since buoyantPimpleFoam reads `adjustTimeStep`.
- **Validation before writing:**
  - Each property the density reads must be present, and above 0 except the heat of formation.
  - A material whose ρ0 is over ten times its perfect-gas density, such as water, is refused as a perfect gas.
  - A Boussinesq β ΔT above 0.1 is a warning, and so is zero gravity.
  - The interpreter refuses `positive` fields (T, and the absolute p and p_rgh) at or below 0, both inside the domain and in their conditions' values.
  - `rhoSimpleFoam`, `rhoPimpleFoam` and `rhoCentralFoam` (no gravity) and compressible VoF still stop at "not implemented yet".
- **Validated:**
  - Unit tests cover both forks' files, steady and transient, Boussinesq, the refusals, the pressure conditions and presets, the initial conditions, and the panels' views.
  - `CaseSliceInstallTest.BuoyantSolversRun*` ran on v2306, v2606 and Foundation 12. buoyantSimpleFoam ran on buoyantCavity's mesh (k-ω SST, laminar, and Boussinesq water; five iterations). buoyantPimpleFoam ran on hotRoom's mesh (k-ε, and laminar Boussinesq water; to t = 4 s).
  - The v2606 and Foundation 12 solutions were read back: pressure about 1e5 Pa with a hydrostatic variation, and temperatures between the wall temperatures.
- **Not validated:**
  - LES;
  - the wall heat-flux and heat-transfer-coefficient monitors;
  - running from the app's window;
  - Foundation 13 and versions other than v2306, v2606 and 12;
  - convergence of the short runs.
- **Not implemented:**
  - heat-flux or external-temperature walls (T takes a fixed value, zero gradient or fixed gradient);
  - radiation;
  - non-Newtonian viscosity;
  - temperature-dependent (Sutherland, JANAF) properties.

## Volume of fluid (interFoam, multiphaseInterFoam)

Both use the `segregated` family and the shared `vof` blueprint. multiphaseInterFoam's entry only overrides the phases collection: no upper limit, every phase gets a fraction field (`fieldsFor: all`), and that field is `alpha_multiphase`. The `vof` module chooses the layout from what the region has: if every phase has a fraction field, it writes the N-phase layout. Nothing branches on the solver's id.

- **Sources checked:**
  - ESI v2606: `multiphaseInterFoam/multiphaseMixture` (it reads `phases`, `sigmas` and `solverDict("alpha")`'s `nAlphaSubCycles` and `cAlpha`; `alphas` is NO_READ; a pair without a sigma is fatal) and `topoSet/cellSources/surfaceToCell`;
  - Foundation 12: `incompressibleMultiphaseVoF` (`alphaPredictor.C`, `incompressibleMultiphaseVoFMixture.C`) and `sets/cellSources/surfaceToCell`;
  - tutorials: v2606 `multiphase/interFoam/laminar/damBreak` and `multiphaseInterFoam/laminar/damBreak4phase`, and 12's `incompressibleVoF/damBreakLaminar` and `incompressibleMultiphaseVoF/damBreak4phaseLaminar`.
- **Phase order:**
  - The collection's order is the solver's, and the Phases panel can change it (`PhysicsSetup.moveItem`). Settings are stored by phase name, so they follow a moved phase.
  - interFoam solves `alpha.<first phase>`; the second phase is its complement and has no field. The panel says which phase is solved and which is the complement.
  - multiphaseInterFoam solves every phase's fraction.
- **Files:**
  - **Two phases:** as before.
  - **N phases, ESI:** `transportProperties` holds `phases` as a list of named transport dictionaries, plus `sigmas`.
  - **N phases, Foundation:** `phaseProperties` holds `phases` and `sigmas`, and each phase has its own `physicalProperties.<phase>`.
  - **N phases, both forks:**
    - `"alpha.*"` controls (`nAlphaSubCycles 4`, `cAlpha 1`, no linear solver);
    - `div(phi,alpha) Gauss vanLeer` and `div(phirb,alpha) Gauss linear`;
    - `nCorrectors 2`;
    - one sigma for each pair, in the phases' order.
  - The walls of a multiphase fraction take zeroGradient only. Its contact angle condition is `alphaContactAngle` with every pair, not interFoam's `constantAlphaContactAngle`, which isn't offered.
- **Initialization:**
  - setFields with box, sphere, cylinder, or the inside or outside of a closed STL.
  - Both forks' `surfaceToCell` require `file`, `outsidePoints`, `includeCut`, `includeInside`, `includeOutside`, `nearDistance` and `curvature`. "Outside" means the cells reached from the outside point without crossing the surface.
  - The STL stays in the project's `geometry/`, so Export for HPC keeps it, but it isn't meshed. Writing the case copies it to `constant/triSurface/selectors/<name>.stl`, apart from meshing's renamed copies, and the dictionary reads it by `$FOAM_CASE`.
  - Cells the surface cuts keep their starting value (`includeCut false`).
  - setFields (and potentialFoam) rewrite `0/`, so such a case keeps the fields as written in `0.orig/`, and each run, and the exported Allrun, starts by replacing `0/` with a copy of it (`restoreInitialFields`). Rerunning, or running the export on a finer mesh, then starts from fields that fit.
  - A surface selector may move and scale its STL (`translate`, `scale`, about the middle of the file's bounding box). The case then reads a moved copy of its own, `<name>_moved_<hash>.stl` (`Selector::surfaceCopyName`, `placedStl`), and the outside point is checked against the surface where it is.
  - In the 3D view (`qml/RegionGizmo.qml`, `VtkViewport::setRegionMarkers`): while Initial Conditions shows, each region is drawn see-through with the mesh faded (`setMeshFaded`), and the chosen one has arrows (`Selector::handles`): a box's sides and three moving arrows, a sphere's radius, a cylinder's two ends and radius, an STL's scale and its outside point. A drag moves the arrow's value along its direction (`Selector::dragged`), landing on a round step about a hundredth of the mesh's diagonal, and is saved as it goes. A new shape starts inside the mesh.
- **Validation before writing:**
  - Fields carry `min` and `max` (a fraction from 0 to 1) and, for multiphase, `sumsToOne`. They are checked inside the domain, in each condition's values, and in each setFields region; a region keeps a fraction's starting value where it doesn't set it.
  - Inflow fractions must also sum to 1. A backflow value defaults to the starting value, so a tank filled with air needs nothing more.
  - Each pair's sigma must be a number of at least 0.
  - Selectors must enclose something: a box's min below its max, a radius above 0, a cylinder with length, and an STL name OpenFOAM can read.
  - A surface's STL must exist in `geometry/` and be closed, and its outside point must be outside it; otherwise inside and outside swap silently. `InitializationSurfaces` checks this in the panels and before writing.
- **Validated:**
  - Unit tests cover phase order and the solved fraction, multiphase files per fork, setFields in the pipeline, invalid fractions and selectors, and the surface selector's dictionary, checks and copy.
  - `CaseSliceInstallTest.VoFSolversRun*` ran on v2306, v2606 and Foundation 12 (laminar, short runs):
    - interFoam on damBreak, with water set by a box, a sphere, a cylinder, the inside of a closed STL, and the same STL at half its size moved into the air (its own moved copy). Both forks start with the same water fraction (0.233893), and v2606's setFields log shows each selection's cell count (the moved half-size tank 35 cells, the full one 100).
    - multiphaseInterFoam on damBreak4phase, with four phases. Both forks report phase sums of exactly 1 at the start.
- **Not validated:**
  - RANS and LES with multiphaseInterFoam (laminar only was run);
  - non-Newtonian phases ("not implemented yet");
  - contact angles;
  - an STL selector for a topoSet zone;
  - Foundation 13;
  - running from the app's window. The view's regions and arrows were tried on Xvfb with a cfMesh pipe (a box, a cylinder, and an STL: resizing, moving, and scaling, each saved), not the sphere's arrows.
- **Known gap:** changing an STL's contents under the same name doesn't mark setFields as stale. Its step is hashed from the dictionaries, which don't change.

## Feedback and recommendations

1. **Keep the capability registry as a long-term direction, not the next milestone.** `CLAUDE.md` explicitly puts the broader registry beyond the simpleFoam milestone. First preserve the working `simpleFoam` and `interFoam` workflows and close the documented simpleFoam acceptance gaps, especially end-to-end Cases A/B and checking field coverage against real mesh patches.
2. **Separate definition from support status.** Since the UI can browse registry entries that are not implemented, make implementation status clear to users (or keep unfinished entries hidden) and avoid presenting a solver as usable based only on its JSON definition. This aligns with the guide's rule not to claim a feature from a placeholder or menu item.
3. **Extend one complete workflow at a time on the primary target.** For each next solver, verify the ESI v2606 tutorial/case, generated dictionaries, actual utilities and a short run. Record the Foundation 12 result separately; its adapter tests do not mean the full app installation is supported there.
4. **Retain the data/C++ boundary.** Keep solver variants and supported combinations in `solvers.json` and catalogs. Keep C++ responsible for case generation and validation, and add a module/family/layout implementation only when a real solver requires behavior the current abstractions cannot express. This is consistent with the intended architecture's capability registry while avoiding premature generalization.
5. **Make validators protect the data boundary.** JSON Schema checks object shape and `SolverRegistry`/`Catalog` check cross-file semantics. Continue using both, add targeted tests for any new invariant, and keep the custom validator's supported JSON Schema subset explicit. Schema-valid data alone must not be treated as proof that OpenFOAM accepts the case.
6. **Defer external solver packs and custom solver plugins.** They are outside the stated scope until the simpleFoam workflow works, and the project constraints say no custom/generated solvers or requirement to compile OpenFOAM. For the current goal, adding built-in OpenFOAM solvers to the bundled registry is the appropriate path.

## Suggested onboarding path

For each next built-in solver: (1) finish the current documented simpleFoam acceptance work; (2) choose one solver and verify its ESI v2606 tutorial, command and required dictionaries; (3) classify it against an existing family and blueprint; (4) reuse or add catalog modules and field/BC data; (5) add C++ generation behavior only where required; (6) add a focused fixture and a real-installation test when available; (7) update `CLAUDE.md` current implementation/status only after the workflow is actually complete.
