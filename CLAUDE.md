# Ryujin — Claude Code Guide

## What this project is

Ryujin (previously known as STORM) is a desktop GUI for configuring, running, monitoring, and visualizing OpenFOAM CFD simulations.

The name comes from Ryūjin, the Japanese dragon god symbolizing the power of the ocean. The GitHub repository and local checkout are still named `STORM`.

This file separates three things, so keep them separate when you update it:

- **[Current implementation](#current-implementation)** and **[Status](#status)**: what the code does today, checked against the source.
- **[Product direction](#product-direction)**, **[Intended architecture](#intended-architecture)**, and **[Intended case-management architecture](#intended-case-management-architecture)**: where Ryujin is going. Most of this does not exist yet.
- **[Development plan](#development-plan)**: the phases, acceptance criteria, [testing strategy](#testing-strategy), [constraints](#engineering-constraints), and what is [out of scope](#out-of-scope-until-the-simplefoam-workflow-works). **Everything in it is planned.**
- **[Development rules](#development-rules)**: how to work in this repository.

**Today Ryujin is an application shell, not a working CFD workflow.** It can create a project with an empty OpenFOAM case skeleton, open and save project files, import and view STL geometry, manage settings, and run an OpenFOAM program in a case with logs and exit status. It cannot generate dictionaries or a mesh, configure or run a simulation, or display a mesh or results.

## Tech stack

| Layer | Technology |
|---|---|
| Frontend | Qt 6.8+ QML (QtQuick, Material theme); `qt_standard_project_setup(REQUIRES 6.8)` |
| Backend | C++17 |
| 3D rendering | VTK 9.3+ `QQuickVTKItem` (VTK's `GUISupportQtQuick` module) |
| Processes | `QProcess`, through `ShellRunner` |
| Build | CMake 3.16+ (CMake 3.21+ to use presets) |
| Tests | GoogleTest 1.14 (via `FetchContent`) and CTest |
| Templating | inja (git submodule in `third-party/inja`); linked into the app, not used by any source file yet |
| App settings | `~/.config/Ryujin/config.json` (`ConfigManager`) |
| Project metadata | `.foam` JSON file (`ProjectManager`), separate from the OpenFOAM case directory |

## Building and testing

```bash
git submodule update --init   # third-party/inja is required to configure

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
- `scripts/setup_dependencies.sh` builds VTK 9.4 into `~/.local`. `scripts/buildAppimage.sh` builds an AppImage with linuxdeploy; it does not bundle OpenFOAM.

## Repository layout

```
qml/            QML UI (QML module "Ryujin"); sources listed in qml/CMakeLists.txt
src/            C++ backend; sources listed in src/CMakeLists.txt (Application and main in the root CMakeLists.txt)
src/cfdengine/  FoamEnvironment, FoamVariant, FoamJobRunner, CaseModel; DictRenderer (empty stub, NOT in any CMake target)
tests/          One *Test.cpp per class, plus FakeFoamInstall.h, compiled against the src/ classes directly
third-party/    inja submodule
icons/          Assets bundled through qt_add_qml_module
scripts/        Dependency and AppImage scripts
linux_build/    .desktop file and icon
research.md     Early notes, partly stale (still describes the old third-party VTK bridge)
```

`vtk_architecture.md` is ignored by git and exists only locally. It discusses viewport threading issues; read it if present before reworking `VtkViewport`.

New `.cpp`, `.h`, or `.qml` files must be added to the matching `CMakeLists.txt`.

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
| `ReadSTL` | `ReadSTL` | `ReadSTL` | Singleton; `read(viewport, filename)` |
| `VtkViewport` | `VtkViewport` | `Ryujin 1.0` | `QML_ELEMENT`; no manual registration |

`ProjectViewItemModel` is a context property in `Application::setupQmlEngine()`. No QML uses it. `Logger` is C++ only.

### UI layout (`qml/Main.qml`)

```
ApplicationWindow  (title: "Ryujin — <projectName> [•]")
├── menuBar: TopMenuBar
├── SplitView (horizontal)
│   ├── Rectangle (width 250–650)
│   │   └── Row
│   │       ├── ProjectPanel (64 px): General / Geometry / Models / Materials / Boundaries
│   │       └── PropertiesPanel: content for the selected dock tab
│   └── SplitView (vertical)
│       ├── WorkspaceArea: tabs for 3D View (VTK + overlay toolbar), Mesh, Results
│       └── Console: collapsible log, bound to ShellRunner.output
├── NewProjectDialog: name and location for File → New Project
└── ErrorDialog: shows ProjectManager and ConfigManager errors
```

The app opens directly into this layout with no project loaded; there is no welcome screen. Solver selection is not in the UI yet: `NewProjectDialog` passes a fixed `simpleFoam`. Other components are `PreferencesDialog` (theme, OpenFOAM, and ParaView settings) and `AboutDialog`. `TreeItem.qml` is unused.

The 3D View toolbar (wireframe toggle and camera presets) is a transparent overlay at the bottom of the viewport. The overlay `Item` passes pointer events through to VTK; only its `ToolButton` children take clicks.

### ProjectManager (`src/ProjectManager.h/cpp`)

Owns the active `.foam` metadata file and knows where the OpenFOAM case is. It keeps the two separate:

```
<location>/<name>/
├── <name>.foam     Metadata (JSON)
└── case/           OpenFOAM case: 0/, constant/, system/, logs/, empty case.foam marker
```

```json
{
  "version": "1.1",
  "name": "cavity_flow",
  "solver": "simpleFoam",
  "caseDirectory": "case",
  "created": "2026-06-27T10:00:00Z",
  "modified": "2026-06-27T10:05:00Z"
}
```

`caseDirectory` is relative to the `.foam` file. Files from before version 1.1 have none: they open with `hasCase` false and a Console warning, and nothing creates a case for them. Entries Ryujin does not recognize survive a save.

- **Properties** (read-only, notifiable): `projectName`, `filePath`, `isModified`, `hasProject`, `solver`, `caseDirectory` (absolute), `hasCase`.
- **Invokables**:
  - `newProject(parentDir, name, solver)` creates the layout above. It refuses a name that already exists in `parentDir`, and names outside letters, digits, `_`, `-`, and `.`.
  - `openProject(filePath)` reads and validates `name` and `solver`. It ignores `version` and `modified`.
  - `saveProject()`, `saveProjectAs(filePath)`. "Save As" keeps pointing at the same case by rewriting the relative path. Writes go through `QSaveFile`.
  - `setSolver(solver)` marks the project modified. No UI calls it.
  - `isDebugBuild()` has no callers.
- **Errors**: `errorOccurred(message)` is shown by `ErrorDialog` in `Main.qml` and also sent to `Logger::error`.
- **Debug leftover**: `openProject("dummy")` writes and opens `/tmp/testProject/testProject.foam`. Nothing calls it now.

`CaseModel` (`src/cfdengine/CaseModel.h/cpp`) is the typed part of the project file. It holds only `solver` and `caseDirectory` so far; later phases add to it. `createCaseSkeleton` creates the case directories.

### ConfigManager (`src/ConfigManager.h/cpp`)

- **Persisted** to `~/.config/Ryujin/config.json`: `theme`, `openFoamPath`, `paraviewPath`. If that file is missing, `~/.config/STORM/config.json` is copied over once and the old file is left in place. The constructor loads the file, and the setters save automatically, so QML does not need to call `save()` or `load()`.
- **Detection** (constructor): lists `/usr/lib/openfoam/openfoam*`, `~/OpenFOAM/OpenFOAM-v*`, and `~/OpenFOAM/OpenFOAM-[0-9]*` installs that have `etc/bashrc`, newest first with ESI before Foundation, in `openFoamPaths` (not persisted). The first is the default. It also runs `which paraview` synchronously. There is no install or download logic.
- **`openFoamPath`** always holds an `etc/bashrc` path; the setter converts an install directory.
- **`validateOpenFoamPath(path)`**: returns `foamInstallationProblem`'s message, or an empty string. Failures from the setter emit `openFoamPathValidationFailed(error)`, and the path is left unchanged. `describeOpenFoam(path)` lists the version and resolved program paths.

### ShellRunner (`src/ShellRunner.h/cpp`)

- Runs one plain shell command at a time with `QProcess` via `sh -c`, without OpenFOAM's environment. Starting a new command kills the current one.
- Streams stdout and stderr (prefixed `[err] `) into the `output` property, with header and `─── exit N` lines. `running` reports process state; `run()`, `stop()`, `clear()`, and `appendLog(text)` are invokable.
- `output` is the Console's text: `Logger` and `FoamJobRunner` feed it too. It grows without limit.

### FoamEnvironment (`src/cfdengine/FoamEnvironment.h/cpp`)

Linux only. The constructor takes an `etc/bashrc` path or an installation directory, sources it once in bash (blocking, with a 30 s limit), and keeps the resulting environment.

- `start(process, command)` calls `setProcessEnvironment` on the `QProcess` and starts the program directly; `processors > 1` uses `mpirun --oversubscribe -np N`. The caller adds `-parallel` and sets the working directory.
- `found()` and `error()` report failures. `variant()`, `version()`, `foamEtcPath()`, and `foamAppBin()` read the captured variables. `programPath(name)` resolves a program. `supportForFoamRun()` and `supportForMultiRun()` check for those programs.

### FoamVariant (`src/cfdengine/FoamVariant.h/cpp`)

`IFoamVariant::create(variant)` is the adapter for distribution differences. So far it answers only `unsupportedReason()` and `requiredPrograms()`: ESI needs `blockMesh`, `snappyHexMesh`, `checkMesh`, and `simpleFoam`; Foundation and unknown releases are unsupported. Add dictionary and utility names here in later phases. `foamInstallationProblem(environment)` separates broken, unsupported, and incomplete installs in its message.

### FoamJobRunner (`src/cfdengine/FoamJobRunner.h/cpp`)

Runs one OpenFOAM program at a time through `FoamEnvironment`. **New code that starts OpenFOAM programs must use this**, not `ShellRunner`.

- `run(program, arguments, workingDirectory, processors)` is refused while a job is running, so a solver is never ended by accident. An empty working directory means no log file.
- `state` is `Idle`, `Running`, `Completed`, `Failed`, or `Cancelled`. `running`, `exitCode`, `errorString`, and `logFilePath` are also properties. Non-zero exits, crashes, failed starts, and a missing install or case directory are all `Failed`.
- `cancel()` sends SIGTERM, so `mpirun` can end its ranks, and kills the job after 5 s.
- stdout and stderr are merged. Output goes to `outputReceived` (the Console) and to `<case>/logs/<program>-<timestamp>.log`; logs are never overwritten.
- The environment is captured on the first `run`, which blocks the GUI thread briefly, and again after the installation changes.

The Console's progress bar and Abort apply to both `ShellRunner` and `FoamJobRunner`. Output is not parsed yet.

### Logger (`src/Logger.h/cpp`)

`Logger::info/warning/error(message)` emits formatted lines that `Application.cpp` connects to `ShellRunner::appendLog`, so they appear in the Console. It is safe from any thread, including VTK lambdas. Use it for user-relevant events such as project and import activity. Messages logged before QML first creates `ShellRunner` are lost.

### VTK rendering (`src/VtkViewport.h/cpp`, `src/Application.cpp`)

- **Threading**: all VTK mutations must happen on the render thread, in `initializeVTK` or a `dispatch_async` lambda. Do not touch VTK objects directly from GUI-thread code.
- **OpenGL**: `Application::setupGraphicsApi()` forces the OpenGL RHI and sets `QVTKRenderWindowAdapter::defaultFormat()` before `QGuiApplication` is created. VTK requires this; keep the order.
- **Actors**: `importStl`, `addActor`, `removeActor`, `setActorVisible`, and `requestActorList` manage actors by string id and emit `actorListChanged(ids)`. `ReadSTL` uses the file's base name as the id. Actor state lives in `MyVtkData`.
- **Camera**: `setCameraView` accepts the toolbar's presets (`front`, `back`, `left`, `right`, `top`, `bottom`). A 16 ms GUI-thread `QTimer` interpolates position, focal point, view-up, and parallel scale over 30 steps with smoothstep easing, and pushes each frame through `dispatch_async`.
- **Picking**: `MouseInteractorHighLightActor` highlights the actor under a left click. Selection is not exposed to QML.

### Styling

`Style.qml` is a QML singleton (`qml/qmldir`, `QT_QML_SINGLETON_TYPE`) that maps `ConfigManager.theme` to a palette. Ten themes are defined, such as `catppuccin`, `tokyo-night`, and `gruvbox`.

### Tests

Tests run against real processes. `tests/FakeFoamInstall.h` builds a temporary installation with a real `bashrc` and real scripts, for tests of `FoamEnvironment`, `FoamVariant`, `FoamJobRunner`, and `ConfigManager`. `ProjectManagerTest.cpp` uses real files. `FoamJobRunnerInstallTest.RunsBlockMeshFromRealInstallation` is skipped unless `RYUJIN_TEST_BASHRC` points at an installed OpenFOAM's `etc/bashrc`. QML, `VtkViewport`, and `ReadSTL` have no automated tests.

## Status

### Working

- Creating projects with an OpenFOAM case skeleton (`File → New Project`), and opening, saving, and "Save As" for `.foam` files.
- Running an OpenFOAM program in a case with job states, cancellation, a log file, and Console output. `Tools → Check OpenFOAM` runs `blockMesh -help` this way.
- STL import with Console logging, and the Geometry tab's actor list (show, hide, remove).
- VTK viewport: orbit, picking highlight, wireframe, animated camera presets.
- Preferences: theme, OpenFOAM install selection and validation (broken, incomplete, and unsupported are reported separately), ParaView path.
- Asynchronous shell commands and Console output, including abort.

### Stubbed or incomplete

- **Solver selection**: `NewProjectDialog` always passes `simpleFoam`. `CaseModel` holds only the solver and case path.
- **Older projects**: `.foam` files without `caseDirectory` have no way to get a case.
- **Panels**: only the Geometry tab has real content. General, Models, Materials, and Boundaries show placeholder text or a prompt to select a section.
- **Workspace**: Mesh and Results tabs show placeholder text.
- **Menu items with no action**: `Import → step`, all of `Import Mesh`, and `E&xit`. Edit and View menus are empty. `Tools → Run 'cat ~/.zshrc'` and `Tools → Check OpenFOAM` are test items.
- **`.foam` contents**: only `version`, `name`, `solver`, `caseDirectory`, and timestamps. Imported geometry is not saved with the project.
- **`src/cfdengine/DictRenderer`**: an empty stub, not compiled.
- **Debug logging**: several `[DBG]` `console.log` calls remain in `Main.qml` and `PropertiesPanel.qml`.

### Legacy or unused

- `CurrentProject`, `ProjectViewItemModel`, and `TreeItem.qml`: remove once nothing depends on them.
- `third-party/CMakeLists.txt` has a stale comment about the old QQuickVtkItem library.

### Not implemented

Dictionary generation, case import, the full simulation domain model, physics, boundary-condition, and numerics configuration, validation beyond the OpenFOAM path check, running a solver on a case from the UI, residual or other solver monitoring, mesh and results visualization, and OpenFOAM bundling.

### Known issues

- **Blocking work on the GUI thread**: `ConfigManager` runs `which paraview` at startup, validation sources `bashrc` when a path is set, and `FoamJobRunner` captures the environment on its first run.
- **No unsaved-changes prompt** when opening or creating a project over a modified one.
- **File paths from QML**: older file dialogs strip `file://` without decoding, so paths with special characters may break. `NewProjectDialog` decodes them.

## Product direction

*This section describes intended behavior, not current behavior.*

Ryujin serves both beginners and experienced OpenFOAM users through **one application, one underlying simulation model, and two complementary workflows**:

- **Guided setup**: asks engineering-oriented questions about the physical problem, recommends compatible models and settings, explains choices in context, and validates the configuration.
- **Manual setup**: gives direct control of the solver, physics models, numerical schemes, boundary conditions, and dictionaries, including imported cases and expert overrides.

Both physics-first and solver-first paths use the same domain model, validation system, and case-generation pipeline. Use progressive disclosure and contextual expansion. Do not build two independent applications or rely only on a global basic/advanced mode.

Project setup and solver selection belong in the main UI, not a separate startup screen. OpenFOAM integration is also planned to become part of the application; see licensing and distribution below.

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
- **Licensing and distribution**: packaging must account for OpenFOAM binaries, runtime dependencies, supported distributions, and the relevant licenses. Do not assume bundling OpenFOAM is legally or technically straightforward.

### Existing sketches

The `README.md` TODO list names early ideas: `FoamEnvironment`, `IFoamVariant`, `DictRenderer`, `CaseParams`, `ISolverPlugin`, `CaseManager`, `ToolchainManager`. `FoamEnvironment` is implemented; `DictRenderer` is an uncompiled stub. Treat these names as starting points, and reconcile `ISolverPlugin` with the declarative registry before building on it.

## Intended case-management architecture

*The project layout and the Phase 0 components exist, as described under [Current implementation](#current-implementation). The rest is planned, and those class names are suggestions.*

### Project and case layout

```
<project>/
├── <name>.foam          Ryujin metadata (JSON): solver, case path, STL references, model settings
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
| `IFoamVariant` | Distribution and version differences: file names, utility names, keywords | Exists, minimal; extend per phase |
| `CaseModel` | Typed state: domain, geometry, mesh settings, fluid, turbulence, patches, numerics | Exists, minimal; extend per phase |
| `FoamJobRunner` | Run steps in a case: state, working directory, cancellation, log file | Exists; runs one step, so step sequences come with Phase 2 |
| `ProjectManager` | Load and save metadata, including `CaseModel` | Exists; extend |
| `VtkViewport` | Mesh, patch, and field display | Exists; extend |
| `CaseValidator` | Errors, warnings, and information for a `CaseModel` | Planned |
| `DictRenderer` / `CaseWriter` | Render dictionaries from inja templates and write them safely | Stub and inja submodule |
| `SolverLogParser` | Turn solver output into iterations, residuals, and errors | Planned |

`ShellRunner` keeps plain shell commands and the Console's text; it no longer starts OpenFOAM programs.

### Decisions for the plan

- **First target is OpenCFD/ESI OpenFOAM (`vNNNN`)**, tested on the local v2306 and v2606 installs, and enforced by `IFoamVariant`. They provide `simpleFoam`, `surfaceFeatureExtract`, and `constant/transportProperties` plus `turbulenceProperties`.
- **Foundation releases are not interchangeable.** OpenFOAM 12 has no `simpleFoam`: it uses `foamRun` with the `incompressibleFluid` solver module, `surfaceFeatures`, and `constant/physicalProperties` plus `momentumTransport`. Until an adapter exists, these installs are reported as unsupported.
- **Results use `vtkOpenFOAMReader`.** It is in VTK's `IOGeometry` module, which is already a dependency, so no conversion step is needed. Verify it against the supported versions in Phase 1.
- **Generated-file safety**: record a hash of each generated file. Regenerating a file whose hash no longer matches must ask for confirmation and show what would change.

The sibling project at `/home/amin/coding/cpp/tunneltest1` is a local reference, not a dependency. It uses inja templates (`templates/`), `vtkOpenFOAMReader` (`src/VtkView.cpp`), and a controller that runs meshing and solver steps (`src/SimulationController.cpp`).

## Development plan

*Phase 0 is done; all later phases are planned. Update this section as work lands, and do not mark a phase done until its acceptance criteria have been demonstrated.*

**Goal:** a user can create a project, import and view an STL, define a domain, generate a mesh with `blockMesh` and `snappyHexMesh`, inspect it and run `checkMesh`, configure a steady, incompressible, single-phase `simpleFoam` case, generate its dictionaries, run and monitor it, and view the results in Ryujin. The result must be a real, reproducible OpenFOAM case that also runs outside Ryujin with standard command-line tools.

| Phase | Delivers | Depends on |
|---|---|---|
| 0 (done) | OpenFOAM environment, case directory, job execution | Nothing |
| 1 | Case structure, `blockMesh`, `checkMesh`, mesh display | 0 |
| 2 | STL-based `snappyHexMesh` | 1 |
| 3 | `simpleFoam` configuration and dictionaries | 1 (2 for STL patches) |
| 4 | Solver execution and monitoring | 0, 3 |
| 5 | Results visualization | 1 (mesh display), 4 |
| 6 | End-to-end integration and acceptance cases | All |

Phases 3 to 5 can be developed on a `blockMesh` case, so Case A can work end to end before Phase 2 is finished if that is useful.

### Phase 0 — Architecture and OpenFOAM environment (done)

Delivered `FoamEnvironment`, `IFoamVariant`, `FoamJobRunner`, a minimal `CaseModel`, the project and case layout, `File → New Project`, and validation that separates broken, incomplete, and unsupported installs.

**Acceptance (met):** Ryujin identifies a usable installation, creates a case directory, and runs a basic OpenFOAM utility in it with visible logs and exit status. An unsupported or broken install produces a clear message.

### Phase 1 — Case structure and blockMesh

**Scope:**
- Provide a rectangular domain editor: dimensions, cell counts, and grading.
- Generate a valid `system/blockMeshDict`, then run `blockMesh` asynchronously through `FoamJobRunner`.
- Capture errors and completion status.
- Load the mesh into `VtkViewport`, and show bounds, cell counts, and boundary patches where feasible.
- Run `checkMesh` and report the important diagnostics.

**Acceptance:** a user creates a rectangular box mesh entirely through Ryujin, runs `blockMesh` and `checkMesh`, and inspects the mesh visually.

### Phase 2 — STL-based snappyHexMesh

Start with a constrained workflow and safe defaults. Do not expose every `snappyHexMesh` parameter in the first UI.

**Scope:**
- Store STL references in the project (they are not saved today), and copy or link them into `constant/triSurface`.
- Inspect STL bounds and units, and let the user define the background domain around the geometry.
- Configure geometry names, surface refinement levels, feature handling, refinement regions, and `locationInMesh`.
- Provide basic castellated mesh, snapping, and layer settings.
- Generate `system/snappyHexMeshDict` and supporting dictionaries, using the variant's feature utility.
- Run `surfaceCheck` where available and show its diagnostics.
- Run `blockMesh`, then `snappyHexMesh`, then `checkMesh`. Decide how the final time directory or `-overwrite` is handled, so that the solver finds the mesh.
- Display the volume mesh and boundary patches.
- Report common failures clearly, such as a `locationInMesh` outside the domain or geometry that is not watertight.

**Acceptance:** Ryujin generates a valid volume mesh around a supported watertight STL and displays the resulting mesh and patches.

### Phase 3 — simpleFoam case configuration

**Scope:**
- Generate `0/U`, `0/p`, and turbulence fields when required.
- Configure kinematic viscosity.
- Support laminar flow and one RANS model, `kOmegaSST`, after verifying its dictionary requirements on the supported versions.
- Provide a patch-aware boundary-condition editor with suitable velocity and pressure conditions for inlet, outlet, wall, and other relevant patch types.
- Generate `system/controlDict`, `fvSchemes`, and `fvSolution` with sensible steady SIMPLE defaults.
- Validate field coverage, patch names, turbulence compatibility, and required entries. This includes a pressure reference for closed domains such as Case A.
- Let experts inspect generated dictionaries, without silently discarding their edits.
- Keep distribution and version differences in `IFoamVariant`.

**Acceptance:** Ryujin generates a complete, valid `simpleFoam` case for a supported flow problem, and that case runs from a terminal without Ryujin.

### Phase 4 — Simulation execution and monitoring

**Scope:**
- Launch `simpleFoam` asynchronously with the correct working directory and environment.
- Stream stdout and stderr to the Console.
- Implement running, completed, failed, and cancelled states, with safe termination.
- Parse iteration numbers and residual histories, and plot them for the available fields. Choose the plotting approach in this phase; Qt Charts is not currently a dependency.
- Show solver errors and missing-field or dictionary failures.
- Preserve run logs and case files, and allow a rerun after changing settings.

**Acceptance:** a user starts, monitors, stops, and reruns a `simpleFoam` case without opening a terminal.

### Phase 5 — Results visualization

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
- Parallel runs from the UI, including `decomposePar` and `reconstructPar` handling. `FoamEnvironment` can already start a program under `mpirun`.
- Foundation OpenFOAM support, unless the adapter is explicitly prioritized.
- Importing arbitrary existing cases, and Fluent, inv, or STEP import.
- Bundling OpenFOAM, Windows support, and packaging work.
- Custom or generated solvers, and advanced post-processing.

## Development rules

- **QML**: one component per file in `qml/`, and no new inline components over about 20 lines. QML handles presentation and interaction; simulation logic goes in C++ services and domain types.
- **Styling**: use `Style.*` for colors. A few older files still hardcode colors; don't add more.
- **Errors and logs**: report user-facing failures with a signal shown in the UI, and log relevant events through `Logger`.
- **VTK**: never mutate VTK state outside the render-thread pattern.
- **Tests**: add or update tests with implementation changes. Tests run against real dependencies, such as a real `QProcess`; do not mock them.
- **Commits**: never use `--no-verify`. No hooks are installed in `.git/hooks` at present, but any added later are intentional.
- **This file**: when behavior changes, update [Current implementation](#current-implementation) and [Status](#status). Do not list a feature as working just because a class, placeholder, or menu item exists.
