# Ryujin — Claude Code Guide

## What this project is

Ryujin (previously known as STORM) is a desktop GUI for configuring, running, monitoring, and visualizing OpenFOAM CFD simulations.

The name comes from Ryūjin, the Japanese dragon god symbolizing the power of the ocean. The GitHub repository and local checkout are still named `STORM`.

This file separates three things, so keep them separate when you update it:

- **[Current implementation](#current-implementation)** and **[Status](#status)**: what the code does today, checked against the source.
- **[Product direction](#product-direction)** and **[Intended architecture](#intended-architecture)**: where Ryujin is going. Most of this does not exist yet.
- **[Development rules](#development-rules)**: how to work in this repository.

**Today Ryujin is an application shell, not a working CFD workflow.** It can open and save a metadata file, import and view STL geometry, manage settings, and run shell commands. It cannot yet create or generate an OpenFOAM case, run a solver from the UI, or display a mesh or results.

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
| Project metadata | `.foam` JSON file (`ProjectManager`) |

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
src/cfdengine/  Unfinished stubs; NOT in any CMake target (see Status)
tests/          ShellRunnerTest.cpp and ConfigManagerTest.cpp, compiled against the src/ classes directly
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
└── ErrorDialog: shows ProjectManager and ConfigManager errors
```

The app opens directly into this layout with no project loaded; there is no welcome screen. Other components are `PreferencesDialog` (theme, OpenFOAM, and ParaView settings) and `AboutDialog`. `TreeItem.qml` is unused.

The 3D View toolbar (wireframe toggle and camera presets) is a transparent overlay at the bottom of the viewport. The overlay `Item` passes pointer events through to VTK; only its `ToolButton` children take clicks.

### ProjectManager (`src/ProjectManager.h/cpp`)

Owns the active `.foam` metadata file. It does not model or create an OpenFOAM case.

```json
{
  "version": "1.0",
  "name": "cavity_flow",
  "solver": "simpleFoam",
  "created": "2026-06-27T10:00:00Z",
  "modified": "2026-06-27T10:05:00Z"
}
```

- **Properties** (read-only, notifiable): `projectName`, `filePath`, `isModified`, `hasProject`, `solver`.
- **Invokables**:
  - `newProject(dirPath, name, solver)` writes `<dir>/<name>.foam`. No UI calls it, and it overwrites an existing file of that name without asking.
  - `openProject(filePath)` reads and validates `name` and `solver`. It ignores `version` and `modified`.
  - `saveProject()`, `saveProjectAs(filePath)`.
  - `setSolver(solver)` marks the project modified. No UI calls it.
  - `isDebugBuild()` has no callers.
- **Errors**: `errorOccurred(message)` is shown by `ErrorDialog` in `Main.qml` and also sent to `Logger::error`.
- **Debug leftover**: `openProject("dummy")` writes and opens `/tmp/testProject/testProject.foam`. Nothing calls it now.

### ConfigManager (`src/ConfigManager.h/cpp`)

- **Persisted** to `~/.config/Ryujin/config.json`: `theme`, `openFoamPath`, `paraviewPath`. If that file is missing, `~/.config/STORM/config.json` is copied over once and the old file is left in place. The constructor loads the file, and the setters save automatically, so QML does not need to call `save()` or `load()`.
- **Detection** (constructor): checks a fixed candidate list for OpenFOAM, filling `openFoamPaths` (not persisted), and runs `which paraview` synchronously. There is no install or download logic.
- **`validateOpenFoamPath(path)`**: treats `path` as the file to source (an `etc/bashrc`), then checks that `blockMesh`, `simpleFoam`, and `pimpleFoam` are on `PATH`. Failures from the setter emit `openFoamPathValidationFailed(error)`.
- **Known inconsistency**: the `~/OpenFOAM/...` candidates end in `etc/bashrc`, but the `/usr/lib/openfoam/...` candidates are directories, which validation cannot source.

### ShellRunner (`src/ShellRunner.h/cpp`)

- Runs one command at a time with `QProcess` via `sh -c`. Starting a new command kills the current one.
- Streams stdout and stderr (prefixed `[err] `) into the `output` property, with header and `─── exit N` lines. `running` reports process state; `run()`, `stop()`, `clear()`, and `appendLog(text)` are invokable.
- It does not source an OpenFOAM environment, and OpenFOAM's `bashrc` expects bash. Solver execution will need to handle both.
- `output` grows without limit, and there is no structured parsing of solver output.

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

`tests/ShellRunnerTest.cpp` has 7 tests running against a real `QProcess`. `tests/ConfigManagerTest.cpp` covers migrating settings from the old STORM config directory. Nothing else has test coverage.

## Status

### Working

- Opening, saving, and "Save As" for `.foam` metadata files.
- STL import with Console logging, and the Geometry tab's actor list (show, hide, remove).
- VTK viewport: orbit, picking highlight, wireframe, animated camera presets.
- Preferences: theme, OpenFOAM install selection and validation, ParaView path.
- Asynchronous shell commands and Console output, including abort.

### Stubbed or incomplete

- **Project creation**: `File → New Project` is disabled until project setup and solver selection move into the main UI. Without it, the app can only open existing `.foam` files.
- **Panels**: only the Geometry tab has real content. General, Models, Materials, and Boundaries show placeholder text or a prompt to select a section.
- **Workspace**: Mesh and Results tabs show placeholder text.
- **Menu items with no action**: `Import → step`, all of `Import Mesh`, and `E&xit`. Edit and View menus are empty. `Tools → Run 'cat ~/.zshrc'` is a test item.
- **`.foam` contents**: only `version`, `name`, `solver`, and timestamps. Imported geometry is not saved with the project.
- **`src/cfdengine/`**: not compiled. `DictRenderer.cpp` is empty and `FoamEnvironment.cpp` has empty method bodies.
- **Debug logging**: several `[DBG]` `console.log` calls remain in `Main.qml` and `PropertiesPanel.qml`.

### Legacy or unused

- `CurrentProject`, `ProjectViewItemModel`, and `TreeItem.qml`: remove once nothing depends on them.
- `third-party/CMakeLists.txt` has a stale comment about the old QQuickVtkItem library.

### Not implemented

Case generation or import, a simulation domain model, physics, boundary-condition, and numerics configuration, validation beyond the OpenFOAM path check, solver execution from the UI, residual or other solver monitoring, mesh and results visualization, and OpenFOAM bundling.

## Product direction

*This section describes intended behavior, not current behavior.*

Ryujin serves both beginners and experienced OpenFOAM users through **one application, one underlying simulation model, and two complementary workflows**:

- **Guided setup**: asks engineering-oriented questions about the physical problem, recommends compatible models and settings, explains choices in context, and validates the configuration.
- **Manual setup**: gives direct control of the solver, physics models, numerical schemes, boundary conditions, and dictionaries, including imported cases and expert overrides.

Both physics-first and solver-first paths use the same domain model, validation system, and case-generation pipeline. Use progressive disclosure and contextual expansion. Do not build two independent applications or rely only on a global basic/advanced mode.

Project setup and solver selection belong in the main UI, not a separate startup screen. OpenFOAM integration is also planned to become part of the application; see licensing and distribution below.

### First product milestone (target, not yet built)

A bounded end-to-end workflow for **single-phase, incompressible flow**, laminar or with selected RANS turbulence models:

1. Case creation and opening.
2. Mesh import and inspection.
3. Physics and model selection.
4. Boundary-condition configuration.
5. Solver and numerical-scheme configuration.
6. Validation and case generation.
7. Simulation execution and monitoring.
8. Result visualization.

Keep work on this path unless asked otherwise. Multiphase, compressible, and similar physics are out of scope for this milestone.

## Intended architecture

*None of these layers exists yet except the VTK threading pattern and basic process execution. Apply these principles to new code.*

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

The `README.md` TODO list names early ideas: `FoamEnvironment`, `IFoamVariant`, `DictRenderer`, `CaseParams`, `ISolverPlugin`, `CaseManager`, `ToolchainManager`. `FoamEnvironment` and `DictRenderer` exist only as uncompiled stubs. Treat these names as starting points, and reconcile `ISolverPlugin` with the declarative registry before building on it.

## Development rules

- **QML**: one component per file in `qml/`, and no new inline components over about 20 lines. QML handles presentation and interaction; simulation logic goes in C++ services and domain types.
- **Styling**: use `Style.*` for colors. A few older files still hardcode colors; don't add more.
- **Errors and logs**: report user-facing failures with a signal shown in the UI, and log relevant events through `Logger`.
- **VTK**: never mutate VTK state outside the render-thread pattern.
- **Tests**: add or update tests with implementation changes. Tests run against real dependencies, such as a real `QProcess`; do not mock them.
- **Commits**: never use `--no-verify`. No hooks are installed in `.git/hooks` at present, but any added later are intentional.
- **This file**: when behavior changes, update [Current implementation](#current-implementation) and [Status](#status). Do not list a feature as working just because a class, placeholder, or menu item exists.
