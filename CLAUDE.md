# STORM — Claude Code Guide

## What is this project

STORM (Simulation Toolkit for OpenFOAM Runs and Monitoring) is a desktop GUI for OpenFOAM built with **Qt 6 / QML** and **VTK 9.3+**. It lets users configure, run, and monitor CFD simulations without touching the terminal.

## Tech stack

| Layer | Technology |
|---|---|
| Frontend | Qt6 QML (QtQuick, Material theme) |
| Backend | C++17 |
| 3D rendering | VTK 9.3+ `QQuickVTKItem` (built into VTK's `GUISupportQtQuick` module) |
| Build | CMake 3.16+, CMake presets |
| Config | JSON file under `~/.config` (managed by `ConfigManager`) |
| Project file | `.foam` JSON file in the project directory (managed by `ProjectManager`) |

## Building

```bash
# Configure
cmake --preset localvtk

# Build
cmake --build build/localvtk

# Run
./build/localvtk/appSTORM
```

`CMakePresets.json` holds the shared `debug` and `release` presets. `localvtk` is a personal preset in the untracked `CMakeUserPresets.json`; it inherits `debug` and expects Qt6 and VTK installed under `~/.local`. Without it, use `cmake --preset debug -DCMAKE_PREFIX_PATH=<prefix>`. `compile_commands.json` is symlinked to `build/localvtk/compile_commands.json` for IDE tooling.

## Project layout

```
qml/          QML UI files (loaded as a QML module named "STORM")
src/          C++ backend
third-party/  Unused — kept for reference only (replaced by VTK's GUISupportQtQuick)
tests/        Unit tests (CTest)
icons/        SVG/PNG assets bundled as Qt resources
```

## Architecture

### C++ → QML boundary

All C++ types are registered in `Application::registerQmlTypes()` (`src/Application.cpp`):

| QML name | C++ class | Type |
|---|---|---|
| `ConfigManager` | `ConfigManager` | singleton (`AppConfig` module) |
| `AppProject` | `CurrentProject` | singleton (`AppConfig` module) — legacy, will be replaced by `ProjectManager` |
| `ProjectManager` | `ProjectManager` | singleton (`AppConfig` module) |
| `ShellRunner` | `ShellRunner` | singleton (`ShellRunner` module) |
| `ReadSTL` | `ReadSTL` | singleton (`ReadSTL` module) |
| `VtkViewport` | `VtkViewport` | QML_ELEMENT in `STORM` module — `import STORM 1.0` |

`ProjectViewItemModel` is a `QStandardItemModel` exposed as a context property named `"ProjectViewItemModel"` (currently unused by QML — the dock tabs replaced the tree view).

### UI layout (Main.qml)

```
ApplicationWindow  (title: "STORM — <projectName> [•]")
└── SplitView (horizontal)
    ├── Rectangle (width 250–650)
    │   └── Row
    │       ├── ProjectPanel (64 px wide) — vertical dock: General / Models / Materials / Boundaries tabs
    │       └── PropertiesPanel — shows content for selected dock tab (placeholder)
    └── SplitView (vertical, fills remaining width)
        ├── WorkspaceArea — TabBar: 3D View (VTK + overlay toolbar), Mesh, Results
        └── Console       — collapsible shell output log
```

The app opens directly into this layout, with no project loaded. OpenFOAM and ParaView paths are set in `PreferencesDialog`. `ProjectManager` and `ConfigManager` errors are shown by `ErrorDialog`, owned by `Main.qml`.

### ProjectManager (`src/ProjectManager.h/cpp`)

Owns the active `.foam` project file. Exposed as `ProjectManager` QML singleton in `AppConfig`.

**File format** — pretty-printed JSON:
```json
{
  "version": "1.0",
  "name": "cavity_flow",
  "solver": "simpleFoam",
  "created": "2026-06-27T10:00:00Z",
  "modified": "2026-06-27T10:05:00Z"
}
```

**Key properties** (all notifiable, bindable from QML):
- `projectName` — display name (also the stem of the `.foam` filename)
- `filePath` — absolute path to the `.foam` file
- `isModified` — true when unsaved changes exist (title bar shows `•`)
- `hasProject` — true when a project is open

**Key invokables**:
- `newProject(dirPath, name, solver)` — creates `<dir>/<name>.foam` and writes initial JSON
- `openProject(filePath)` — reads and parses an existing `.foam` file
- `saveProject()` — overwrites current file
- `saveProjectAs(filePath)` — writes to a new path
- `setSolver(solver)` — updates solver and marks project modified

Errors are reported via the `errorOccurred(message)` signal — QML connects to it to show a dialog.

### VTK rendering

`VtkViewport` extends VTK's built-in `QQuickVTKItem` (`GUISupportQtQuick` component, available since VTK 9.3). It uses `QML_ELEMENT` so it registers automatically in the `STORM` QML module — no manual `qmlRegisterType` call needed.

All VTK mutations must happen on the VTK render thread via `initializeVTK` or `dispatch_async`. Camera animations run on the Qt GUI thread via `QTimer` and lerp camera position/focal/up over 30 steps, pushing each frame to VTK via `dispatch_async`.

Graphics API is forced to **OpenGL** before `QGuiApplication` is created — required for VTK compatibility.

The 3D View toolbar (wireframe toggle + camera preset buttons) is rendered as a transparent overlay pinned to the bottom of the VTK viewport. The overlay `Item` passes pointer events through — only the `ToolButton` children consume their own hit area.

### ShellRunner

Runs shell commands asynchronously via `QProcess`. Streams stdout/stderr into the `output` property. QML Console binds directly to `ShellRunner.output`.

### ConfigManager

Persists settings (OpenFOAM path, ParaView path, dark mode) as JSON. Call `ConfigManager.save()` / `ConfigManager.load()` explicitly from QML.

## Conventions

- One QML file per component, all in `qml/`. No inline component definitions that exceed ~20 lines.
- `Style.qml` is a pragma Singleton — import it with `import "."` and reference as `Style.*` for all colors.
- No mocking in tests — the `ShellRunnerTest` runs against the real `QProcess`.
- Do not skip `--no-verify` on commits; hooks are intentional.

## Currently stubbed / in progress

- `ProjectPanel` dock tabs (General, Models, Materials, Boundaries) are visual only — selecting a tab shows a placeholder in `PropertiesPanel`. No real panel content yet.
- `PropertiesPanel` content is a placeholder per tab.
- Mesh and Results tabs in `WorkspaceArea` show placeholder text.
- `ProjectViewItemModel` / `CurrentProject` are legacy — not used by QML anymore but still registered. Plan to remove once `ProjectManager` covers all use cases.
- `.foam` file only stores `name`, `solver`, `created`, `modified` — geometry, boundary conditions, mesh references, and run history to be added incrementally.
- `File → New Project` is disabled: project creation and solver selection will become part of the main UI, and OpenFOAM will be embedded in the app. `ProjectManager::newProject` has no caller until then.
