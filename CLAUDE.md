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

## Building

```bash
# Configure
cmake --preset localvtk

# Build
cmake --build build/localvtk

# Run
./build/localvtk/appSTORM
```

The `localvtk` preset expects Qt6 and VTK installed under `~/.local`. `compile_commands.json` is symlinked to `build/localvtk/compile_commands.json` for IDE tooling.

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
| `AppProject` | `CurrentProject` | singleton (`AppConfig` module) |
| `ShellRunner` | `ShellRunner` | singleton (`ShellRunner` module) |
| `ReadSTL` | `ReadSTL` | singleton (`ReadSTL` module) |
| `VtkViewport` | `VtkViewport` | QML_ELEMENT in `STORM` module — `import STORM 1.0` |

`ProjectViewItemModel` is a `QStandardItemModel` exposed as a context property named `"ProjectViewItemModel"`.

### UI layout (Main.qml)

```
ApplicationWindow
└── SplitView (horizontal)
    ├── SplitView (vertical, width 300–600)
    │   ├── ProjectPanel  — tree view of simulation setup nodes
    │   └── PropertiesPanel — property editor (placeholder)
    └── SplitView (vertical, fills remaining width)
        ├── WorkspaceArea — tabbed: 3D View (VTK), Mesh, Results
        └── Console       — collapsible shell output log
```

The app starts with `WelcomeScreen` overlaid (full-screen). It hides itself after setup/project selection fires the `finished` signal.

### VTK rendering

`VtkViewport` extends VTK's built-in `QQuickVTKItem` (`GUISupportQtQuick` component, available since VTK 9.3). It uses `QML_ELEMENT` so it registers automatically in the `STORM` QML module — no manual `qmlRegisterType` call needed.

All VTK mutations must happen on the VTK render thread via `initializeVTK` or `dispatch_async`. Camera animations run on the Qt GUI thread via `QTimer` and lerp camera position/focal/up over 30 steps, pushing each frame to VTK via `dispatch_async`.

Graphics API is forced to **OpenGL** before `QGuiApplication` is created — required for VTK compatibility.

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

- `ProjectPanel` tree nodes (General, Models, Materials, Boundary Conditions) are static — no real OpenFOAM file I/O yet.
- `PropertiesPanel` content is a placeholder.
- Mesh and Results tabs in `WorkspaceArea` show placeholder text.
- Several `ProjectViewItemModel` nodes are commented out (Solution, Results branches).
- File → New/Open/Save Project menu items have no handlers yet.
