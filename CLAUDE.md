# Ryujin — Claude Code Guide

## What this project is

Ryujin (previously known as STORM) is a desktop GUI for configuring, running, monitoring, and visualizing OpenFOAM CFD simulations.

The name comes from Ryūjin, the Japanese dragon god symbolizing the power of the ocean. The GitHub repository and local checkout are still named `STORM`.

This file separates three things, so keep them separate when you update it:

- **[Current implementation](#current-implementation)** and **[Status](#status)**: what the code does today, checked against the source.
- **[Product direction](#product-direction)**, **[Intended architecture](#intended-architecture)**, and **[Intended case-management architecture](#intended-case-management-architecture)**: where Ryujin is going. Most of this does not exist yet.
- **[Development plan](#development-plan)**: the phases, acceptance criteria, [testing strategy](#testing-strategy), [constraints](#engineering-constraints), and what is [out of scope](#out-of-scope-until-the-simplefoam-workflow-works). **Everything in it is planned.**
- **[Development rules](#development-rules)**: how to work in this repository.

**Today Ryujin is an application shell, not a working CFD workflow.** It can create a project with an OpenFOAM case, open and save project files, import STL geometry into the project and view it, preview and generate a rectangular `blockMesh` mesh sized around an STL with named patches, import a Fluent mesh, run `checkMesh`, and display the mesh. Releases ship their own OpenFOAM. It can mesh around an STL with `snappyHexMesh`, in one run or step by step, on several MPI processes, and with cfMesh (`cartesianMesh`, `tetMesh`, or `pMesh`, serial, with its refinement, boundary layers, and patch renaming) when the OpenFOAM in use ships it; the Meshing tab's method chooses between the two. It sets up a solver's case in the Physics, Boundary Conditions, Numerics, and Run tabs, writes it, runs it with live residuals, and shows the results in its view (fields on the patches, contours, a slice, streamlines) or opens them in ParaView; simpleFoam and interFoam cases are complete, other solvers stop at "not implemented yet".

## Tech stack

| Layer | Technology |
|---|---|
| Frontend | Qt 6.8+ QML (QtQuick, Material theme); `qt_standard_project_setup(REQUIRES 6.8)` |
| Backend | C++17 |
| 3D rendering | VTK 9.3+ `QQuickVTKItem` (VTK's `GUISupportQtQuick` module) |
| Processes | `QProcess`, through `ShellRunner` |
| Build | CMake 3.16+ (CMake 3.21+ to use presets) |
| Tests | GoogleTest 1.14 (via `FetchContent`) and CTest |
| Templating | inja (git submodule in `third-party/inja`); used by `DictRenderer` |
| CAD import | OpenCASCADE (optional, `cmake/Occt.cmake`): STEP to STL; OBJ needs nothing |
| Fluid domains | fluidx's STL backend: a copy in `third-party/fluidx`, with nlohmann/json, Eigen, and PMP as submodules, built by `cmake/Fluidx.cmake` |
| App settings | `~/.config/Ryujin/config.json` (`ConfigManager`) |
| Project metadata | `.foam` JSON file (`ProjectManager`), separate from the OpenFOAM case directory |

## Building and testing

```bash
git submodule update --init   # inja is required to configure; fluidx's three dependencies too, unless it is turned off

cmake --preset localvtk
cmake --build --preset localvtk
ctest --preset localvtk
./build/localvtk/appRyujin
```

| File | In git | Presets |
|---|---|---|
| `CMakePresets.json` | yes | `debug`, `release`; no machine-specific paths or generator |
| `CMakeUserPresets.json` | no (ignored) | `localvtk`: inherits `debug`, Unix Makefiles, `CMAKE_PREFIX_PATH=~/.local` |

- Each preset builds into `build/<preset>`. Keep machine-specific paths in `CMakeUserPresets.json` only.
- Without `localvtk`, use `cmake --preset debug -DCMAKE_PREFIX_PATH=<prefix>`.
- `compile_commands.json` is an ignored symlink to `build/localvtk/compile_commands.json`.
- Configuring also configures `tests/`, and the first configure downloads GoogleTest, so it needs network access.
- `scripts/setup_dependencies.sh` builds VTK 9.4 into `~/.local`.
- `-DRYUJIN_BUILD_TESTS=OFF` skips the tests and the GoogleTest download; the packaging scripts use it.
- fluidx (Geometry's Fluid Domain) is built from `third-party/fluidx` by default: a copy of the library part of the user's project at `~/coding/cpp/experimentingWithsealingHoles`, which has no remote yet (`third-party/fluidx/RYUJIN.md` says what was copied and from which commit; change fluidx there and copy again). Its dependencies `nlohmann_json`, `eigen`, and `pmp-library` are Ryujin submodules under `third-party/fluidx/third_party/`, at the versions fluidx pins. Only its mesh backend and PMP are compiled, not OpenCASCADE. `-DRYUJIN_FLUIDX_DIR=<checkout>` builds another checkout of the same layout, such as fluidx's own repository, and an empty value builds without it: the section then says this build cannot extract fluid domains, and the fluid tests check only that. `localvtk` names the copy.

## Repository layout

```
qml/            QML UI (QML module "Ryujin"); sources listed in qml/CMakeLists.txt
src/            C++ backend; each directory's CMakeLists.txt lists its own sources (Application and main in the root CMakeLists.txt)
src/cfdengine/  FoamEnvironment, FoamJobRunner, CaseModel, DictRenderer, CaseWriter, CheckMeshReport, SurfaceCheckReport, StlFile, VtmReader, FluidDomain, MeshWorkflow
src/cfdengine/history/  Operations, snapshots, the undo history, and Export for HPC
src/cfdengine/solvers/  Fork adapters, solver registry (solvers.json with blueprints), interpreter, layouts, step pipeline, families, physics modules (modules/), catalogs (catalog/), and the scope tree and value store (scope/)
tests/          One *Test.cpp per class, plus FakeFoamInstall.h, compiled against the src/ classes directly
third-party/    inja submodule; fluidx (a copy) with its dependencies as submodules
icons/          Assets bundled through qt_add_qml_module; icons/icons/ is the Ryujin icon (compact icon and full emblem SVGs, PNG sizes, .ico, and ryujin_logo.py that drew them), copied to linux_build/Ryujin.png and packaging/windows/ryujin.ico
scripts/        Dependency script
cmake/          Fluidx.cmake: builds fluidx from RYUJIN_FLUIDX_DIR (default third-party/fluidx)
packaging/      Linux and Windows packages that ship OpenFOAM; see Packaging below
.github/        Workflow that builds packages and publishes a release on a tag
linux_build/    .desktop file and icon
research.md     Early notes, partly stale (still describes the old third-party VTK bridge)
```

`vtk_architecture.md` is ignored by git and exists only locally. It discusses viewport threading issues; read it if present before reworking `VtkViewport`.

New `.cpp`, `.h`, or `.qml` files must be added to the matching `CMakeLists.txt`: a source file to the `CMakeLists.txt` of its own directory under `src/`. Each appends to variables it passes up with `PARENT_SCOPE`:

- `RYUJIN_CORE_SOURCES`: Qt Core only, compiled by both the app and `tests/`, so a new class there needs no entry in `tests/CMakeLists.txt`.
- `RYUJIN_GUI_SOURCES`: VTK and Qt Quick, the app only (`src/CMakeLists.txt`).
- `APP_SOURCES`: both, for `qt_add_qml_module`.
- `RYUJIN_SOLVER_DATA` and `RYUJIN_SOLVER_DATA_BASE`: `solvers.json` and the catalogs, bundled under `:/ryujin/solvers` by the app and the tests.

A new subdirectory needs its own `CMakeLists.txt` and an `add_subdirectory` in its parent's.

## Current implementation

### C++ to QML boundary

Types are registered in `Application::registerQmlTypes()` (`src/Application.cpp`):

| QML name | C++ class | Import | Notes |
|---|---|---|---|
| `ConfigManager` | `ConfigManager` | `AppConfig` | Singleton |
| `ProjectManager` | `ProjectManager` | `AppConfig` | Singleton instance |
| `AppProject` | `CurrentProject` | `AppConfig` | Legacy; no QML uses it |
| `ShellRunner` | `ShellRunner` | `ShellRunner` | Singleton, created lazily by the QML engine |
| `FoamJobRunner` | `FoamJobRunner` | `FoamJobRunner` | Singleton; wired to `ConfigManager` and `ShellRunner` in `Application.cpp` |
| `MeshWorkflow` | `MeshWorkflow` | `MeshWorkflow` | Singleton; STL bounds to checked mesh |
| `PhysicsSetup` | `PhysicsSetup` | `PhysicsSetup` | Singleton; the solver registry and the project's physics |
| `Simulation` | `SimulationRunner` | `Simulation` | Singleton; writes and runs the solver's case, parses its residuals |
| `Results` | `ResultsView` | `Results` | Singleton; the saved times, Open in ParaView |
| `ResidualPlot` | `ResidualPlot` | `Ryujin 1.0` | `QML_ELEMENT`; a run's residuals, painted |
| `History` | `History` | `History` | Singleton, made with `MeshWorkflow`; the undo history and Export for HPC |
| `SystemMemory` | `SystemMemory` | `SystemMemory` | Singleton; the status line's memory |
| `ReadSTL` | `ReadSTL` | `ReadSTL` | Singleton; `read(viewport, filename)`, converting OBJ and STEP first |
| `VtkViewport` | `VtkViewport` | `Ryujin 1.0` | `QML_ELEMENT`; no manual registration |

`ProjectViewItemModel` is a context property in `Application::setupQmlEngine()`. No QML uses it. `Logger` is C++ only.

### Command line (`src/CommandLine.h/cpp`, `src/main.cpp`)

`CommandLine::parse` reads `--help`/`-h` or `--version`/`-v`, each alone, or any of `--new <folder>` (`-n`), `--open <file>` (`-o`, or the file alone), and, only with `--new` as a project's process counts are set when it is created, `--processors <n>` (`-p`, both counts), `--mesh-processors <n>`, and `--solver-processors <n>` (whole numbers from 1; a particular one wins over `-p`), each once, in any order, and `--name=value` for each long name: `ryujin --new ~/Ryujin-Projects/wing -p 8 wing.stl`. `windowProblem` says what the window could not do: a file that is missing, unreadable, or not STL, OBJ, or (where this build reads it) STEP (`geometryFileProblem`), and a folder `newProject` would refuse (`ProjectManager::newProjectProblem`, the same checks: a valid name, an existing parent, a folder not there yet, a path OpenFOAM can read); `projectPath` splits the folder, relative to where Ryujin started, into its parent and name.

With `RYUJIN_CLI` set to `1` or `true` (any case), `main` parses the arguments in a `QCoreApplication`, before any window or display: help and version print to stdout and exit 0; no argument prints the help to stderr, and a mistake in the arguments, or anything `windowProblem` finds, is printed; these exit 2. Otherwise the window starts. Without `RYUJIN_CLI` the window always starts, and `Application` takes `--new` and a file the same way, after Qt has removed its own options, leaving other arguments alone. They reach QML as the context properties `startupProject` (`{parent, name, meshProcessors, solverProcessors}`, or empty), `startupGeometry` (absolute), and `startupError`. `Main.qml` shows the error and does nothing else; or creates the project (with those counts, 1 where not given, and default write settings); or, with a file alone, opens New Project named after it (characters a project name cannot have become `_`), with a note on the welcome screen (`qml/PendingImportNote.qml`, whose ✕ drops it) that it goes into the next project created or opened. The file is imported into that project as through Import Geometry (`importGeometryFile`: the STEP tessellation dialog, or the units question). The version is `RYUJIN_VERSION`, a compile definition CMake reads from `qml/AboutDialog.qml`'s `version`, the one the release tag must match; reconfiguring follows a change there. On Windows the CLI attaches to the parent's console, as the app is a GUI program (not yet run there). Tested in `CommandLineTest`; the window's part was checked by hand on Xvfb (an STL, a STEP file, a missing file, `--new` with an STL, and `-p 6 --solver-processors 3`, saved as 6 and 3).

### UI layout (`qml/Main.qml`)

```
ApplicationWindow (frameless; WindowEdges resizes it)
├── TitleBar: logo, Home (welcome screen), File menu, Save, Undo, project name, Preferences, Help menu, version, window buttons
├── Ribbon: tabs and their commands, search over all commands
├── ProjectTree (left): a gear for the project's settings (`qml/ProjectSettingsDialog.qml`), and buttons that open the project's folder in the system's file browser (`ProjectManager.folderUrl`) and a terminal in it (`ProjectManager.openTerminal`, `src/TerminalLauncher.h/cpp`: `$TERMINAL`, the desktop's own, `x-terminal-emulator`, then common ones on Linux, where it runs `bash --rcfile` with a file in the cache that reads `~/.bashrc` and then the active OpenFOAM's `etc/bashrc`, so OpenFOAM's commands and aliases work whatever the user's shell; Terminal.app on macOS and Windows Terminal, then cmd, on Windows, both without OpenFOAM), STLs with their patches (or parts, while they have none), mesh and patches; choosing one opens its section; double-clicking a name renames it
├── WorkspaceArea: VTK viewport, tray, gizmo, a label of the current section
├── PropertiesPanel (beside the tree, over the view): the chosen section's settings, one at a time; as tall as they are up to the console, and collapsible to its header (its button, or a double click on the header; choosing a section expands it)
├── Console: collapsible log, job status, Abort
├── StatusLine: the project, its case directory (elided in the middle, whole in a tooltip), the mesh, the solver, and the memory in use (`SystemMemory`, `src/SystemMemory.h/cpp`: the system's used and total, from `/proc/meminfo`'s MemAvailable or `GlobalMemoryStatusEx`, and Ryujin's resident size, every 3 s; amber from 85% in use, red from 95%; hidden where neither is known, such as macOS)
├── WelcomeScreen: covers all but the title bar at start, and for File → Welcome Screen
├── OverwriteDialog: confirms replacing a generated file edited outside Ryujin
└── ErrorDialog: shows ProjectManager and ConfigManager errors
```

Panels are `FloatingPanel`s, which keep pointer events from the view. `WorkspaceArea` reaches from the tree to the window's right edge and a few pixels behind the tree and console; the properties panel floats over its left side, so fitting the view centres the scene in the whole view, partly behind that panel. The window's colour matches the view in the gaps. The tree, properties panel, and console resize by their inner edge (the properties panel by its right one), for the session.

**Tabs**: Geometry (`geometry`), Meshing (`mesh`), and Physics (`physics`, with a project); Boundary Conditions (`boundaries`), Numerics (`numerics`), Run (`run`), and Postprocessing (`results` in code) open once a solver is chosen, and their tooltips say so. `Main.showTool(tab, tool)` is the one way to change section, and each tab comes back to its last one. **A ribbon tool is a section or an action.** A section shows only its settings in the right panel; an action (`Main.runAction`) acts at once. Edits apply immediately: there is no Apply. A panel's main action is a blue `AppButton` at its bottom, less common settings sit behind a blue `AdvancedSection`, expanded in place per section, and other buttons are outlined.

**Physics** (`qml/PhysicsPanel.qml`, `PhysicsSetup`): the Solver section asks one question a slide (`qml/SolverWizard.qml`, `TagOption`, wording in the `PhysicsText` singleton) for each facet that narrows the solvers, offering only answers some solver still supports, skipping a question with one possible answer, and allowing "Not sure"; answered questions stay as chips that go back to them. The end suggests the solver or solvers left (`SolverCard`). Its Advanced section (`qml/SolverBrowser.qml`) searches every main solver by name, id, or tag. Choosing one saves it as the project's solver; settings it lacks stay, dormant. New projects start with no solver; older ones keep their `simpleFoam`. The other sections, each enabled when the solver has the module: Turbulence (the turbulence model, narrowed to what the solver supports), Transport Properties (the viscosity model, Newtonian or not, and `qml/MaterialEditor.qml`: the region's material's properties, with From Database filling them from a starter material of its kind, air or water for a fluid; changing a value makes the material the user's), Gravity (`g`), Operating (`qml/OperatingConditions.qml`: where the pressure's level is fixed when no patch fixes it, a cell or a point, and its value), Phases (`qml/PhaseCollection.qml`: each phase and its material, each pair's settings such as σ), and Energy and Regions, which only say what the solver solves.

**Setup panels**: each draws its settings from `PhysicsSetup.regionView()` or `numerics()`, refreshed on `regionChanged`, and writes each value back by its scope path as JSON text (`setValueJson`, `applyPresetJson`): a QVariant made from a script's array or object loses its items on the way to C++, which wrote broken vectors into 0/ before. The case's files follow the settings (see [Running](#running-a-case-simulationrunner-solverlogparser-residualplot)), and `qml/CaseStatusLabel.qml` says when they do not. `qml/ParameterField.qml` draws any catalog parameter by its type (number, integer, vector, bool, enum, word, words, fieldValue and function1 as uniform values, points, patches, selector) with its unit and `visibleIf`, so a new catalog parameter needs no QML. A list from C++ reaches QML as a sequence, which `Array.isArray` does not take: `ParameterField.list()` copies one. Each panel lists the setup's issues (`qml/IssueList.qml`). Field and term names are shown with Greek letters (ε, ω, νt, α.water, div(φ,ε)) by `fieldSymbol` (`src/cfdengine/FieldSymbols.h`, `PhysicsSetup.symbol`), in the panels and the residual plot; files, scope paths, and Numerics' Advanced table keep OpenFOAM's names.
- **Boundary Conditions** (`qml/BoundaryPanel.qml`): Patches lists every boundary (`qml/BoundaryRow.qml`: its role's colour and a letter, U for a velocity inlet, M for a mass flow inlet, P for pressure, W for a wall, `?` without a role; clicking the letter opens `qml/BoundaryTypeMenu.qml`, every preset of `bcPresets.json` with its usual inputs and the constraint roles); choosing one there or in the project tree shows `qml/PatchEditor.qml` below: its role, Preset… (`qml/PresetForm.qml`, a preset of `bcPresets.json` for the role with its inputs, the usual one first), and a tab for each group of fields the patch has, from each field's `group` in `fields.json` (Flow, Turbulence, Energy, Phases, Scalars): laminar flow has no turbulence fields, so no Turbulence tab. Fields marked `derived` (νt, αt: computed from the others, their conditions following the model) are under the tab's Advanced. Each field (`qml/BcFieldEditor.qml`), shown by its symbol, has its type, by the label in `bcTypes.json` (OpenFOAM's name in words: "Fixed Flux Pressure", "Surface Normal Fixed Value", whose setting is the speed into the domain, written as `refValue uniform -<speed>`), and that type's settings, a value of the field in the field's unit. An inlet's U defaults to Surface Normal Fixed Value (10 m/s), and the Velocity Inlet preset to its normal speed. k at an inlet takes Turbulent Intensity Inlet (the default, 0.05), Zero Gradient, Fixed Value (0.01 m²/s²), or Uniform Fixed Value; ω and ε take Turbulent Mixing Length Inlet (the default, 1 mm), Turbulent Inlet (reference 1, fluctuation scale 0.1), Fixed Value, or Uniform Fixed Value (1): a field's own defaults for a condition are its `bcDefaults` in `fields.json`. U's Mass Flow Rate Inlet Velocity writes `flowRateInletVelocity` with `massFlowRate` and `rhoInlet`, by default the material's density (`${materialRho}`). A constraint role (empty, symmetry, ...) sets every field's condition itself. Initial Conditions (`qml/InitialConditions.qml`): each field's uniform value and, for a solver that initialises with setFields, regions of the domain given other values (`qml/InitializationItemEditor.qml`, `qml/SelectorField.qml`: a box, sphere, or cylinder).
- **Numerics** (`qml/NumericsPanel.qml`): what the solver generates in fvSchemes and fvSolution, with `numerics.json`'s choices. Discretization: each scheme, convection terms with upwind, linear upwind, LUST, limited linear, van Leer, or linear (bounded in a steady case). Solution: the algorithm's controls (SIMPLE consistent and non-orthogonal correctors; PISO and PIMPLE correctors) and each equation's linear solver as a preset with its tolerances (`qml/LinearSolverRow.qml`). Relaxation: each factor as a number, one per equation, as the solver writes them so (no `"(k|epsilon)"` or `".*"`); the residuals are in Run's Controls. Advanced: every entry as text. Each change is an override (`qml/NumericsEntryRow.qml` marks it and resets it); overrides that do not apply to the solver are listed as kept.
- **Run** (`qml/RunPanel.qml`): Controls (iterations and write interval of a steady solver, then its convergence criteria: fvSolution's `residualControl`, one per equation, as Numerics overrides; end time, time step, write interval, and maximum Courant number of a transient one), Monitors (probes, slices, and forces in one section, `qml/AddonInstances.qml` for each: its instances by name, with their settings), and Run (`qml/SimulationPanel.qml`): Run, Continue (from the latest time), Stop, Write Case Only, the steps with their states, the residual plot, and how the run ended. Running from the start with results present asks first, as it deletes them.
- **Postprocessing** (`qml/ResultsPanel.qml`, shown while the tab is): Fields (the saved time, whether the patches show, the field to colour them by, a vector's component or magnitude, the colour range, and Pressure in Pa: the `pressurePa` addon, with "Compute for the saved times"), Isosurfaces (of a field, at the values of a table, `qml/IsoValueTable.qml`, or five across its range; coloured as the patches), Contour (a plane through a point, by its normal, coloured by a field of its own), Streamlines (of U, from a line of seeds drawn in the view with a green start and a red end, `VtkViewport::setSeedLine`, while the section or the streamlines show; coloured by a field of their own), and Open in ParaView (an action). A field of its own is a vector's magnitude over its range at that time, with a legend of its own stacked above the patches'. What is shown is the `ResultsSettings` QML singleton, for the session, so the project tree lists it too. Leaving the tab shows the mesh again.
- **Project tree** (`qml/PhysicsTreeRows.qml`, once a solver is chosen): Physics (the turbulence model and the material), Boundary Conditions (each patch with its role, coloured), Initial Conditions, Numerics, Monitors (each probe, slice, and force), and Run (its state); then Postprocessing (`qml/PostTreeRows.qml`: the time shown, and the patches' field, the isosurfaces, the contour plane, and the streamlines, each with a tick that shows or hides it); choosing a row opens its section (`Main.chooseItem`: kinds `section` and `bcPatch`).

**Opening a project** shows Meshing's Mesh Quality if it has a mesh (Import Mesh if imported), otherwise Geometry, as the Geometry tab brings back what a snappy mesh hides.

The app opens on `WelcomeScreen`, which is laid over this layout rather than hiding it, so the viewport keeps rendering and can be captured. Its sidebar and cards create a project, named in a dialog, in `ConfigManager.projectsDirectory`, with how it runs (`qml/NewProjectOptions.qml`: serial, or parallel with a process count for meshing and one for the solver, 4 by default; Double Precision is shown ticked and greyed out, as the OpenFOAM build decides it and Ryujin ships only a double-precision one; under Advanced, the write settings, of which only those changed are stored), open one, and list previous projects with their screenshots. Each card's ⋮ menu (`qml/ProjectCard.qml`) opens it, opens its folder or a terminal there, exports it for HPC as a folder or a zip (opening it first, then `ExportDialog`), or deletes it (`ProjectManager::deleteProject`: to the Trash after confirmation, or permanently after a second one where the disk has no Trash; refused for the open project and for a `.foam` not in a folder of its own name). Other components are `PreferencesDialog` (theme, OpenFOAM, and ParaView settings) and `AboutDialog`. `TreeItem.qml` is unused.

The viewport tray is an overlay at the bottom of the viewport, and `ViewGizmo` is one at the top right. The overlay `Item` passes pointer events through to VTK; only its `ToolButton` children take clicks.

### ProjectManager (`src/ProjectManager.h/cpp`)

Owns the active `.foam` metadata file and knows where the OpenFOAM case is. It keeps the two separate:

```
<location>/<name>/
├── <name>.foam     Metadata (JSON)
├── preview.png     Screenshot of the viewport, taken after each save and when a mesh appears
├── geometry/       Copies of imported STL files
├── .ryujin/history The undo history: history.json, a snapshot directory per operation, files/ (see Undo)
└── case/           OpenFOAM case: 0/, constant/, system/, logs/, empty case.foam marker
```

```json
{
  "version": "1.2",
  "name": "cavity_flow",
  "solver": "simpleFoam",
  "caseDirectory": "case",
  "blockMesh": { "min": [0, 0, 0], "max": [2, 1, 1], "cells": [20, 10, 10], "grading": [1, 1, 1], "autosizePercent": 10, "patches": ["inlet", "outlet", "farfield", "farfield", "farfield", "farfield"] },
  "importedMesh": { "file": "part.msh", "scale": 1 },
  "snappyHexMesh": { "surfaceLevelMin": 2, "surfaceLevelMax": 2, "featureLevel": 2, "cellsBetweenLevels": 3, "regionEnabled": false, "addLayers": false, "layers": 3, "processors": 1, "reconstruct": true, "separateSteps": false, "...": "..." },
  "meshMethod": "snappyHexMesh",
  "meshingMethod": "snappyHexMesh",
  "generatedFiles": { "system/blockMeshDict": "<sha256>" },
  "geometry": [ "geometry/part.stl" ],
  "stlPatches": { "part": [ { "name": "mainInlet", "type": "inlet", "parts": ["part4", "part17"] } ] },
  "physics": { "format": 3,
               "tree": { "regions": [ { "name": "fluid", "type": "fluid", "patches": ["inlet", "outlet", "walls"], "collections": { "addons.passiveScalar": ["s"] } } ], "collections": {} },
               "values": { "case/time/endTime": 2000, "regions/fluid/material": "Air", "regions/fluid/modules/turbulence/model": "kOmegaSST", "regions/fluid/patches/inlet/role": "inlet", "regions/fluid/patches/inlet/U/value": [10, 0, 0] },
               "materials": [ { "name": "Oil", "kind": "incompressibleFluid", "properties": { "nu": 1e-4, "rho": 900 } } ],
               "pipeline": { "solve": "<sha256>" } },
  "created": "2026-06-27T10:00:00Z",
  "modified": "2026-06-27T10:05:00Z"
}
```

`physics` is a `CaseSetup` (see [Solvers](#solvers-srccfdenginesolvers)), format 3. Format 2 and older inlets keep `fixedValue` for U, k, ε, and ω where no type was set, the inlet's default before format 3. Format 1, from version 1.1, migrates on opening: each region's `"<module>.<setting>"` values to scope paths, patch types to roles, run controls to `case/time` and `case/run`, and ν to a material "Fluid" with the case's value, so it generates the same files. `caseDirectory` is relative to the `.foam` file. Files from before version 1.1 have none: they open with `hasCase` false and a Console warning, and nothing creates a case for them. Entries Ryujin does not recognize survive a save.

- **Properties** (read-only, notifiable): `projectName`, `filePath`, `isModified`, `hasProject`, `solver`, `caseDirectory` (absolute), `hasCase`.
- **Invokables**:
  - `newProject(parentDir, name, solver, meshProcessors, solverProcessors)` creates the layout above (`newProjectProblem` gives its refusals without trying), with snappyHexMesh's `processors` and the solver's `case/run/processors` (1, serial, by default). Nothing changes them after creation in the UI. It refuses a name that already exists in `parentDir`, and names outside letters, digits, `_`, `-`, and `.`.
  - `openProject(filePath)` reads and validates `name` and `solver`. It ignores `version` and `modified`.
  - `saveProject()`, `saveProjectAs(filePath)`. "Save As" keeps pointing at the same case by rewriting the relative path. Writes go through `QSaveFile`.
  - `importGeometry(sourcePath)` is `addGeometry` as an operation of the undo history; the UI's imports use it.
  - `addGeometry(sourcePath)` copies a readable STL into `geometry/`, replaces a file of the same name, lists it, and saves the project. With no project open, it holds the path until `newProject`. `removeGeometry(id)` unlists it and saves, and keeps the file. `geometryFiles()` returns the listed files that exist; a missing one logs a warning on open.
  - `setSolver(solver)` marks the project modified. No UI calls it.
  - `isDebugBuild()` has no callers.
- **Errors**: `errorOccurred(message)` is shown by `ErrorDialog` in `Main.qml` and also sent to `Logger::error`.
- **Debug leftover**: `openProject("dummy")` writes and opens `/tmp/testProject/testProject.foam`. Nothing calls it now.

`CaseModel` (`src/cfdengine/CaseModel.h/cpp`) is the typed part of the project file: `solver`, `caseDirectory`, `BlockMeshSettings`, the hashes of generated files, the geometry list, and the physics (`setup`, a `CaseSetup`). `SnappySettings::regionSelector` gives its refinement box as a `Selector`. `createCaseSkeleton` creates the case directories.

### Write settings (`src/cfdengine/WriteSettings.h/cpp`, `qml/WriteSettingsForm.qml`)

How a project's files are written, one list for every `controlDict` Ryujin writes, meshing's and the solver's: `writeFormat` (binary, the default, or ascii), `writePrecision` (6), `writeCompression` (off or on), `timeFormat` (general, fixed, scientific), `timePrecision` (6), `purgeWrite` (0, keeping every time), and `runTimeModifiable` (true). Each is `case/write/<entry>` in the physics' values, unset meaning its default; a value it cannot take is its default, and numbers are kept within their limits. `PhysicsSetup.writeSettings(defaults)` gives ParameterField specs with a description each, shown as the control's tooltip. The project panel's gear opens them (`ProjectSettingsDialog`), written as they are edited; `newProject` takes a new project's choices. The solver's files follow on the next save, meshing's `controlDict` at the next mesh.

### ConfigManager (`src/ConfigManager.h/cpp`)

- **Persisted** to `~/.config/Ryujin/config.json`: `theme`, `openFoamPath`, `paraviewPath`, `projectsDirectory` (default `~/Ryujin-Projects`, created when first needed), and `recentProjects`. If that file is missing, `~/.config/STORM/config.json` is copied over once and the old file is left in place. The constructor loads the file, and the setters save automatically, so QML does not need to call `save()` or `load()`.
- **Previous projects**: `previousProjects()` merges projects opened or saved anywhere (`Application.cpp` connects `ProjectManager` to `addRecentProject`) with `<projectsDirectory>/<name>/<name>.foam`, leaving out what no longer exists, newest first.
- **Detection** (constructor): lists `/usr/lib/openfoam/openfoam*`, `~/OpenFOAM/OpenFOAM-v*`, and `~/OpenFOAM/OpenFOAM-[0-9]*` installs that have `etc/bashrc`, newest first with ESI before Foundation, in `openFoamPaths` (not persisted). The first is the default. It also looks for `paraview` on `PATH`. There is no install or download logic.
- **Shipped or installed**: `shippedOpenFoamPath` is found at run time (`<app>/../openfoam`, `<app>/OpenFOAM-v*` on Windows, or `RYUJIN_SHIPPED_OPENFOAM`) and never saved, as an AppImage moves on each run. `useShippedOpenFoam` is saved and defaults to true. `activeOpenFoamPath` is what `FoamJobRunner` runs: the shipped one if chosen and present, else `openFoamPath`. Developer builds have no shipped OpenFOAM, so they use the installed one. Windows only uses the shipped one (`installedOpenFoamAllowed`), and skips detection.
- **`openFoamPath`** is the installed choice, and always holds an `etc/bashrc` path; the setter converts an install directory.
- **`validateOpenFoamPath(path)`**: returns `foamInstallationProblem`'s message, or an empty string. Failures from the setter emit `openFoamPathValidationFailed(error)`, and the path is left unchanged. `describeOpenFoam(path)` lists the version and resolved program paths.

### ShellRunner (`src/ShellRunner.h/cpp`)

- Runs one plain shell command at a time with `QProcess` via `sh -c`, without OpenFOAM's environment. Starting a new command kills the current one.
- Streams stdout and stderr (prefixed `[err] `) into the `output` property, with header and `─── exit N` lines. `running` reports process state; `run()`, `stop()`, `clear()`, and `appendLog(text)` are invokable.
- `output` is the Console's text: `Logger` and `FoamJobRunner` feed it too. It grows without limit.

### FoamEnvironment (`src/cfdengine/FoamEnvironment.h/cpp`)

The constructor sets up the environment once. Linux: it takes an `etc/bashrc` path or an installation directory, sources it in bash (blocking, with a 30 s limit), and keeps the result. Windows: it takes an `OpenFOAM-v<version>` directory and sets the variables OpenFOAM reads; the `Layout` argument lets tests on Linux exercise this.

- `start(process, command)` calls `setProcessEnvironment` on the `QProcess` and starts the program directly; `processors > 1` uses `mpirun --oversubscribe -np N`, or `mpiexec -n N` on Windows. The caller adds `-parallel` and sets the working directory.
- `found()` and `error()` report failures. `variant()`, `version()`, `foamEtcPath()`, and `foamAppBin()` read the captured variables. `programPath(name)` resolves a program. `supportForFoamRun()` and `supportForMultiRun()` check for those programs.

### Fork adapters (`src/cfdengine/solvers/ForkAdapter.h/cpp`)

`IForkAdapter::create(variant, version)` is the one place that knows how OpenFOAM distributions differ; nothing else branches on the fork. `EsiAdapter` and `FoundationAdapter` (Foundation 11 onward, where `foamRun` with a solver module replaces the application solvers) answer:

- **For solvers**: `solverCommand(definition)` (solvers.json's `executable` entry for `forkKey()`), `applicationEntries` (`application simpleFoam;`, or `application foamRun; solver incompressibleFluid;`), `name(ForkName)` for dictionary files and keywords (`turbulenceProperties`/`momentumTransport`, `RASModel`/`model`, ...), `algorithmDict` (ESI's `icoFoam` and `pisoFoam` read `PISO`; Foundation runs them as `PIMPLE`), `bcName`, `keywordEntries` for the catalogs' fork keywords (`scalarTransport.D`, `libs`, `coupledTemperature`: ESI's `compressible::turbulentTemperatureCoupledBaffleMixed` or Foundation's `coupledTemperature`), `targetFile` for addons' targets, `regionSolvers` (Foundation's `foamMultiRun`), VoF's files (`VoFPhasesDict`, `PhasePropertiesDict`), and `supports(feature)` for version-dependent features and solvers.json's ◐ tags (`"<solverId>:<facet>:<tag>"`). Each name cites the tutorial it was checked against (ESI v2606, Foundation 12); `TODO(verify)` marks the rest.
- **For the installation**, as before: `unsupportedReason()` and `requiredPrograms()`: ESI needs `blockMesh`, `snappyHexMesh`, `surfaceFeatureExtract`, `surfaceCheck`, `surfaceTransformPoints`, `surfacePatch`, `surfaceClean`, `surfaceSubset`, `decomposePar`, `reconstructParMesh`, `checkMesh`, and `simpleFoam`, and it names the feature utility and its dictionary. Foundation and unknown releases are still unsupported for running Ryujin, as meshing uses ESI's utilities; the Foundation adapter serves case generation and its tests. `foamInstallationProblem(environment)` separates broken, unsupported, and incomplete installs in its message, and refuses an install in a path `foamPathProblem` rejects: OpenFOAM cannot read paths with spaces or non-ASCII characters. `newProject` and `FoamJobRunner::run` check the case path the same way.

### FoamJobRunner (`src/cfdengine/FoamJobRunner.h/cpp`)

Runs one OpenFOAM program at a time through `FoamEnvironment`. **New code that starts OpenFOAM programs must use this**, not `ShellRunner`.

- `run(program, arguments, workingDirectory, processors)` is refused while a job is running, so a solver is never ended by accident. An empty working directory means no log file.
- `state` is `Idle`, `Running`, `Completed`, `Failed`, or `Cancelled`. `running`, `exitCode`, `errorString`, and `logFilePath` are also properties. Non-zero exits, crashes, failed starts, and a missing install or case directory are all `Failed`.
- `cancel()` sends SIGTERM, so `mpirun` can end its ranks, and kills the job after 5 s.
- Each log starts with the OpenFOAM version and location. stdout and stderr are merged. Output goes to `outputReceived` (the Console) and to `<case>/logs/<program>-<timestamp>.log`; logs are never overwritten.
- The environment is captured on the first `run`, which blocks the GUI thread briefly, and again after the installation changes.

The Console's progress bar and Abort apply to both `ShellRunner` and `FoamJobRunner`. Output is not parsed yet.

### Meshing (`src/cfdengine/MeshWorkflow.h/cpp`, `qml/MeshPanel.qml`)

`MeshWorkflow` holds no VTK or Qt Quick code. One ribbon tab, Meshing, holds every way to a mesh, in `MeshPanel`:

- **Method** (`qml/MeshMethodButton.qml`, a menu): `MeshingMethod` (`CaseModel.h`: `None`, `SnappyHexMesh`, `CfMesh`) is saved in `.foam` as `meshingMethod`; a project from before it starts with the method that made its mesh (`meshMethod`), else snappyHexMesh, and `None` means no case. `MeshWorkflow` exposes it as `meshingMethod`, `meshingMethods` (each with `available`, as cfMesh needs `ConfigManager.cfMeshAvailable`, which `Application.cpp` passes to `setCfMeshAvailable`, and its `summary`, `needs`, and `makes`, for the method's card), `meshingTools` (the method's own sections, Mesh Quality last, each disabled while a mesh is imported, with a `group`: `setup` (needed, in order), `optional`, `advanced`, or `build` (acting on the mesh made: Mesh Quality and cfMesh's Improve Mesh); a `step`, numbered across setup and optional; and a one-sentence `summary`), `meshingBlockedReason`, `setMeshingMethod`, and `generateWithMethod`. A project set to cfMesh on an OpenFOAM without it keeps the method, and its Generate Mesh says why it cannot run. **Add a method** there, not with conditions in QML.
- **Ribbon** (`Ribbon.meshTools`): groups with a caption under each: Method (the method, Overview), Mesh (Generate Mesh, the one primary tool, then Check Mesh, Mesh Quality, Improve Mesh for cfMesh, Delete Mesh, Import Mesh), Set Up, Optional, and Advanced (the method's sections; numbered ones carry their number as a badge, and each tool's summary is its tooltip). snappyHexMesh: 1 Background Mesh (`background`: the block's domain and its sides' patches, with its own `Generate Background Only`, `blockMesh` alone; called HexMesh in code), 2 Patches (`patches`: the shared surface levels, Layers on every wall, the table of patches with their own refinement and layers, the surfaces' checks, and under Advanced cells between levels and the layers' count, expansion, and thicknesses; projects or links naming the former `surface` and `layers` sections open it), 3 Location (the point in the fluid), then optional 4 Features, 5 Refine Box, and Step by Step (`run`: running each step separately, merging, reconstructing; the process count is the project's, set when it was created). cfMesh: 1 Type and Size, 2 Surfaces, then optional 3 Refinement, 4 Boundary Layers, 5 Patch Names, and Stretched Cells (anisotropic sources) and Cell Retention. The ribbon's tools scroll sideways when the window is too narrow.
- **While a job runs**, Generate Mesh (in the ribbon and the panels) shows a spinner and `stepLabel` (`Building background mesh…`, `Refining near surfaces…`, `Snapping to surfaces…`, `Adding layers…` from snappyHexMesh's phase headings in its output, `Meshing with cartesianMesh…`, `Checking mesh…`, ...), with `+N` for `stepsLeft`, the jobs queued after it.
- **Overview** (`overview`, `qml/MeshOverview.qml`, the tab's first section, and where a section of another method goes): the method's card; "Ready to mesh?", `meshingReadiness` as `qml/ChecklistRow.qml`s, each `ok`, `warning`, `blocked`, or `pending` with a sentence and the section or action that fixes it (geometry; the block and the point in the fluid, or the closed surfaces and the cell sizes; then the mesh, generated or checked, with checkMesh's verdict); and the sections in order. Every other section starts with `qml/SectionIntro.qml` (its place, such as "Step 2 of 3 · needed", and its summary) and ends with a link to the next one. The sections explain their options where they are used: what is on or off for features, the box, layers, and Step by Step; the cell size at each level for the surface, features, the box, and each patch; cfMesh's effective sizes, automatic or set; and which patches cfMesh's refinement and renaming can name.
- **Switching** keeps both methods' settings and the mesh in the case. `methodSwitchWarning` asks first when that mesh came from the other method (a block alone counts as snappyHexMesh's), as Generate would replace it. A section of the other method goes to the new one's first (`Main.meshTool`), and the command search lists `Method: <name>`.
- An imported mesh disables the methods' sections and Generate, and moves to Import Mesh. Mesh patches are shown and hidden in the project tree. `VtkViewport` reports every actor's bounds through `actorBoundsChanged`, `Main.qml` passes them to `setStlBounds`, and `loadMesh` runs when `meshReady` fires.

- **Generating needs an STL.** `blockedReason` stays non-empty, and generation is refused, until an STL is imported and the project has a case.
- **Sections**: Box Domain holds the STL, `Autosize`, the domain's min and max, and the divisions (`cells` in code and in the `.foam` file), with grading and the margin under Advanced. Patches holds each side's name. `Generate` is at the bottom of each.
- **The domain is autosized around the selected STL**: its bounds plus a margin on each side, 5% or 10% (default) of the STL's size along that axis. The margin is saved with the project, and choosing one takes effect on `Autosize`. A flat STL has no margin along its flat axis, so that axis needs editing by hand. The fields can then be edited, or the preview's arrows dragged, and `Autosize` replaces them. Autosizing also happens on import of the first STL into a project with no domain, on selecting another STL, and on re-importing a name with a different shape. Cell counts already chosen are kept; otherwise they give roughly cubic cells, 20 along the longest side.
- **Reopening** keeps the saved domain over the bounds of the project's STLs, which the viewport reloads and reports again.
- **Preview**: `preview` holds each axis's cell divisions, from `BlockMeshSettings::segmentPositions`. Every domain change sends it to `VtkViewport::setBlockPreview`, and `PropertiesPanel` shows it only while the Meshing tab is selected with snappyHexMesh. Editing a value replaces a displayed mesh with the preview, and the mesh on disk stays until `Generate`; `Check` still runs on that older mesh.
- `generateMesh(overwrite)` renders `system/blockMeshDict` (`DictRenderer`, inja templates embedded in the source), checks it with `CaseWriter`, and writes it. It saves the project, so the hash and settings match what is on disk, then runs `blockMesh` and `checkMesh`, as a snappy run does.
- **Manual edits**: a `blockMeshDict` whose hash no longer matches, or that Ryujin did not write, is left alone until the user confirms `OverwriteDialog`, which lists the changed lines.
- **Supporting files**: `controlDict`, `fvSchemes`, and `fvSolution` are created only if missing, because `blockMesh` and `checkMesh` need them. They are placeholders for Phase 3, and meshing never replaces them, except its own `controlDict`, unedited since (by hash, and the same apart from its solver and write entries), whose write entries are not the project's now. That file carries the project's write settings, so meshes are written in binary by default: several times faster to read (a 12M-cell mesh's boundary in 4 s instead of 18 s) and about half the size; a mesh made before stays as it was until meshed again.
- **Patches**: each side of the block has a patch name, by default its own (`xMin` to `zMax`). Sides with the same name form one patch, such as `farfield` around an external flow. All are of type `patch`; Phase 3 assigns real boundary types. The preview labels show the names.
- **Importing** (`importFluentMesh`) converts an ASCII Fluent `.msh` with `fluentMeshToFoam`; no STL is needed. Scale goes to `-scale`. The `.foam` file records the source's name and scale, and the case holds the mesh; the source is not kept. A source path OpenFOAM cannot read is converted from a temporary copy in the case.
- **The converter's exit code cannot be trusted**: `fluentMeshToFoam` exits 0 and writes an empty mesh for a file it cannot understand (seen on v2306 and v2606). So the current `polyMesh` moves to `constant/polyMesh.beforeImport`, and comes back unless the job completed and the `owner` file's header reports cells.
- **While a mesh is imported**, generating, autosizing, and editing the `blockMesh` values do nothing and the preview is empty, so a later STL import cannot replace the mesh. Importing again replaces it, after `ConfirmDialog`.
- **Deleting**: `cleanMesh`, from the panel's `Delete Mesh` after `ConfirmDialog`, removes the mesh however it was made: `constant/polyMesh`, `processor*`, and `meshSteps/`. It also clears an imported mesh's record. Settings, dictionaries, and `constant/triSurface` stay.
- `checkMesh()` runs `checkMesh` and parses its log into `CheckMeshReport`, which is about mesh quality only: counts, cell types, bounds, and each measure with checkMesh's limit and whether the log flagged it (`***` failed, `*` a warning), plus those lines. Every method has the Mesh Quality section, which `qml/MeshQualityReport.qml` shows as tables of `qml/ReportRow.qml`; a finished check opens it while the Meshing tab shows.
- **Failures** include what the program said: the text after `FOAM FATAL`, or the log's last line for a program that could not start.

### Editing an STL (`MeshWorkflow`, `qml/StlMenu.qml`, `qml/StlEditDialog.qml`)

Each STL's row in the project tree has a ⋮ menu, and choosing it offers the same edits under Advanced in the Geometry tab. Split by Angle, Check, Clean, and Subset are sections of the Geometry tab instead of dialogs, each acting on the STL chosen at its top, in the tree, or by clicking it in the view (`qml/StlRepairPanel.qml` holds the last three). Scale, translate, and rotate run `surfaceTransformPoints` (`-write-scale`, `-translate`, `-rotate-x|y|z`, with `-auto-centre` unless about the origin), and `Check` runs `surfaceCheck`, on a copy named `stlEditing.in.stl` in the case, as a `geometry/` path can hold what OpenFOAM cannot read. The project's copy in `geometry/` is replaced only if the tool succeeded and wrote something; the file originally imported is not involved, and nothing undoes an edit. The output is ASCII. `stlEdited` reloads the actor, which reports new bounds, so the domain autosizes around the selected STL as on a re-import. A mesh in the case is not changed by an edit. `renameStl` moves the file, its bounds, and the selection; a mesh keeps the old patch name until it is generated again. Transparency and hiding are display only.

**Repairs** (`cleanStl`, `subsetStl`, reported by `stlRepaired` with the triangle counts before and after, read from the tool's log): `Clean` runs `surfaceClean <in> <length> <quality> <out>`, which removes duplicate and illegal triangles and collapses edges shorter than the length and triangles of worse quality; the length defaults to a ten-thousandth of the STL's diagonal and the quality to 0.001. `Subset` runs `surfaceSubset` with a generated `system/stlEditingSurfaceSubsetDict` (so a user's `surfaceSubsetDict` stays) whose `zone` is a box, keeping the triangles whose centres are in it or, inverted, removing them; the box starts around the STL and is drawn with `setSnappyMarkers` while the section shows, which is why `MeshPanel` only redraws its markers while it shows. Both keep the solids' names. An unchanged count leaves the file as it is, and a subset that would remove every triangle is refused. `surfaceSubset` keeps an empty `solid` for a part it removed entirely, so `removeEmptyStlSolids` (`StlFile`) drops those before the copy is replaced; patches lose the parts that went, and a patch left with none goes. `Check` shows its report in its section as a table, and the STL's bounding box (min, max, and size per axis, from the view's bounds, so before any check) as a table and as a box drawn in the view (`setSnappyMarkers`) while the section shows.

`Split by Angle` runs `surfacePatch` (`autoPatch`, `featureAngle`) on a copy in `constant/triSurface`, the only place it reads, with a temporary dictionary passed by `-dict`, so a `system/surfacePatchDict` of the user's stays. It writes `<name>_patched.stl`, or nothing and exits 0 when no edge is sharp enough, which `stlSplit` reports as an empty list. Exit 0 cannot be trusted here either: on 8 single-triangle regions it logs 8 and writes one solid, so the log's count is compared with the distinct solid names written; a mismatch only notes in the Console that parts were merged, and the file is used, as every triangle is in it. Count names, not `solid` lines: a part whose triangles are not together in the file is written as several blocks of one name, and `surfaceCheck` and `VtkViewport` treat those as one part. `VtkViewport` colours an STL's solids apart, by vertex with each triangle's own points, because colours by cell, with or without a lookup table, left the lit surface invisible until it was clicked, and `snappyHexMesh` makes one patch of each, `<surface>_<solid>`. Levels still apply to the whole STL. Splitting an STL that has patches removes them, and its section says so, as the parts are new.

### Fluid domain (`FluidDomain`, `MeshWorkflow::extractFluidDomain`, `qml/FluidDomainPanel.qml`)

Geometry's Fluid Domain section (also in an STL's ⋮ menu and its Advanced list) makes the inside of a solid part, such as a valve, an STL of its own with fluidx's mesh backend: from a seed on a wetted wall it floods the walls up to the sharp rims nearest each rim point, and caps each opening (automatic, flat, filled, or an oversized disc, which is not closed and so for snappyHexMesh only). The main part has the picks and `Auto-detect openings (suggestions only)`; fluidx's parameters that its mesh backend reads are under Advanced: mode (`exact`, which must come out closed and manifold, or `snappy`, where that only warns and an automatic cap may fall back to a disc, which only it allows), caps, feature angle, and the flatness tolerance for flat caps (0 is a ten-thousandth of the diagonal). fluidx's cell size is read nowhere, and its deflections are for STEP, so they are left out. `FluidDomain.h/cpp` wraps fluidx in Qt types and checks the request (opening names OpenFOAM words, unique, not `walls`); `extractFluidDomain` runs it on a `QThread` as `Step::FluidDomain`, so `busy` covers it, into a `QTemporaryDir`, and needs no OpenFOAM.

- **Auto-detect**: with no rim picked, fluidx makes every sharp convex edge a barrier, and caps each opening the flood reaches as `opening_<n>`. A step or seat inside the part can end the walls early, so each such opening is marked `suggested` in the result (fluidx's `extract` leaves `suggestedOnly` unset, so `FluidDomain` marks those no picked rim names), and fluidx's warning for each is dropped. Picked rims make it do nothing.
- **Picking**: `VtkViewport::setPointPicking(id, depth)` makes a click report `pointPicked(id, point, normal, diagonal)` instead of selecting parts: every crossing of the click's ray with that STL (`vtkCellLocator::IntersectWithLine`), ordered along the view direction from the camera's plane, so the clipping range plays no part, the `depth`-th one (the farthest if there are fewer), with the triangle's own normal, out of the part. The seed defaults to depth 2, as a wetted wall is usually behind the outside, and rims to 1; each has its own, and the panel's box follows the mode by hand, as turning it replaces its binding. The seed is put 0.5% of the diagonal off the wall along that normal, into the fluid. `setPickMarkers` draws the seed (green), rims (red), and the location (yellow). The part is see-through (opacity 0.35) while the section shows, and solid again after.
- **Result**: `<name>.stl` (default `<part>_fluid`) joins the project through `addGeometry`, replacing one of that name: one solid `walls` and one per opening, by its name. By default the part is unlisted (its file stays in `geometry/`), as every listed STL is meshed. No `StlPatch`es are made: the solids are parts, for Split by Angle and Create Patch, and Split by Angle renames the openings too. `fluidDomainExtracted` reports it; `Main.qml` loads it, removes the part's actor, and chooses it. Once the view reports its bounds it becomes the selected STL, so the domain autosizes around it.
- **Location in mesh** (on by default): fluidx's own point lies just inside a cap, in a cell the cap cuts, and snappyHexMesh then kept the outside (seen on v2606 with a valve). So `deepLocation` goes from each cap inward along its normal to the wall opposite, takes the middle (on the bore's axis), checks it is inside the closed surface, and keeps the one with the most room; fluidx's is the fallback. Once the domain fits the new STL the point goes through `moveLocation`, off every level's cell faces, as a symmetric part's middle is often on one.
- **Not yet**: STEP input (fluidx's OpenCASCADE backend), showing found openings before extracting (fluidx's `detectOpenings`), and patches made from the openings. Packages now build fluidx, as CI checks out submodules, and ship PMP's (MIT) and Eigen's (MPL-2.0) licenses beside nlohmann/json's (MIT); no package with it has been built yet.

### Importing OBJ and STEP (`GeometryConverter`, `ReadSTL`)

The import dialog (`ReadSTL.nameFilters`) takes STL, OBJ, and, where this build has OpenCASCADE, STEP (`.step`, `.stp`, any case). `ReadSTL::read` turns an OBJ or STEP file into an ASCII STL in a temporary folder of the app's, on a thread of its own (the status line says "Converting geometry to STL…"), then imports that STL as usual under the source's base name; a failure is shown by `ErrorDialog` (`conversionFailed`). `src/cfdengine/GeometryConverter.h/cpp` (Qt Core, tested in `GeometryConverterTest`):

- **OBJ**: `v` and `f` (any of `v/vt/vn`, negative indices), polygons as fans; each `o` or `g` name is a solid, faces before any is the file's name. No units: the units question follows as for an STL.
- **STEP** (`StepToStl.cpp`, compiled only with `RYUJIN_HAS_OCCT`): `STEPCAFControl_Reader` into an XCAF document whose length unit is the metre, so the file's own units are converted and the units question is skipped (`ReadSTL.unitsKnown`). Each body of the assemblies, placed by them, is a solid named by its instance's or part's name; a body stored as one compound stays one solid. `BRepMesh_IncrementalMesh` with the tessellation `qml/StepImportDialog.qml` asks for before converting (`ReadSTL.isStep`, then `read(viewport, file, options)`): Coarse (0.2%, 30°), Medium (0.05% of the model's diagonal, 15°, the default), Fine (0.01%, 6°), or a deviation of its own in % of the diagonal or in mm and an angle, kept for the session; reversed faces are flipped, and faces it cannot triangulate are left out with a warning. A 100 MB machine took about 27 s on this machine.
- **Names**: `partName` makes OpenFOAM words, unique within the file.
- **Build**: OpenCASCADE 7.8+ (`TKDESTEP`) or older (`TKSTEP`, `TKXDESTEP`), found by `find_package(OpenCASCADE CONFIG)`; `-DRYUJIN_WITH_STEP=OFF` leaves it out. The Linux CI installs Ubuntu's OCCT (7.6, not yet built in CI), and the package bundles its libraries and copyright; Windows has none yet, so its build offers no STEP.
- **Not yet**: one part per face or per solid of a compound, and IGES.

### Units of an imported STL (`qml/StlUnitDialog.qml`, `MeshWorkflow::setStlUnit`)

The ribbon's Import Geometry, the project tree's button, Ctrl+I, and the File menu share one file dialog. Every new import into a project, except one converted from STEP, then opens "Imported Geometry Units" (`qml/StlUnitDialog.qml`, with `UnitButtonRow` and `SizeBox`): what the file's numbers mean as a row of buttons, mm, cm, m (default), in, ft, and the size along x, y, and z in metres for the unit chosen. It cannot be dismissed without an answer. `setStlUnit` is `scaleStl` with that unit's factor to metres, so m runs nothing and any other unit replaces the project's copy with an ASCII file, and the domain autosizes as after any scale. The original file is not changed, the unit is not saved, and OK waits while a job runs, which would refuse the scale. Reloading a project does not ask again.

### Patches of an STL (`StlPatch` in `CaseModel`, `src/cfdengine/StlFile.h/cpp`, `qml/StlPatchDialog.qml`)

While the Geometry tab shows, a click in the viewport selects the solid under it (`vtkCellPicker`, on release, so a drag still turns the camera), Ctrl+click adds or removes one, and a click on nothing clears, along with a patch chosen in the tree. Creating a patch clears the selection. Opening the tab brings back geometry a snappy mesh hid. A selection belongs to one STL. Ctrl+P, the right-click menu, or the tab's button names it.

- **The rest**: everything no patch has is one more `StlPatch`, with `rest` true, so the surface stays closed. `withRest` works it out on every change: named `<surface>_rest` and a `wall` until changed, gone when empty, and it cannot be removed while other patches exist. Removing the last other patch puts the STL back to its parts.
- **Under each STL's row in the tree**: `qml/StlPatchRows.qml` lists its patches as `qml/PatchTableRow.qml` rows, shared with the Patches section; clicking one selects its surfaces and shows its type in the Geometry panel, and its ⋮ menu (`qml/StlPatchMenu.qml`) renames it, sets its type, or deletes it. Its surfaces stay individually selectable, as `geometry/` still has them apart, and deleting a patch gives them to the rest.
- **Files**: `geometry/` keeps the parts, and `createStlPatch` writes `constant/triSurface/<surface>.stl` straight away with `writeStlWithPatches`: each patch as one solid of its name. Facet lines are copied as they are. So patches can be removed or changed without losing the parts, and a binary STL, which is one part named `whole`, comes out ASCII. Generating writes the same file again.
- **`.foam`**: `stlPatches`, by the STL's base name, holds each patch's name, type, and parts for Phase 3. Renaming the STL carries them; removing it, or importing over it, drops them.
- **Type**: from the name when created, ignoring case: contains `wall`, then `inlet`, `outlet`, `symmetry`, otherwise `patch`. Wall comes first, so `inletWall` is a wall. The menu can set any of them. A rename to a name with one of those words sets that type; any other name keeps the patch's. `foamType` is what the mesh gets, as OpenFOAM has no inlet type: `inlet` and `outlet` are `patch`.
- **`snappyHexMeshDict`**: `regions { x { name x; } }` in `geometry` makes the patch `x` rather than `<surface>_x`, and `refinementSurfaces` sets its type. An STL with no patches keeps `<surface>_<part>`, as walls. Only walls get layers: an entry per patch comes after the `"<surface>.*"` pattern, because later entries win (seen on v2606).
- **Names**: must be valid for OpenFOAM, and differ from block patches and other STLs' patches and surfaces, which would otherwise merge. A block patch renamed to a patch's name later blocks generation. Parts taken from another patch move, and an existing name of the same STL gains them.
- **Warnings**: `finishSnappy` reports a patch with no faces. A mesh does not follow a change to patches until it is generated again.
- **Colours**: by type, the same in every tab and in the tree's swatches: inlet red, outlet green, wall grey, symmetry purple, patch blue (`Style.patchColors`, and `patchTypeColor` in `VtkViewport.cpp`). Parts of an STL with no patches get colours of their own, none of those three. Selected surfaces are phosphor green. `Main.qml` passes `setPartGroups` (each patch's type and parts) whenever `stlPatchesChanged` fires, and `setPatchTypes` from `MeshWorkflow::patchTypes`, which also colours the mesh's patches and the block preview's sides: STL patches by their type, the rest by the boundary file's `wall`, `symmetry`, or `empty`, or else by name. `paintParts` keeps a lone part in the actor's own colour until selected.

### snappyHexMesh (`MeshWorkflow`, `SnappySettings` in `CaseModel`, `qml/SnappyPanel.qml`)

The Background Mesh section's block is the background mesh, and every STL listed in the project is a surface with the same settings.

- **Steps** (`generateSnappyMesh`, a queue of `Job`s): `surfaceCheck` on each STL, `blockMesh`, the variant's feature utility if `extractFeatures`, `snappyHexMesh -overwrite` (so no time directory is left), and `checkMesh`. The first failure or a cancel stops the rest.
- **Feature edges**: `extractFeatures`, on by default and for older projects, shows the panel's options: included angle, level, minimum length and edges (`trimFeatures`), open and non-manifold edges. Edges between an STL's solids stay features at any angle, as `geometricTestOnly` is left off (seen on v2606), so patch boundaries stay sharp. On, `snappyHexMeshDict` lists each surface's `.eMesh` under `features` with `explicitFeatureSnap`. Off, `features` is empty, `implicitFeatureSnap` is on, the utility does not run, and its dictionary is neither written nor checked; a dictionary or `.eMesh` already in the case stays, unread.
- **Names**: `surfaceNames` gives each STL a name in `constant/triSurface` that OpenFOAM can read, unique, and different from every block patch; it becomes the patch name. `geometry/` keeps the originals, and the copies are always replaced.
- **Dictionaries**: `blockMeshDict`, `snappyHexMeshDict`, and `surfaceFeatureExtractDict` (while extracting) are checked together, and the prompt lists every edited one. `confirmOverwrite` repeats whichever generation asked.
- **Per patch** (`snappyPatches`, `qml/SnappyPatchRow.qml`, `patchMesh` in `SnappySettings`): the Patches section's table lists every STL's patches, an STL with none as one row of its surface name, and the domain's sides the user has renamed in the Background Mesh section; sides at their default names are not listed, and any settings they had are dropped at generation. Each row's icons (`icons/patch-refinement.svg`, `icons/patch-layers.svg`) open its options below it, one row at a time, and an icon is tinted when it applies. Refinement: editing either level gives the patch its own `level` in `refinementSurfaces`, starting from the project's, and a button goes back to them; a side is not a surface, so it has none. Layers: `addLayers` is Layers on every wall (off by default): with it, walls follow the project's count, and without it they have none. Opening a patch's layers gives it its own count (the project's) if it had none, which needs no other switch: the dictionary's `addLayers` is on while any layers are asked for (`SnappySettings::usesLayers`, `usesLayers` in `MeshWorkflow.snappy`, which also offers the Add Layers step). Other patches have none until given a count, 0 for none, written as `nSurfaceLayers` in `addLayersControls`. Settings go by patch name, follow a rename, and are dropped at generation if the patch is gone. Saved in `.foam` as `patchMesh`. An STL's own row sets `<surface>.*`; to treat one solid differently, make it a patch.
- **Renaming in the tables** (`qml/PatchNameCell.qml`): double-clicking a name in the project tree or the Patches section edits it in place: an STL, its patches, a named side in the Patches section (`renameBlockPatch`, every side of that name), an STL's part while it has no patches (`renameStlPart`: the solid in `geometry/`, and in its patches; refused for a binary STL), or a patch of the mesh (`renameMeshPatch`: each `boundary` file in the case, then the mesh is shown again; generating again brings back the names it is made with, and `meshSteps/` copies keep theirs). Enter or leaving the field applies, and Esc cancels. Renaming a side to another side's name joins that patch, as in the Background Mesh section.
- **Location in mesh**: automatic until set, at 2.31% into the domain from its minimum corner, so it stays outside a box STL with a 5% margin and follows the domain. A point outside the domain blocks generation. A point in an STL's bounding box only warns (`locationWarning`), as it may be intended for an internal flow. `setSnappyMarkers` draws it and any refinement box while the Meshing tab shows snappy's sections.
- **Inside or outside**: the location picks the side. Outside the STL meshes around it, for an external flow; inside meshes its inside with no outer patches, for an internal flow. Neither is reported as a problem by `finishSnappy`; `locationWarning` only notes a point within an STL's bounding box.
- **Exit 0 cannot be trusted**, as seen on v2606: an STL outside the domain gives a mesh with no faces on it, which passes `checkMesh`. `finishSnappy` reads the `boundary` file and reports this in `meshWarnings`. `surfaceCheck` also exits 0 for an open surface, so `SurfaceCheckReport` reads its output; an open surface warns and meshing continues.
- **Parallel**: the project's meshing process count, chosen when it was created. Above 1 process, `decomposePar -force` (with a generated `decomposeParDict`, `hierarchical`, as a source build without ThirdParty has only a stub of `scotch`) and `mpirun snappyHexMesh -parallel -overwrite`. With `reconstruct`, `reconstructParMesh -constant` follows and `processor*` is deleted. Without it, `constant/polyMesh` is deleted so the block cannot pass for the mesh, and `meshDecomposed` is true: `hasMesh`, the warnings, and `checkMesh -parallel` read `processor*`, and the panel offers `reconstructMesh`. `VtkViewport::loadMesh` then uses `vtkPOpenFOAMReader`, leaving out `procBoundary` patches. A reconstructed mesh has no `cellLevel`, so nothing may rely on that file; `decomposePar` accepts such a mesh, and later steps still work (seen on v2412, v2506, and v2606).
- **Separate steps** (`runSnappyStep`): Block Mesh, Castellate, Snap, Add Layers, one `snappyHexMesh -overwrite` each with only that switch on in the dictionary, each after the feature utility if on, as the option or its values may have changed since the last step. Each ends by copying the mesh to `meshSteps/<step>/` with a `case.foam` and `controlDict`, so the viewport can read it as a case. Each starts by restoring the previous step's copy, so a step can be repeated, and that deletes later steps' copies. In parallel each step decomposes and reconstructs: the next step and the display both need the whole mesh, so `reconstruct` does not apply. No time directories are ever left. The copies are made on the GUI thread, which a large mesh will stall.
- **Merging** (`mergeSnappySteps`): the case's mesh already is the last step's, so this deletes the steps' copies, shows the mesh, and runs `checkMesh`. The `block` copy stays. A single run also keeps a `block` copy.
- **`meshMethod`** becomes `snappyHexMesh` only when a mesh exists: `blockMesh` once the block is done, so a failed run leaves a block mesh correctly labelled. `hasSnappyMesh` follows from it.
- **Moving the location**: while the Meshing tab shows snappy's sections, the geometry is see-through and not pickable (`setGeometryFaded`), so the point and its arrows can be seen and reached. Dragging an arrow calls `moveLocation`; `qml/LocationKeys.qml` calls `nudgeLocation`: the arrow keys, Page Up, and Page Down go along the world axis nearest that direction on screen, one block cell, or an eighth with Shift. Both snap to eighths of a block cell with an offset, which no refinement level of a uniform block has a face at. Clicking the view moves focus to an item beside `VtkViewport`, never into it: `QQuickVTKItem` takes every key that reaches it, shortcuts included.
- **Location marker**: a sphere of 1% of the domain's diagonal, with arrows 12% long. Show location sphere hides the sphere (`setLocationSphereVisible`, display only, for the session).
- **Location arrows**: the panel's checkbox shows or hides them (`setLocationArrowsVisible`); hidden, neither they nor the keys move the point, though the fields and the sphere remain. They turn off with `snappyFinished` and on opening a project with a snappy mesh, and on again when the mesh is deleted. Checking the box turns a solid mesh see-through, whose outer patches would hide them. So does opening the Geometry tab, for the same reason with the STL. Not saved.
- **Display**: when any mesh arrives from a job or an import (`meshGenerated`: blockMesh, a snappy run or step, cfMesh, `improveMeshQuality`, a reconstruction, a Fluent import), and on reopening a project with a mesh, a background mesh (blockMesh alone, or the Block step's view) is shown as wireframe with the STLs left in sight, as the location in mesh is chosen against both; for any other mesh each shown STL is unticked in the project tree (`PropertiesPanel.hideStlsForMesh`; STLs still being read are hidden when they arrive) and the mesh style becomes solid at full opacity (`shaded` in code), so the outer patches hide what is inside until they are hidden or the style is changed. A view chosen from `meshViews` keeps the current style. Deleting a mesh puts back see-through. The STLs the mesh unticked are ticked again when the mesh leaves the scene, the Geometry tab opens, or a cfMesh patch is picked; ones unticked by hand stay hidden, and a newly imported STL shows. `meshViews` lists what can be shown (Block, Castellated, Snapped, Layers, Snappy, or Imported), and `showMeshView` loads it.
- **Not reported**: whether layers were actually added, which is in the log's table only.

### cfMesh (`MeshWorkflow`, `CfMeshSettings` in `CaseModel`, `qml/CfMeshPanel.qml` and the section files it shows)

cfMesh meshes the closed surface of the project's STLs with `cartesianMesh`, `tetMesh`, or `pMesh`. The method is a setting: all three read one `system/meshDict`. They run serially and need no background block: their cells fill the surfaces' bounds, so the Box Domain and its margin do not apply.

- **Availability**: `ConfigManager.cfMeshAvailable` is true when the active installation has an executable `cartesianMesh` under `platforms/*/bin`. `hasOpenFoamProgram(name)` checks any program the same way, and the Method choice offers only the meshers present. It is found on disk, without sourcing the installation. Otherwise cfMesh cannot be chosen as the method, and a project already set to it cannot generate until it is chosen again.
- **Settings**: `CfMeshSettings` holds everything Ryujin writes to the meshDict, in the sections of cfMesh's user guide: method and sizes, the global options, `localRefinement`, `patchCellSize` and `subsetCellSize` (the older form of a size per name), `objectRefinements` (box, sphere, cone, hollowCone, line), `surfaceMeshRefinement`, `edgeMeshRefinement`, `boundaryLayers` (with `patchBoundaryLayers`, `optimiseLayer`, `optimisationParameters`, `untangleLayers`), `anisotropicSources` (box, plane), `keepCellsIntersectingPatches`, `removeCellsIntersectingPatches`, `renameBoundary`, `workflowControls` (`stopAfter`, `restartFromLatestStep`), and `meshQualitySettings`. It also holds the `improveMeshQuality` options and `featureAngle`. These are saved as the `cfMesh` object of `.foam`, with the same keys as the JSON, and read with defaults, so older projects open. `validationError()` refuses what cfMesh would reject: bad names, a zone with both or neither of cellSize and additionalLevels, shapes without the points or radii they need, a thickness ratio at or below 1, and unknown stop points or quality keys. The lists of valid choices are in `MeshWorkflow.cfMesh.options`.
- **Editing**: `setCfMeshField(path, value)` sets one value by its JSON path, such as `localRefinement.0.cellSize`. A null value removes the key, which is the default, and a list is written whole. The panels are `CfMeshField` (one control by kind), `CfMeshEntryList` (a list of named entries with the fields of each), `CfMeshWordList`, and one panel per ribbon tool (`CfMeshBasics`, `CfMeshRefinement`, `CfMeshLayers`, `CfMeshAnisotropic`, `CfMeshCells`, `CfMeshPatches`, `CfMeshSurfaces`, `CfMeshImprove`). Lists and objects are saved with `setCfMeshJson` (JSON text): a QVariant made from a script's array loses its items, so `setCfMeshField` is for scalars. A zero limit or size is cfMesh's default and is not written. The boundary layers are off until `boundaryLayers.enabled` (the section's tick; a project from before it opens with them off), and no `boundaryLayers` is written meanwhile, the settings being kept. They default to five, a thickness ratio of 1.1, and a first layer of half the size at the surface (0 is that automatic size, and it is shown resolved). Older files holding the unset values (-1 count, 0 ratio) load as these defaults (`CfMeshSettings::fromJson`).
- **Picking patches**: an entry list with `addMode: "pick"` (local refinement, the boundary layers' patches) opens every patch of the STLs as a tick box, ticked while it is in the list. A tick adds or removes the patch, and so does a click on its surface in the view while the list is open, which toggles it: both go through `togglePatch`/`setPatchChosen`, so the boxes, the list and the view agree. `MeshWorkflow.setCfMeshPickTarget` makes part selection work in cfMesh's sections, and `pickCfMeshPart` maps the part to its patch (`cfMeshPatchOf`). While a patch is picked the geometry is shown, so its surfaces can be clicked. Leaving the section or tab ends the pick. The other add buttons are `"pending"` and show "Not implemented yet". Boundary layers: `boundaryLayers.patchesOnly` is a switch with two states, "Every wall" or "Chosen patches only". Every wall writes the global `nLayers` and no patch entries; chosen patches only writes `nLayers 0` and a `patchBoundaryLayers` entry per chosen patch. Opening the patch choice switches to chosen patches only. A new patch starts with the global values, shown explicitly (the count is 5 when the global count is 0); the global count and the patches are not written in the other state, but are kept in the settings.
- **Surfaces**: each STL's solids are its patches, one solid of the same name each (`writeStlWithPatches`), unless patches were made with `Create Patch`, which then replace them. An unnamed solid takes the STL's surface name. The patches of all STLs are concatenated into `constant/triSurface/cfMeshSurface.stl`, which `system/meshDict` names as `surfaceFile`.
- **Closure**: `stlClosure` (`StlFile`) counts open, non-manifold, and misoriented edges over the whole file. An STL that is not closed blocks generation. It takes most of a second for a 13 MB STL, so `cfMeshSurfaces`, `cfMeshBlockedReason`, and `reportStlClosure` leave it to a worker (`knownClosure`): until it is done they say it is being checked, and `cfMeshChanged` and `stlClosureReported` follow. `generateCfMesh` waits for it. Results are kept per file while its size and time are unchanged; `stlBlockNames` keeps names the same way, and tells a binary file by its header and size without reading it, as QML asks for `cfMeshSurfaces` on every change. Importing reports each STL's closure in the Console, and as a notice after the unit question only when the surface is not closed; the Surfaces section lists it. Patch names must be OpenFOAM words, and unique across the STLs, or generation is blocked.
- **Sizes**: `maxCellSize` and `boundaryCellSize` (cfMesh's keywords). 0 is automatic: a twentieth of the largest STL extent, and half the largest cell. The boundary size may not exceed the largest.
- **Generation**: `renderCfMeshDict(settings, surfaceFile, maxCellSize, boundaryCellSize)` builds `system/meshDict` from a `DictBuilder`, so nested sections come out in OpenFOAM's layout. Then the surface, the supporting files, and the chosen method, then `checkMesh`. `meshMethod` becomes `cfMesh`. The cell count comes from `checkMesh`, since cfMesh writes no `nCells` note in `owner`.
- **Improve**: `improveCfMesh()` runs `improveMeshQuality` with `-nLoops`, `-nIterations`, `-nSurfaceIterations`, `-qualityThreshold`, and `-constrainedCellsSet` when set, on the mesh on disk, then `checkMesh`. Saved copies of the snappy steps are removed, as the mesh changed.
- **Feature edges**: `extractFeatureEdges()` does this for each STL: writes `featureEdges/<surface>.stl` with its patches, runs `surfaceFeatureEdges -angle <featureAngle>` to a `.fms`, runs `checkSurfaceMesh` on it (the report is in the Console), and runs `FMSToVTK` to `featureEdges/<surface>.vtm`. Then `featureEdgesReady(caseDirectory, files)` reaches `VtkViewport::showFeatureEdges`. `cfdengine/VtmReader` reads each `.vtm`: FMSToVTK writes each point as an OpenFOAM list, `(x y z) (x y z)`, which `vtkXMLPolyDataReader` rejects, so the parentheses are blanked before the XML is read. Piece paths inside the `.vtm` are relative to the directory FMSToVTK ran in, which is the case. The viewport shows the lines in orange and the surfaces translucent. The next generated mesh clears them. The feature edges are not yet used as cfMesh's input.
- **Not yet**: parallel runs; `coordinateSystem` for object and anisotropic shapes, which cfMesh reads but Ryujin does not write; surface and edge files for refinement must be put in `constant/triSurface` by hand; the `checkSurfaceMesh` verdict is read from the Console, not parsed.

### Solvers (`src/cfdengine/solvers/`)

**A solver is data, not a class, and so is the shape of its case.** `solvers.json` (bundled at `:/ryujin/solvers/solvers.json`, described by `solvers.schema.json`) lists the 18 tier-1 and tier-2 solvers of `solver-tags.md`, which is the source of truth for their tags. Each names a family (the C++ class), a **blueprint**, its tags per facet (always arrays; a facet that does not apply is left out), ◐ tags in `limited`, and how each fork runs it. Don't add C++ classes for individual solvers, nor `if` on a solver's id: add data.

- **Blueprints** (`Blueprint.h/cpp`): the regions a solver has (type, min and max count, modules, `materialKind`), `regionSource` (`single` or `cellZones`), **collections** (phases, or anything else: name, scope, min and max, `materialKind`, `fieldTemplates` such as `alpha.${phase}` or a field written out, `fieldsFor` `all` or `allButLast`, `pairOptions`, `itemSchemaRef`), interfaces (which region types couple, and the condition of each field on both sides), initialization (allowed fields and the tool: `uniform`, `setFields`, `potentialFoam`, `mapFields`), the layout (`singleRegion` or `multiRegion`), and extra steps (ids of `modules.json`'s steps, or written out). Shared ones sit under `blueprints`; a solver takes one by `blueprintRef`, changed by `overrides` (a JSON merge patch: `null` removes, so `"max": null` means no limit), or has its own. A new collection type, such as species, needs no C++ (`BlueprintInterpreterTest.ANewCollectionTypeNeedsNoCode`).
- **Catalogs** (`catalog/*.json`, each with a `.schema.json`, loaded and checked by `Catalog`, which also checks the files against each other): `modules.json` (each module's scope, region types, options with value-dependent fields, enums filtered by a solver facet so simpleFoam offers no LES, cross-option warnings, `replacesFields` such as gravity's `p_rgh` for kinematic `p`; plus pair options, item schemas, and run steps), `fields.json` (class, dimensions, unit, kinematic `p`, internal default, per-role defaults, and `bcByRole`: what an inlet, outlet, opening, or wall may take, and its default, which may depend on the options), `bcTypes.json` (parameters, field kinds, roles, `constrains` for the checks, `requires` such as RANS for wall functions, render templates; constraint types are applied automatically), `bcPresets.json` (velocity inlet, pressure inlet and outlet, opening, wall: a patch's role and every field's condition from one to three inputs), `addons.json` (passive scalar, MRF, porosity: what they apply to, cell zones they need, fields they add, entries for a symbolic target file), `materials.json` (kinds and the starter set: Air, Water, Aluminium, Copper, Steel), and `selectors.schema.json`. All share `common.schema.json`'s parameter format (key, type, default, unit, level `basic`/`advanced`/`expert`, enum, min, max, `visibleIf`, `filterBySolverTag`). `JsonSchema` is the subset of JSON Schema they use; keys starting with `_` (`"_todo": "verify"`) are notes, which `Catalog::todos` and `SolverRegistry::todos` list. Fork names and keywords stay in the fork adapter: catalogs use symbolic ones (`@scalarTransport.D`, `@libs`, target `fvModels`).
- **Scope tree and values** (`scope/`): `CaseSetup` is the project's physics: a `ScopeTree` (regions with their patches and collection items; addons are the collection `addons.<id>`, initialization items `initialization`), a `ValueStore` of every setting by scope path (`ScopePath.h`: `case/time/endTime`, `regions/<r>/modules/turbulence/model`, `regions/<r>/patches/<p>/U/type`, `regions/<r>/phases/water/material`, `regions/<r>/pairs/phases/air+water/sigma`, `interfaces/<a>_to_<b>/T/value`), the user's materials, and each run step's hash when it last completed. **Dormant values**: the store keeps everything; the interpreter says which paths the current solver uses (`EffectiveCase::applies`), the rest are ignored and hidden, and a solver that uses them again finds them, so switching solvers loses nothing. Deleting an item deletes its values.
- **`BlueprintInterpreter`** makes an `EffectiveCase` of a solver and a `CaseSetup`: the regions it accepts, each with its modules, effective options and facet tags, material, collections with their items, materials, and pairs, addons, fields (from modules, options, collections, and addons, less those replaced), patches with their role and every field's condition (set, or the role's default, with every parameter filled), interfaces (`<a>_to_<b>`; from the split mesh's patches, or every pair that couples before), and initialization items. Its issues: counts outside min and max, a missing material, an addon needing a cell zone, a patch without a role, an inlet fixing both velocity and pressure (warning), no patch fixing the pressure (warning: pRefCell), a condition whose `requires` fails (a RANS wall function with LES). A wall function under laminar flow cannot arise: laminar flow has no turbulence fields, so it is dormant. `applyPreset` writes a preset into the store.
- **Layouts** (`ICaseLayout.h`, `CaseLayouts.h/cpp`): every file is named logically (`CaseFile::fvSolution()`, a fork name) and placed by `pathFor(file, region)`: `system/fluid/fvSolution`, `0/heater/T` in a multi-region case. `CaseLayoutTest` checks that no other code in `solvers/` spells a case path.
- **Families** (`SolverBase`, `SolverFamilies.h`): `SolverBase` interprets, validates, and generates in order: `controlDict` (with Foundation's `regionSolvers`), `decomposeParDict` (per region too), `regionProperties` (ESI), the `fvSchemes` and `fvSolution` skeletons, the modules' entries, the addons' (`DictTemplate`), every `0/` file (`FieldWriter`, from `bcTypes.json`'s render rules), `setFieldsDict` and `topoSetDict` (`InitializationWriter`, from `Selector`s), then the family's algorithm. `SegregatedSolver` writes SIMPLE or PISO/PIMPLE without replacing a module's choices (`setDefault`), a residual and a relaxation factor for each equation apart, and pRefCell when no patch fixes p. The steady defaults are those of a pipe case that converges where pitzDaily's crashed: bounded upwind convection (and as `divSchemes`' default), GAMG for p (relTol 0.01, with its agglomeration settings), PBiCGStab with DILU for U and each turbulence field, one entry each, SIMPLEC with one non-orthogonal corrector, every residual 1e-4, and relaxation p 0.75 (a field), U 0.75, turbulence 0.5; a transient solver keeps linear upwind and limited linear, and `divSchemes` `default none`. `MultiRegionSolver`'s numerics are not implemented yet. `generate` writes nothing if anything is an error; `preview` keeps what it could write, for looking at only.
- **Modules** (`IPhysicsModule`, `modules/`, `ModuleContext`): they only write dictionary entries. `incompressibleFlow` (the region material's ν, its schemes and solvers), `turbulence`, `rheology` (Newtonian), `gravity` (`constant/g`; z is up, so `(0 0 -9.81)` by default), and `vof` (two phases: ESI's `transportProperties` or Foundation's `phaseProperties` and `physicalProperties.<phase>`, sigma, MULES) are complete. `compressibleFlow`, `energy`, `solidEnergy`, `driftFlux`, `multiphaseEuler`, VoF with more than two phases, and non-Newtonian models return "not implemented yet".
- **Numerics overrides** (`NumericsOverrides.h/cpp`, `catalog/numerics.json`): the user's changes to generated numerics, as values at `regions/<r>/numerics/<fvSchemes|fvSolution>/<dictionary path>/<key>`, a null removing the entry. `SolverBase::write` applies them before the family's algorithm (so PIMPLE's Final solvers copy them) and again after. One applies only where its dictionary exists, and in a dictionary of terms or fields (schemes, `solvers`, `residualControl`, relaxation) only to an entry the solver wrote, so a scheme for omega waits, dormant, while the model is laminar. `numerics.json` holds the Numerics tab's choices: schemes per dictionary, linear-solver presets for symmetric (pressure) and asymmetric equations, and each algorithm's controls.
- **Operating conditions**: `regions/<r>/operating/pRefCell`, `pRefPoint` (written instead of the cell when set), and `pRefValue`, used when no patch fixes p or p_rgh.
- **Monitors and post-processing** (addons of `addons.json`, each a `controlDict/functions` entry): `probes` (`probeLocations` in both forks), `slice` (a `surfaces` cutting plane written as VTK: ESI's `cuttingPlane` with `pointAndNormalDict`, Foundation's `cutPlane` with `point` and `normal`, through `@cutPlane.*`), `forces` (patches, rhoInf, CofR), and `pressurePa` (the `pressure` function object, `static(p)` = rhoInf p: ESI's `mode static` with `pRef`, Foundation's `calcTotal no; calcCoeff no`, which reads no `pRef` for static pressure), all with `libs ("lib….so")`, which both forks read. Kinematic-pressure ones apply to incompressible single-phase solvers. A density parameter defaults to the region material's (`${materialRho}`). Templates may hold lists of dictionaries (`[ { "_keyword": ... } ]`), as `surfaces ( name { ... } );` needs for Foundation; adapter keywords may name a sub-dictionary (`pointAndNormalDict/basePoint`). Checked by running pitzDaily with every one on v2606 and 12 (`CaseSliceInstallTest`).
- **Steps** (`StepPipeline`): from the blueprint, initialization (`setFields` only with items), addons (`topoSet` for a zone made from a selector), and the family, ordered by stage (`mesh` < `patches` < `zones` < `regions` < `init` < `decompose` < `solve` < `post`), with `-allRegions` and `-region` in a multi-region case. Each step's inputs are hashed from the files it reads; a changed input makes it and every later step stale (`states`, `markDone`). The mesh stage is listed for its state only: `MeshWorkflow` runs meshing. Commands are for `FoamJobRunner`.
- **`PhysicsSetup`** (`src/cfdengine/PhysicsSetup.h/cpp`) reaches QML: the facet queries, `solverInfo`, `regionValues` and `setRegionValue` (the first region's options as `"<module>.<setting>"`, and ν as its material's, copied into a user material when changed), the scope facade: `scopes`, `fields`, `allowedBcs`, `value`, `setValue`, `isDormant`, `dormantPaths`, `applyPreset`, `addItem`, `removeItem`, `issues`, and the panels' views (`PhysicsSetupViews.cpp`): `regionView` (module options, material, fields, patches with each field's condition and parameters, presets, collections, addons with their instances, initialization items, operating conditions, issues; each value with its catalog description and scope path), `numerics` (the generated fvSchemes and fvSolution with `numerics.json`'s choices and which are overridden), `setLinearSolver`, `materials`, `setMaterialProperty`, and `runControls`. Choosing a solver gives regions with none a starter material of their kind, and a single region the solver's region type (laplacianFoam: solid); it changes no setting. The first region's patches follow the mesh (`syncPatches`, from `MeshWorkflow::meshPatchNames` and `patchTypes` on `meshReady` and on opening), taking a role from their type.
- **Generated so far**: `simpleFoam` (ESI and Foundation, laminar or RANS, with passive scalars) and `interFoam` (two phases, laminar or RANS, with `setFields`), each verified by running it on the tutorial's mesh (`SolverRegistryInstallTest`, `CaseSliceInstallTest`: pitzDaily, and damBreak through setFields and the solver, on v2606 and 12). `chtMultiRegionSimpleFoam`'s structure (layout, regions, interfaces, coupled T, splitMeshRegions) is checked by `preview`; its physics is not written. `SimulationRunner` writes and runs them from the UI (see [Running](#running-a-case-simulationrunner-solverlogparser-residualplot)).

### Undo and export (`src/cfdengine/history/`)

**Every action of the Geometry and Meshing tabs is an `Operation`, and `History` can undo the newest.** Settings (levels, the domain, cfMesh fields), checks, and switching the meshing method are not operations.

- **`Operation`** (`Operation.h`, one subclass per kind in `Operations.h/cpp`): its kind and parameters (JSON, so the history survives reopening), a label for "Undo <label>", the tab and section to show after undoing it, what its snapshot keeps (paths in the `.foam` document such as `stlPatches/<id>` or `snappyHexMesh/location`, and project files or directories copied, or moved for those it deletes), `afterRestore` (the mesh rules), `undoWarning`, and, for export, its `chain`, `resetsChain`, `supersedes`, and `reproducible`. Add a kind there and in `Operation::create`.
- **`Snapshot`**: `<project>/.ryujin/history/<seq>/`, the document entries and the files (`copied`, `moved`, or `absent`, which undoing deletes). Undoing restores only the document paths the operation names, so settings edited after it stay.
- **`History`**: `run(op, action)` for a synchronous operation (a refused one is rolled back and dropped); `begin(op)` / `end(op, succeeded, changed)` for one whose jobs end later (`MeshWorkflow::beginOperation` / `endOperation`); a failed one that changed nothing is dropped, one that did (a failed snappyHexMesh leaves a block) stays, "(failed)". It records each command `FoamJobRunner::started` reports, with the contents of the case's `system/` then, by hash, in `files/`. Undo is linear, refused while a job runs or `MeshWorkflow` is busy, and asks first for an operation with an `undoWarning`. The newest 30 keep snapshots (`kLimit`); older ones are dropped unless export still needs their commands. `undone(operation)` reaches `MeshWorkflow::reloadAfterUndo` (mesh, patches, feature edges) and then `Main.qml`, which reloads the STLs and shows the operation's section; undoing a fluid domain reopens Fluid Domain on the part with the settings it ran with.
- **What undoing does**: an import removes the STL (or brings back the one it replaced); STL edits, renames, and patch changes bring back the file and `stlPatches`; a fluid domain removes the new STL and lists the part again, with its patches and location in mesh; blockMesh, cfMesh, and a Fluent import remove the mesh (as asked: a mesh is removed, not kept); a snappyHexMesh run puts back its `meshSteps/block` copy and `meshMethod` `blockMesh`; a snappy step puts back the step copies it replaced, and the latest one is the mesh; merge, delete, and improve bring back what they moved or copied; feature edges bring back `featureEdges/`; a rename of a mesh patch brings back the `boundary` files. Mesh operations also restore `system/`, `meshMethod`, `generatedFiles`, and `importedMesh`. `SolveOperation` (for Phase 4) asks, then deletes every time directory but 0.
- **Export for HPC** (`ProjectExport.h/cpp`, `qml/ExportDialog.qml`, File menu): writes `<folder>/<name>-hpc/` with `case/` (without the mesh unless included, `processor*`, `meshSteps/`, `logs/`, time directories, `.ryujin`), `geometry/` (the STLs as they are now: Geometry operations are not in Allrun, as some are not OpenFOAM's), `recorded/`, `Allrun`, `Allclean`, and `README.txt`. `Allrun` runs the commands of the effective operations: per chain (`mesh`, `featureEdges`, later `solve`), only those since the last that reset it, less those a later one supersedes (a snappy step run again), and failed ones are left out. Before a command whose `system/` file differs from the one it read, it copies that version from `recorded/` (separate snappy steps each read their own `snappyHexMeshDict`). Each command logs to `case/logs/NN-<program>.log`; parallel ones use `${MPIRUN:-mpirun -np}`. The dialog's Zip option (`exportProject(folder, includeMesh, zip)`) writes `<name>-hpc.zip` instead, from a folder staged beside it and removed: `ZipArchive` (deflate through `qCompress`, no tool, so also on Windows) keeps Unix permissions, so `Allrun` stays executable, and has no ZIP64, so over 4 GiB it refuses. "Include the mesh files" only decides whether `constant/polyMesh` and `processor*` are copied: `Allrun` always has every command, meshing too, so the mesh can be made elsewhere (finer, or without moving a large mesh); with the mesh included it says that its meshing commands replace it. A mesh made before the history, imported from a file, or with patches renamed in Ryujin cannot be remade: the dialog then ticks the box, and only the commands that cannot be repeated (such as `fluentMeshToFoam` of a file outside the project) are commented out.
- **Wordmark**: `Allrun`, `Allclean`, `README.txt`, and the header comment of every dictionary `DictRenderer` writes start with the Ryujin wordmark (`src/cfdengine/RyujinBanner.h`, from `icons/ryujin_logo.txt`), as `# ` comments in scripts and inside the `/* */` box in dictionaries; real blockMesh, snappyHexMesh, and the solvers read them (v2606, Foundation 12).
- **Not yet**: redo; undoing setting edits or Physics changes; a Save As keeps the history where the project file was.

### Running a case (`SimulationRunner`, `SolverLogParser`, `ResidualPlot`)

- **Following the settings** (`setAutoSync`, on in the app): shortly after each save of the project, the case is generated again and the files that changed are written, quietly and not as an undo operation. Errors in the setup, or a file edited outside Ryujin, stop it, and `caseStatus` says why; Write Case Only then asks before replacing the edit. Only files whose contents differ are ever written, and a write that changes nothing is no operation.
- **Writing** (`writeCase`, Write Case Only): generates with the fork adapter of the installation in use (`FoamJobRunner::environment`), refuses a case with errors (listing them), and asks through `OverwriteDialog` before replacing a file edited outside Ryujin, as meshing does. Meshing's placeholder `controlDict`, `fvSchemes`, and `fvSolution` count as Ryujin's (compared from `FoamFile` on, as their header has changed between versions; meshing now records their hashes). Each written file's hash goes into `generatedFiles`. Its write entries are the project's write settings (below). Writing is an undo operation (`WriteCaseOperation`: the files come back as they were).
- **Running** (`run`, Run and Continue): writes the case, then runs the step pipeline's steps after the mesh, one at a time through `FoamJobRunner`, serially: each patch's type in the mesh from its role (`foamDictionary constant/polyMesh/boundary -entry entry0/<patch>/type -set wall|patch|empty|symmetry...`, in both forks: meshing names patches without their roles, and wall functions need a wall), setFields or potentialFoam, then the solver. With `case/run/processors` above 1 (set when the project was created), `decomposePar -force` comes first, the solver runs with `-parallel` through MPI (`FoamJobRunner`'s processors, for a parallelizable command), and `reconstructPar` follows; `decomposeParDict` is `hierarchical` along x, in `hierarchicalCoeffs` with `order`, which Foundation 12 needs and v2606 reads (`SimulationRunnerInstallTest` runs pitzDaily on 2 processes on both). Each completed step is recorded with its inputs' hash (`markDone`), and the 0/ files a step sets are recorded as Ryujin's. controlDict always has `startFrom latestTime`, so a run outside Ryujin goes on from the last write too. From the start, earlier time directories and `postProcessing/` are deleted first (the UI asks), so the latest time is 0; Continue runs the solver alone from the latest time, then reconstructs a parallel run. The run is an undo operation (`SolveOperation`: undoing it asks, then deletes the solution). `postProcess` runs controlDict's function objects on the saved times (ESI's `<solver> -postProcess`, Foundation's `foamPostProcess -solver <module>`, `IForkAdapter::postProcessCommand`). `stop` cancels the job, and the run says where it stopped.
- **Residuals** (`SolverLogParser`, pure): each time step's initial residual of each equation (the first solve of a field in a step; Ux, Uy, Uz apart), the Courant number, `solution converged in`, `End`, and the text of a FOAM FATAL error, read from the output in pieces. The same for both forks (Foundation's time has its unit, `Time = 1s`); tested on real logs in `tests/logs/`. `ResidualPlot` (a `QQuickPaintedItem`, no new dependency) draws them on a log axis with a legend. A single-region case's controlDict has a `residuals` function object (ESI's `solverInfo`, Foundation's `residuals`, through the fork adapter's `residuals.type` keyword) over every field but nut and alphat; both forks write each component apart, in `postProcessing/residuals/<start>/`. `ResidualHistory` (`src/cfdengine/`) reads those files, each later start cutting the run before at its time, and `SimulationRunner::loadResidualHistory` seeds the parser with them: Continue plots on from the earlier runs (up to the time it starts from), keeping each field's colour, and its convergence message counts their steps too (`totalSteps`), and opening a project shows its runs' residuals. A run that converges says that falling residuals do not by themselves show the solution is right.

### Results (`ResultsView`, `VtkResults`, `VtkViewport::showResults`)

`ResultsView` lists the saved times (from `processor0` for a decomposed case) and opens `case.foam` in ParaView (`ConfigManager.paraviewPath`, or `paraview` on `PATH` when that is unset or no longer an executable; the path is trimmed, as one pasted from `which paraview` brought its newline and disabled the action), started through `TerminalLauncher::startDetached` without Ryujin's `QT_QUICK_CONTROLS_STYLE` or the AppImage's variables. `VtkViewport::showResults(request)` reads the time with `vtkOpenFOAMReader` (`vtkPOpenFOAMReader` when decomposed), with point data, on the viewport's worker (`buildResults` in `src/VtkResults.cpp`): the boundary patches (unless `surface` is false), iso-surfaces (`vtkContourFilter`; a vector's magnitude added for it), a cutting plane (`vtkCutter`), and streamlines of U (`vtkStreamTracer`, both directions, from a line of seeds). The plane and the streamlines each take a `colour` field (`ResultsColour`), falling back to the patches' field. Only the finished polydata enters the scene, in a `dispatch_async` lambda: coloured cool to warm (a component or the magnitude), one colour map and scalar bar per distinct field shown, the patches see-through when something inside them shows; every change reads the case again; the mesh's patches are hidden meanwhile, and `clearResults` brings them back. The newest request wins; `resultsShown` reports every field with its range. The VTK modules this needs (`FiltersFlowPaths`, `FiltersGeneral`, `RenderingAnnotation`) are in `find_package(VTK ...)` and in the CI scripts' module lists.

### Logger (`src/Logger.h/cpp`)

`Logger::info/warning/error(message)` emits formatted lines that `Application.cpp` connects to `ShellRunner::appendLog`, so they appear in the Console. It is safe from any thread, including VTK lambdas. Use it for user-relevant events such as project and import activity. Messages logged before QML first creates `ShellRunner` are lost.

### VTK rendering (`src/VtkViewport.h/cpp`, `src/Application.cpp`)

- **Threading**: all VTK mutations must happen on the render thread, in `initializeVTK` or a `dispatch_async` lambda. Do not touch VTK objects directly from GUI-thread code. **A lambda is not background work**: `QQuickVTKItem` runs them in Qt Quick's sync step, with the GUI thread blocked, so anything slow (reading a file, filters over a large surface) goes on a worker first, and only the result is put in the scene by a lambda. Dispatching schedules the next frame, so a lambda need not call `Render()`, which would render once more while the GUI waits.
- **OpenGL**: `Application::setupGraphicsApi()` forces the OpenGL RHI and sets `QVTKRenderWindowAdapter::defaultFormat()` before `QGuiApplication` is created. VTK requires this; keep the order.
- **Project geometry**: `importStl` is a new import and emits `stlImported` only once the file has been read, so only valid STLs reach the project. `showProjectStl` loads a stored file and `clearActors` empties the scene; `Main.qml` uses both whenever a project opens or is created. Both read on a worker (`m_loadPool`, `readStlForScene`: the reader, the per-part surface, the sharp edges, and a `vtkCellLocator`), and `finishStlLoad` puts the result in the scene, so a 13 MB STL no longer stops the window. Loads finish in any order: each id's newest wins, and `clearActors`, `removeActor`, and `renameActor` forget or move the ones under way (`m_loading`). Visibility and opacity set for an STL still being read are kept for it (`laterDisplay`). The locator serves point picking and part selection.
- **Block preview**: `setBlockPreview` draws non-pickable boundary faces in their patch type's colour, labels, block edges, and division lines, and `setBlockPreviewVisible` shows or hides them. `loadMesh` removes them. It also draws a pickable arrow on each side: dragging one emits `blockFaceDragged`, and `Main.qml` passes it to `MeshWorkflow::moveFace`, which rounds the position and stops it short of the opposite side. The move comes back as a new preview, so the arrow is rebuilt while it is dragged. The style tracks the side by index, not by actor. Qt sends moves faster than a large scene renders, so `queueDrag` passes the GUI only the newest position of each batch, and `setBlockPreview` draws only the newest preview asked for; dragging the location's arrows goes through `queueDrag` too.
- **Mesh**: `loadMesh(caseDirectory)` reads `case.foam` with `vtkOpenFOAMReader` on a worker (`m_loadPool`, `readMeshForScene`), only the boundary patches: no internal mesh, zones, or fields, which nothing here shows (on a 12M-cell ASCII mesh, 18 s and 2.2 GB instead of 26 s and 3.3 GB). The cell count comes from `PolyMeshFiles::caseCells` (`src/cfdengine/PolyMeshFiles.h/cpp`): owner's `nCells` note, or one more than the highest label in owner for cfMesh, which writes none (ASCII or binary, 32- or 64-bit labels). `finishMeshLoad` then puts one see-through, non-pickable actor per patch in the scene, replacing the mesh shown until then and the block preview. These live in `meshPatches`, apart from `actors`, so they are not listed as geometry or used for bounds. The newest load wins; `clearMesh` and `setBlockPreview` drop one under way, as they would have replaced it. `setMeshPatchVisible` shows or hides a patch; `meshLoaded` (or `meshLoadFailed`) reports cells and patches. Opening a project loads its mesh if it has one.
- **Load progress** (`qml/LoadProgress.qml`, above the tray): `loading`, `loadProgress`, `loadTitle`, and `loadDetail` cover every STL and mesh being read. Reading is the first 90% of each load, by the bytes its thread has read (`ReadCounter`, `src/ReadCounter.h/cpp`: `/proc/self/task/<id>/io` on Linux, the process's count on Windows, unknown elsewhere, which shows a sweeping bar) against the files' size; the worker names each step after that. Several loads count by their size. VTK's own progress events are no use here: the OpenFOAM reader reports 0 until it is done.
- **Backdrop**: a second renderer in layer 0 draws the background, a grid on z = 0 that fades out, and the x, y, and z lines through the origin, bright in their positive direction. It has its own camera, copied from the scene's before each render, so these neither count towards fitting the view nor are clipped to the scene's depth; `updateBackdrop` picks round spacing from the scene's reach. They are behind everything in the scene, so geometry below z = 0 still covers the grid.
- **Display options**: `setGeometryVisible` and `setMeshVisible` act on top of each actor's and patch's own visibility. `setGeometryStyle` is `solid` (no lighting), `shaded` (the default), or `wireframe`; `setMeshStyle` also has `transparent`, the default for a mesh. Each is a property on the GUI thread and a value in `MyVtkData` on the render thread, and new actors follow them. Each STL also has an actor for its sharp edges (`vtkFeatureEdges`, 30 degrees), hidden in wireframe and while faded.
- **Tray** (`qml/ViewportTray.qml`, `TrayButton`, `TrayMenuRow`, `icons/view-*.svg`): what a left drag does (`setMouseMode`: rotate, pan, zoom; selecting by a click still works in each), `fitView`, Home, the visual style, which sets both the geometry and the mesh, and Display: `setGridVisible` and `setOrthographic`, on by default, which keep the scene about the same size when switched. Colours follow the theme (`Style.view*`). None of these are saved.
- **Context menu** (`qml/ViewportMenu.qml`): opened by a passive `TapHandler` on the viewport, so VTK still receives right drags, which zoom, as middle drags pan. A rounded card in the view's colours (`ViewMenu`, rows of `ViewMenuItem`: icon, label, key, a check or a submenu's arrow; `ViewMenuSeparator`): Create Patch… and Remove Selection (clears the selected parts, `icons/select-clear.svg`); Pan, Zoom, and Orbit (what a left drag does, as the tray) with Fit and Home View; Geometry and Mesh (show and style, the `meshViews`) and View From (the camera presets) as submenus; and Undo, through `WorkspaceArea.undoRequested` to `Main.undo`.
- **Per-STL display**: `setActorVisible` and `setActorOpacity` last for the session. Reloading a file keeps them, and `renameActor` carries them over.
- **Actors**: `importStl`, `addActor`, `removeActor`, `setActorVisible`, and `requestActorList` manage actors by string id and emit `actorListChanged(ids)`. `ReadSTL` uses the file's base name as the id. Actor state lives in `MyVtkData`.
- **Camera**: z is up, starting along a diagonal. `setCameraView` accepts `home` (that diagonal) and the menu's presets (`front` from -y, `back`, `left`, `right`, `top` from +z, `bottom`), and `viewFrom(axis)` looks from any side. A 16 ms GUI-thread `QTimer` turns the camera around the focal point by the shortest rotation, interpolates distance, focal point, and parallel scale over 30 steps with smoothstep easing, and pushes each frame through `dispatch_async`. `viewDirection` and `viewUp` report the camera after each render, for `qml/ViewGizmo.qml`, whose axis ends call `viewFrom` and whose button goes to the home view. Queued calls sent to the `QQuickVTKItem` itself are not delivered, so they go through `m_cameraTimer`.
- **Picking**: `MouseInteractorHighLightActor` highlights the actor under a left click, except a preview arrow, which it drags instead of turning the camera. Selection is not exposed to QML. While `setPointPicking` names an STL, a click picks a point on it instead (see [Fluid domain](#fluid-domain-fluiddomain-meshworkflowextractfluiddomain-qmlfluiddomainpanelqml)).

### Styling

`Style.qml` is a QML singleton (`qml/qmldir`, `QT_QML_SINGLETON_TYPE`) that maps `ConfigManager.theme` to a palette: `ryujin-dark` (the default) or `ryujin-light`. Any other saved name, from an older version, is dark. The 3D view follows it: `WorkspaceArea` calls `VtkViewport::setLightTheme`, which sets the backdrop (flat dark, or a light gradient), the grid's colour, the block preview's labels and lines, and the results legend from `ViewPalette` in `VtkViewport.cpp`, and the tray, gizmo, and labels over the view take `Style.view*`, which differ per theme. `Main.qml` sets the window's `palette`, so Fusion controls follow the theme; `PreferencesDialog` and `AboutDialog` are separate windows and do not inherit it. `AppButton`, `AppCheckBox`, `SectionTitle`, and `AdvancedSection` are the panels' controls. Fonts are the system's: IBM Plex, which the mockup names, is not bundled.

### Packaging (`packaging/`, `.github/workflows/build.yml`)

Packages ship Qt, VTK, the OpenFOAM programs in `OPENFOAM_PROGRAMS` / `$OpenFoamPrograms` with all of OpenFOAM's libraries, and MPI, and fluidx is compiled in. The scripts follow the sibling project `tunneltest1`. **Add a program to both lists when the app starts running it.** Likewise, a VTK module added to `find_package(VTK ...)` must be added to `modules` in `packaging/ci/install-deps.sh` and `install-deps-windows.ps1`, which build VTK with only those; the Linux script stops with the missing module's name, even when VTK comes from the cache. The solvers Ryujin runs and their tools are listed (`simpleFoam`, `pimpleFoam`, `pisoFoam`, `icoFoam`, `interFoam`, `setFields`, `potentialFoam`, `topoSet`, `foamDictionary`), and both scripts fail if the function objects' libraries (`fieldFunctionObjects`, `sampling`, `forces`, `solverFunctionObjects`) are missing from the bundle.

- **Linux** (`package-linux.sh`, Open MPI from `build-openmpi.sh`): an AppImage and a tar.gz. The bundled OpenFOAM is the newest in `/usr/lib/openfoam`, which is v2606, so it includes cfMesh's programs (`cartesianMesh`, `tetMesh`, `pMesh`, `improveMeshQuality`, `surfaceFeatureEdges`, `checkSurfaceMesh`, `FMSToVTK`), whose library is in `libmeshLibrary.so`. OpenFOAM is in `usr/openfoam`; its `etc/bashrc` is edited to find its own directory, and `prefs.sys-openmpi` points at `usr/openmpi`. The script checks that libraries resolve inside the bundle or to host libraries, then meshes a test case and checks it on 2 MPI processes. Packages need a glibc at least as new as the build machine's.
- **Windows** (`package-windows.ps1`, `windows/ryujin.iss`): an Inno Setup installer with OpenCFD's MinGW build and MS-MPI, unpacked from OpenCFD's installer by `ci/install-deps-windows.ps1`. **Nothing for Windows has been built or run yet**: not the app, these scripts, or the installer.
- **Release**: pushing a tag `v<version>` matching `version` in `qml/AboutDialog.qml` builds both on GitHub and publishes a release. "Run workflow" in the Actions tab builds without releasing.
- **Style**: `Application.cpp` sets the Fusion Qt Quick Controls style, which nothing imports by name, so the scripts fail if it is not in the package.

### Tests

Tests run against real processes. `tests/FakeFoamInstall.h` builds a temporary installation with a real `bashrc` and real scripts, for tests of `FoamEnvironment`, the fork adapters, `FoamJobRunner`, and `ConfigManager`. `ProjectManagerTest.cpp` and `MeshWorkflowTest.cpp` use real files. The `*InstallTest` tests, which run the real `blockMesh` and `checkMesh`, are skipped unless `RYUJIN_TEST_BASHRC` points at an installed OpenFOAM's `etc/bashrc`; the Foundation one also needs `RYUJIN_TEST_FOUNDATION_BASHRC` (11 or later). `CatalogTest.cpp` checks `solvers.json` and every catalog against their schemas and each other; `SolverRegistryTest.cpp` the tag tables, blueprints, and pitzDaily; `BlueprintInterpreterTest`, `CaseSetupTest` (migration, lossless solver switching), `CaseLayoutTest`, `StepPipelineTest`, and `CaseSliceTest` (simpleFoam with a passive scalar, interFoam's damBreak, CHT's structure) the rest, on cases from `tests/SolverCases.h`. `CaseSliceInstallTest` runs the first two with a real installation, on ESI and Foundation, with every monitor, Pa output, and an overridden scheme. `NumericsOverridesTest` (overrides, operating conditions, monitors per fork), `PhysicsSetupTest` (the panels' views), `SolverLogParserTest` (real logs), `SimulationRunnerTest` (writing, overwrite prompts, a run, stop, failure, undo, with fake programs; `SimulationRunnerInstallTest` runs pitzDaily from a project on v2606 and 12), and `ResultsViewTest` cover the GUI's backend; `VtkResults` has no automated test, as tests link no VTK. `HistoryTest` undoes each kind of operation on real files with fake programs (`tests/HistoryFixture.h`), and `ProjectExportTest` runs an exported `Allrun` with them; `ProjectExportInstallTest` does so with a real installation. QML, `VtkViewport`, and `ReadSTL` have no automated tests.

## Status

### Working

- A welcome screen at start and from `File → Welcome Screen`: a new project by name in a configurable folder (default `~/Ryujin-Projects`), and previous projects shown with a screenshot of their view.
- Creating projects with an OpenFOAM case skeleton (`File → New Project` goes to the welcome screen), and opening, saving, and "Save As" for `.foam` files.
- Running an OpenFOAM program in a case with job states, cancellation, a log file, and Console output. `Check OpenFOAM` in the Help menu runs `blockMesh -help` this way.
- STL import into the project's `geometry/` folder, reloaded on open, with Console logging, and the Geometry tab's actor list (show, hide, remove).
- `snappyHexMesh` around the project's STLs, with surface checks, refinement levels, feature edges, a refinement box, layers, location in mesh, and warnings for meshes that passed but are wrong. It runs in one go or step by step with each step's mesh displayable, on one or several MPI processes, with the mesh reconstructed or left decomposed.
- cfMesh (serial) as the Meshing tab's method, on an OpenFOAM that ships `cartesianMesh`: `cartesianMesh`, `tetMesh`, and `pMesh` on closed STL surfaces that become patches, all of cfMesh's meshDict sections, `improveMeshQuality`, feature edges shown in the view, a closure report on import, and a checked mesh (`MeshWorkflow`; the real-install tests `CfMeshInstallTest` run each method, the improvement, and the feature edges on v2606).
- Deleting any mesh from the Mesh Quality section.
- A right-click menu in the viewport: geometry and mesh visibility and style, which mesh to show, and camera views.
- Rectangular meshing: domain autosized around an STL, editable bounds, divisions, grading, and patch names, a live preview of boundaries and divisions, `blockMesh`, `checkMesh` diagnostics, mesh display with per-patch visibility, and a prompt before replacing an edited `blockMeshDict`.
- Scaling, translating, rotating, splitting by angle, renaming, checking, cleaning (`surfaceClean`), and subsetting by a box (`surfaceSubset`) an STL with OpenFOAM's tools, and hiding it or making it transparent, from a menu on its row in the Geometry tab.
- Extracting the fluid domain of a solid part STL with fluidx: seed and rims picked through the part, a closed STL of walls and capped openings added to the project in place of the part, and snappyHexMesh's location set inside it. A valve meshed inside with snappyHexMesh on v2606 from the GUI.
- Refinement levels and boundary layers for each patch, from Meshing's Patches section.
- Selecting an STL's surfaces in the viewport and naming them as a patch, with a type from the name, written to `constant/triSurface`, saved in the project, and used by `snappyHexMesh`.
- Importing an ASCII Fluent mesh in the Meshing tab, which disables the other mesh methods until it is removed.
- Shortcuts: Ctrl+N, Ctrl+O, Ctrl+S, and Ctrl+I (import STL), shown in the File menu, and Ctrl+K (search commands), shown in the search box.
- VTK viewport: a dark view with a grid and origin axes, a tray for left-drag mode, fit, home, visual style, grid, and projection, picking highlight, animated camera presets, and an orientation gizmo.
- Preferences: theme, shipped or installed OpenFOAM, install selection and validation (broken, incomplete, and unsupported are reported separately), ParaView path.
- Linux packages (AppImage, tar.gz) with OpenFOAM and Open MPI. Windows packaging exists but is untested.
- Asynchronous shell commands and Console output, including abort.
- Setting up a solver's case in the GUI: turbulence, material, gravity, the reference pressure, each patch's role and conditions with presets, initial values and setFields regions, discretization, linear solvers, the SIMPLE/PIMPLE controls, residual criteria, relaxation, run controls, probes, slices, forces, and pressure in Pa, all in the ribbon and the project tree.
- Writing the case (hash-protected, undoable) and running it: patch types from roles, setFields, the solver, serially or on the processes chosen when the project was created (decomposePar, MPI, reconstructPar), with step states, Stop, Continue, and a live residual plot; simpleFoam and interFoam on v2606 and Foundation 12.
- Results in the view: a field on the patches with a legend, isosurfaces, a contour plane and streamlines each coloured by a field of its own, the streamlines' seed line, each listed in the project tree with its visibility; and Open in ParaView.
- Undo (Ctrl+Z, the title bar, the File menu) of every Geometry and Meshing operation, kept with the project, and Export for HPC: the case, the final STLs, and an `Allrun` of the commands Ryujin ran (`HistoryTest`, `ProjectExportTest`; `ProjectExportInstallTest` remakes a separately stepped snappy mesh from the export on v2606 with the same cell count).

### Stubbed or incomplete

- **cfMesh**: serial only. Not yet: parallel runs, feature edges as meshing input, `coordinateSystem` for shapes, and the add buttons for object, surface, and edge refinements, patch and subset cell sizes, anisotropic sources, cell-retention patch lists, and renamed patches (their panels say "Not implemented yet"). Not in the Windows package: cfMesh's programs are not in its program list, as the Windows OpenFOAM build has not been checked for them.
- **Solver setup**: Physics, Boundary Conditions, Numerics, and Run edit everything a single-region case has. Not yet: CSV and expression Function1 values (refused), editing the energy and multi-region settings, changing the process counts after a project is created, a mesh-aware decomposition, a viewport gizmo for setFields regions, slices, and seed lines, and saving the Results tab's settings.
- **Solver cases**: `simpleFoam` (with passive scalars, monitors, Pa output) and `interFoam` (two phases, `setFields`) generate complete cases on ESI and Foundation, and run from the UI (`SimulationRunnerInstallTest` runs pitzDaily from a project on v2606 and 12); multi-region solvers have their structure but not their physics, and other solvers stop at "not implemented yet". Residuals are plotted; other monitored quantities (probes, forces) are written to `postProcessing/` but not yet plotted.
- **Multi-region meshes**: meshing makes no named cell zones and has one `locationInMesh`, so `splitMeshRegions -cellZones` has nothing to split; a CHT case needs a mesh made elsewhere.
- **Meshing**: the `checkMesh` report is not saved. `Check` does not say when the mesh on disk is older than the settings shown.
- **Older projects**: `.foam` files without `caseDirectory` have no way to get a case.
- **Frameless window**: moving and resizing through `startSystemMove` and `startSystemResize` depend on the window system, and the test display has none.
- **Importing meshes**: a 2-D Fluent mesh imports as one cell thick, the converter's default, with an `empty` front and back patch; there is no thickness option (`-2D`). Binary files and polyhedral meshes (`fluent3DMeshToFoam`) are not handled. Cell zones are not kept. Patch names and types come from the file as `fluentMeshToFoam` sets them.
- **`.foam` contents**: `version`, `name`, `solver`, `caseDirectory`, `blockMesh`, `importedMesh`, `generatedFiles`, `geometry`, `stlPatches`, and timestamps.
- **STL patches**: nothing reads the types beyond the mesh until Phase 3's boundary conditions. There is no way to select by box.

### Legacy or unused

- `CurrentProject`, `ProjectViewItemModel`, and `TreeItem.qml`: remove once nothing depends on them.
- `third-party/CMakeLists.txt` has a stale comment about the old QQuickVtkItem library.

### Not implemented

Case generation beyond simpleFoam, interFoam, and their families' single-region solvers, case import, plots of probes and forces, time animation of results, and validation of field coverage against the mesh's real patches beyond the roles.

### Known issues

- **Blocking work**: validation sources `bashrc` when a path is set, and `FoamJobRunner` captures the environment on its first run, all on the GUI thread. `showFeatureEdges` reads on the render thread inside `dispatch_async`, which blocks the GUI thread too; STLs and meshes are read on a worker instead. Putting a large mesh in the scene still holds the window while its first frame draws, and its edge lines make a dense mesh look solid black. Changing an STL's patches still reads or writes the whole file on the GUI thread (`withRest`, `writeStlWithPatches`, `removeEmptyStlSolids`).
- **No unsaved-changes prompt** when opening or creating a project over a modified one.
- **cfMesh's owner file has no `nCells` note**, which the other meshers write and `MeshWorkflow::totalMeshCells` reads. The cell count therefore comes from `checkMesh` for cfMesh meshes.
- **Snappy install tests fail in a full run** on v2606 with `Failed initializing opal: -1` (`SnappyMeshesAroundARealStlAndReportsWhatGoesWrong`, `PatchesOfAnStlAreRealPatchesInTheMeshAndTheSurfaceStaysClosed`), and pass when run alone. The same two fail on the commit before cfMesh, so this is not from cfMesh.
- **Parallel in the package**: shipped Open MPI is tested by the Linux packaging script's `checkMesh` only. Parallel `snappyHexMesh` was run with installed OpenFOAM, and has not been run from a package. `mpiexec` on Windows has never been run.

## Product direction

*This section describes intended behavior, not current behavior.*

Ryujin serves both beginners and experienced OpenFOAM users through **one application, one underlying simulation model, and two complementary workflows**:

- **Guided setup**: asks engineering-oriented questions about the physical problem, recommends compatible models and settings, explains choices in context, and validates the configuration.
- **Manual setup**: gives direct control of the solver, physics models, numerical schemes, boundary conditions, and dictionaries, including imported cases and expert overrides.

Both physics-first and solver-first paths use the same domain model, validation system, and case-generation pipeline. Use progressive disclosure and contextual expansion. Do not build two independent applications or rely only on a global basic/advanced mode.

Project setup and solver selection belong in the main UI, not a separate startup screen. Release packages ship OpenFOAM, and Preferences can switch to an installed one on Linux.

The first product milestone is the `simpleFoam` workflow in the [Development plan](#development-plan). Keep work on that path unless asked otherwise.

## Intended architecture

*None of these layers exists yet except the VTK threading pattern and basic process execution. Apply these principles to new code. The plan below builds only as much of them as the `simpleFoam` workflow needs.*

| Layer | Responsibility |
|---|---|
| QML presentation | Display and interaction only |
| C++ domain model | Simulation state, physics, boundary conditions, numerics, validation, execution state |
| Capability registry | Declarative solver and physics knowledge |
| Case import/export | Reading and writing OpenFOAM case directories |
| Process execution and monitoring | Running tools, parsing output, diagnostics |
| VTK visualization | Rendering, on the render thread |

- **Typed C++ domain model**: simulation state and rules belong in C++, not QML.
- **Separate intent from implementation**: represent the user's physical intent separately from the chosen OpenFOAM solver, runtime models, and backend-specific configuration.
- **Declarative capability registry**: describe solver and physics capabilities, supported OpenFOAM distributions and versions, governing equations, required fields, model compatibility, boundary-condition requirements, numerical constraints, templates, validation rules, and execution plans.
- **Extensible solver support**: start with existing OpenFOAM executables and supported runtime models. Do not design the first release around compiling a new solver per physics combination; generated or compiled solvers are a possible later extension.
- **Case portability**: Ryujin's `.foam` project metadata stays distinct from the OpenFOAM case directory (`system/`, `constant/`, time directories). Cases must keep working with ordinary OpenFOAM tools and workflows.
- **Safe editing**: preserve unknown dictionary entries, custom configuration, and user-authored values wherever possible. Never silently overwrite manual edits when changing models or regenerating files. Make destructive changes explicit and explain the consequences.
- **Layered validation**: distinguish errors, warnings, and informational recommendations. Passing static validation does not establish numerical convergence or physical correctness, and the UI must not imply that it does.
- **Execution monitoring**: plan for process status, stdout and stderr, residual histories, continuity errors, engineering quantities, Courant numbers, mesh-quality indicators, and crash diagnostics. Residual reduction alone is not proof of convergence.
- **VTK threading**: keep the `initializeVTK`/`dispatch_async` pattern and the OpenGL initialization described above.
- **Licensing and distribution**: packages ship OpenFOAM (GPL-3.0) and MPI with their license files in `usr/share/licenses` or `licenses`, and the Windows installer shows the MS-MPI terms. Recheck the licenses whenever what is shipped changes.

### Existing sketches

The `README.md` TODO list names early ideas: `FoamEnvironment`, `IFoamVariant` (now `IForkAdapter`), `DictRenderer`, `CaseParams`, `ISolverPlugin`, `CaseManager`, `ToolchainManager`. `FoamEnvironment`, `IForkAdapter`, and `DictRenderer` are implemented. `ISolverPlugin` is reserved for adding solver families and physics modules, never built-in solvers, which are data in `solvers.json`.

## Intended case-management architecture

*The project layout and the Phase 0 components exist, as described under [Current implementation](#current-implementation). The rest is planned, and those class names are suggestions.*

### Project and case layout

```
<project>/
├── <name>.foam          Ryujin metadata (JSON): solver, case path, STL references, model settings
├── geometry/            Imported STL files; not part of the case
└── case/                A standard OpenFOAM case, usable without Ryujin
    ├── 0/               U, p, and turbulence fields when required
    ├── constant/        triSurface/, polyMesh/, and physical and turbulence dictionaries
    ├── system/          controlDict, fvSchemes, fvSolution, blockMeshDict, snappyHexMeshDict
    ├── logs/            One log per run, kept with the case
    └── case.foam        Empty marker for vtkOpenFOAMReader and ParaView
```

Ryujin's JSON `.foam` file must stay outside the case directory. Store the case path relative to it, so the project folder can be moved. The empty marker inside the case is a different file with a different purpose.

### Planned components

| Component | Responsibility | State |
|---|---|---|
| `FoamEnvironment` | Installation, environment, program paths | Exists |
| `IForkAdapter` | Distribution and version differences: file names, utility names, keywords | Exists; ESI and Foundation 11+ |
| `SolverRegistry`, blueprints, families, physics modules | Solvers from `solvers.json`, the shape of their cases, composed of modules | Exist; `simpleFoam` and `interFoam` generate complete cases |
| `Catalog`, `BlueprintInterpreter`, `CaseSetup` | Physics as data, the case a solver makes of the project's settings, settings by scope with dormant values | Exist |
| `CaseModel` | Typed state: domain, geometry, mesh settings, fluid, turbulence, patches, numerics | Exists, minimal; extend per phase |
| `FoamJobRunner` | Run steps in a case: state, working directory, cancellation, log file | Exists; runs one step, and `MeshWorkflow` queues them |
| `ProjectManager` | Load and save metadata, including `CaseModel` | Exists; extend |
| `VtkViewport` | Mesh, patch, and field display | Exists; extend |
| `CaseValidator` | Errors, warnings, and information for a `CaseModel` | Partly: the interpreter's and modules' issues; field coverage against the mesh's real patches is still to come |
| `DictRenderer` / `CaseWriter` | Render dictionaries from inja templates or a `DictBuilder`, and write them safely | Exist for meshing and the solver slice; hash protection of solver files is still to come |
| `MeshWorkflow` | The steps from an STL to a checked mesh | Exists for `blockMesh` and `snappyHexMesh`; extend through Phase 2 |
| `SolverLogParser` | Turn solver output into iterations, residuals, and errors | Planned |

`ShellRunner` keeps plain shell commands and the Console's text; it no longer starts OpenFOAM programs.

### Decisions for the plan

- **First target is OpenCFD/ESI OpenFOAM (`vNNNN`)**, tested on the local v2306 and v2606 installs, and enforced by `IForkAdapter`. They provide `simpleFoam`, `surfaceFeatureExtract`, and `constant/transportProperties` plus `turbulenceProperties`.
- **Foundation releases are not interchangeable.** OpenFOAM 12 has no `simpleFoam`: it uses `foamRun` with the `incompressibleFluid` solver module, `surfaceFeatures`, and `constant/physicalProperties` plus `momentumTransport`. Until an adapter exists, these installs are reported as unsupported.
- **Results use `vtkOpenFOAMReader`.** It is in VTK's `IOGeometry` module, which is already a dependency, so no conversion step is needed. Mesh display was verified on a mesh from v2606 only; the v2306 and v2606 installation tests do not use VTK.
- **Generated-file safety**: record a hash of each generated file. Regenerating a file whose hash no longer matches must ask for confirmation and show what would change. `CaseWriter` does this.

The sibling project at `/home/amin/coding/cpp/tunneltest1` is a local reference, not a dependency. It uses inja templates (`templates/`), `vtkOpenFOAMReader` (`src/VtkView.cpp`), and a controller that runs meshing and solver steps (`src/SimulationController.cpp`).

## Development plan

*Phases 0 and 1 are done, Phase 2 has started, and Phases 3 to 5 have their first working version (below); Phase 6 is planned. Update this section as work lands, and do not mark a phase done until its acceptance criteria have been demonstrated.*

**Goal:** a user can create a project, import and view an STL, define a domain, generate a mesh with `blockMesh` and `snappyHexMesh`, inspect it and run `checkMesh`, configure a steady, incompressible, single-phase `simpleFoam` case, generate its dictionaries, run and monitor it, and view the results in Ryujin. The result must be a real, reproducible OpenFOAM case that also runs outside Ryujin with standard command-line tools.

| Phase | Delivers | Depends on |
|---|---|---|
| 0 (done) | OpenFOAM environment, case directory, job execution | Nothing |
| 1 (done) | Case structure, `blockMesh`, `checkMesh`, mesh display | 0 |
| 2 (started) | STL-based `snappyHexMesh` | 1 |
| 3 | `simpleFoam` configuration and dictionaries | 1 (2 for STL patches) |
| 4 | Solver execution and monitoring | 0, 3 |
| 5 | Results visualization | 1 (mesh display), 4 |
| 6 | End-to-end integration and acceptance cases | All |

Phases 3 to 5 can be developed on a `blockMesh` case, so Case A can work end to end before Phase 2 is finished if that is useful.

### Phase 0 — Architecture and OpenFOAM environment (done)

Delivered `FoamEnvironment`, `IFoamVariant`, `FoamJobRunner`, a minimal `CaseModel`, the project and case layout, `File → New Project`, and validation that separates broken, incomplete, and unsupported installs.

**Acceptance (met):** Ryujin identifies a usable installation, creates a case directory, and runs a basic OpenFOAM utility in it with visible logs and exit status. An unsupported or broken install produces a clear message.

### Phase 1 — Case structure and blockMesh (done)

Delivered the Mesh panel, `MeshWorkflow`, `DictRenderer`, `CaseWriter`, `CheckMeshReport`, and mesh display, as described under [Meshing](#meshing-srccfdenginemeshworkflowhcpp-qmlmeshpanelqml). An imported STL is required, and the domain is autosized around it.

**Acceptance (met):** a user creates a rectangular box mesh entirely through Ryujin, runs `blockMesh` and `checkMesh`, and inspects the mesh visually.

### Phase 2 — STL-based snappyHexMesh

Start with a constrained workflow and safe defaults. Do not expose every `snappyHexMesh` parameter in the first UI.

**State:** the steps, dictionaries, surface check, location in mesh, one refinement box, layers, display, and the failure reports exist, as described under [snappyHexMesh](#snappyhexmesh-meshworkflow-snappysettings-in-casemodel-qmlsnappypanelqml), and a sphere STL meshes on v2412, v2506, and v2606. Still open: whether the autosize margin suits the flow, STLs with several solids, reporting layer coverage, and more demanding geometry. Do not mark this phase done until those are settled.

**Scope:**
- Copy or link the STLs in `geometry/` into `constant/triSurface`, under names OpenFOAM can read: `geometry/` keeps names with spaces.
- Review whether a 5% or 10% margin is enough for the flow: autosizing comes from Phase 1.
- Configure geometry names, surface refinement levels, feature handling, refinement regions, and `locationInMesh`.
- Provide basic castellated mesh, snapping, and layer settings.
- Generate `system/snappyHexMeshDict` and supporting dictionaries, using the variant's feature utility.
- Run `surfaceCheck` where available and show its diagnostics.
- Run `blockMesh`, then `snappyHexMesh`, then `checkMesh`. Decide how the final time directory or `-overwrite` is handled, so that the solver finds the mesh.
- Display the volume mesh and boundary patches.
- Report common failures clearly, such as a `locationInMesh` outside the domain or geometry that is not watertight.

**Acceptance:** Ryujin generates a valid volume mesh around a supported watertight STL and displays the resulting mesh and patches.

### Phase 3 — simpleFoam case configuration

**State:** the solver registry with blueprints, the catalogs, the scope tree and value store, the interpreter, layouts, step pipeline, families, modules, and fork adapters exist, as described under [Solvers](#solvers-srccfdenginesolvers), and generate `simpleFoam` and `interFoam` cases that run on ESI v2606 and Foundation 12. The Physics, Boundary Conditions, Numerics, and Run tabs edit it, and `SimulationRunner` writes it into the project's case with hash protection. Still open: validation of field coverage against the mesh's real patches, and Case A and B end to end.

**Scope:**
- Generate `0/U`, `0/p`, and turbulence fields when required.
- Replace the placeholder `controlDict`, `fvSchemes`, and `fvSolution` from Phase 1, with the same protection for edits as `blockMeshDict`.
- Configure kinematic viscosity.
- Support laminar flow and one RANS model, `kOmegaSST`, after verifying its dictionary requirements on the supported versions.
- Provide a patch-aware boundary-condition editor with suitable velocity and pressure conditions for inlet, outlet, wall, and other relevant patch types.
- Generate `system/controlDict`, `fvSchemes`, and `fvSolution` with sensible steady SIMPLE defaults.
- Validate field coverage, patch names, turbulence compatibility, and required entries. This includes a pressure reference for closed domains such as Case A.
- Let experts inspect generated dictionaries, without silently discarding their edits.
- Keep distribution and version differences in `IForkAdapter`.

**Acceptance:** Ryujin generates a complete, valid `simpleFoam` case for a supported flow problem, and that case runs from a terminal without Ryujin.

### Phase 4 — Simulation execution and monitoring

**State:** `SimulationRunner` writes and runs the step pipeline, with Stop, Continue, step states, undo, and a live residual plot (`SolverLogParser`, `ResidualPlot`); see [Running](#running-a-case-simulationrunner-solverlogparser-residualplot). Still open: plots of probes, forces, and continuity errors; parallel runs.

**Scope:**
- Launch `simpleFoam` asynchronously with the correct working directory and environment.
- Stream stdout and stderr to the Console.
- Implement running, completed, failed, and cancelled states, with safe termination.
- Parse iteration numbers and residual histories, and plot them for the available fields. Choose the plotting approach in this phase; Qt Charts is not currently a dependency.
- Show solver errors and missing-field or dictionary failures.
- Preserve run logs and case files, and allow a rerun after changing settings.

**Acceptance:** a user starts, monitors, stops, and reruns a `simpleFoam` case without opening a terminal.

### Phase 5 — Results visualization

**State:** the Results tab shows a saved time's fields on the patches with a legend, contours, a slice, and streamlines, read on a worker, and opens ParaView; see [Results](#results-resultsview-vtkresults-vtkviewportshowresults). Still open: animating over time, vectors as glyphs, and saving the view's settings.

**Scope:**
- Read meshes and fields with `vtkOpenFOAMReader`.
- Display mesh surfaces and selected boundary patches.
- Support field selection, including velocity and pressure, with scalar coloring and legends.
- Support slices and basic vector display when feasible.
- Select available time directories.
- Follow `QQuickVTKItem` render-thread rules, and keep STL rendering and camera behavior working.

**Acceptance:** a user inspects pressure and velocity results from a completed `simpleFoam` run inside Ryujin.

### Phase 6 — End-to-end integration and validation

Connect the workflow: create or open a project, import geometry, configure the domain, generate and check the mesh, configure physics and boundaries, generate dictionaries, run the solver, monitor residuals, view results, then save, close, and reopen the project.

**Case A: lid-driven cavity**
- Rectangular `blockMesh` domain and laminar `simpleFoam` setup.
- Moving-wall boundary condition.
- Valid steady-state solution, with velocity and pressure displayed.

**Case B: STL obstacle in a flow domain**
- Simple watertight STL obstacle, background mesh from `blockMesh`, conforming mesh from `snappyHexMesh`.
- Inlet, outlet, wall, and obstacle boundaries, with a supported steady `simpleFoam` setup.
- Velocity and pressure displayed.
- Kept small enough to repeat as an integration test.

Document mesh and solver limitations. Do not promise convergence for arbitrary geometry.

**Acceptance:** both cases run from a new project through to results using only the Ryujin UI, reopen correctly, and rerun from a terminal with standard tools.

## Testing strategy

Follow the existing rule: test against real dependencies, not mocks.

| Level | Covers | Needs OpenFOAM |
|---|---|---|
| Unit | Dictionary rendering, `CaseModel`, validation, log parsing against captured real logs, job states | No |
| Process | Job runner states, cancellation, and failure, with real scripts in a temporary install (`FakeFoamInstall.h`) | No |
| Installation | Generated dictionaries accepted by real tools: `blockMesh`, `checkMesh`, `snappyHexMesh`, a short `simpleFoam` run | Yes; skipped unless `RYUJIN_TEST_BASHRC` is set |
| Acceptance | Cases A and B end to end | Yes |

Add tests with each phase. A static check that a dictionary looks right is not enough: Phase 1 onward needs an installation test that runs the generated files through the real tool, on each supported version. `tests/` currently links only Qt Core, so keep the case logic free of Qt Quick and VTK where possible.

## Engineering constraints

- C++ owns simulation models, case generation, validation, process orchestration, and parsing. QML owns UI and interaction.
- Reuse `ProjectManager`, `ShellRunner`, and `VtkViewport`; refactor them rather than duplicating their responsibilities.
- Use standard OpenFOAM dictionaries and executables. No custom solver, and no requirement to compile OpenFOAM.
- Do not assume distributions share file formats or executable behavior.
- Keep generated cases portable: no absolute paths or Ryujin-only files that the case needs in order to run.
- Do not overwrite user-authored dictionary content without explicit confirmation.
- Treat mesh quality, solver convergence, and physical correctness as separate concerns, and report them separately. Don't describe a run as correct because it finished or its residuals fell.
- Prefer a reliable end-to-end workflow over many incomplete options.

## Out of scope until the simpleFoam workflow works

- Guided setup recommendations and the capability registry beyond what `simpleFoam` needs.
- Other solvers and physics: transient, compressible, multiphase, heat transfer.
- Turbulence models other than `kOmegaSST`; LES.
- Foundation OpenFOAM support, unless the adapter is explicitly prioritized.
- Importing arbitrary existing cases, and inv or STEP import. Fluent import exists only as described under [Meshing](#meshing-srccfdenginemeshworkflowhcpp-qmlmeshpanelqml).
- Installed OpenFOAM on Windows.
- Custom or generated solvers, and advanced post-processing.

## Development rules

- **QML**: one component per file in `qml/`, and no new inline components over about 20 lines. QML handles presentation and interaction; simulation logic goes in C++ services and domain types.
- **Styling**: use `Style.*` for colors. A few older files still hardcode colors; don't add more.
- **Errors and logs**: report user-facing failures with a signal shown in the UI, and log relevant events through `Logger`.
- **VTK**: never mutate VTK state outside the render-thread pattern.
- **Tests**: add or update tests with implementation changes. Tests run against real dependencies, such as a real `QProcess`; do not mock them.
- **Commits**: never use `--no-verify`. No hooks are installed in `.git/hooks` at present, but any added later are intentional.
- **This file**: when behavior changes, update [Current implementation](#current-implementation) and [Status](#status). Do not list a feature as working just because a class, placeholder, or menu item exists.
