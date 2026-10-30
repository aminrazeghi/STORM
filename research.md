# Ryujin — Research Notes

## OpenFOAM background

OpenFOAM is an open-source CFD toolbox. It has no native GUI; cases are plain directories containing dictionaries (`system/`, `constant/`, `0/`). Ryujin's job is to wrap this file-based workflow in a UI similar to ANSYS Fluent.

### Key concepts

- **Case directory** — root folder of a simulation. Contains `system/controlDict`, `system/fvSchemes`, `system/fvSolution`, `constant/transportProperties`, and time directories (e.g. `0/`).
- **Solver** — an executable (e.g. `simpleFoam`) invoked from the case root. Ryujin runs solvers via `ShellRunner`.
- **blockMesh / snappyHexMesh** — mesh generation utilities run before the solver.
- **ParaView** — post-processing tool; Ryujin stores its path in `ConfigManager.paraviewPath` for later integration.

### Solvers currently exposed in the UI

| Solver | Use case |
|---|---|
| `simpleFoam` | Steady-state incompressible turbulent flow |
| `pimpleFoam` | Transient incompressible turbulent flow (PIMPLE algorithm) |
| `icoFoam` | Transient incompressible laminar flow (Newtonian) |
| `interFoam` | Two-phase immiscible flow (VOF method) |
| `rhoSimpleFoam` | Steady-state compressible turbulent flow |

## VTK integration approach

Ryujin uses `QQuickVtkItem` (from `third-party/`) to embed a VTK render window inside a Qt Quick scene. This bridge is needed because VTK's `QVTKOpenGLNativeWidget` is a QWidget and cannot be placed directly inside a QML scene graph.

Key constraint: VTK renders into its own OpenGL context on a separate thread. Qt Quick also uses OpenGL. To avoid conflicts, the app forces `QSGRendererInterface::OpenGLRhi` and uses `QVTKRenderWindowAdapter::defaultFormat()` as the surface format before any window is created.

STL import pipeline:
```
FileDialog (QML) → ReadSTL::read() → vtkSTLReader → vtkPolyDataMapper → vtkActor → vtkRenderer
```

Camera animation: on `setCameraView(name)`, the current camera state is captured on the VTK thread, then a 30-step linear interpolation runs on the Qt GUI thread via `QTimer` at ~16 ms intervals, writing back to VTK each tick.

## UI/UX design reference

The panel layout mirrors ANSYS Fluent's three-panel design:

```
┌──────────────────────────────────────────────┐
│  Menu Bar                                    │
├──────────┬───────────────────────────────────┤
│ Project  │  WorkspaceArea (3D / Mesh /       │
│ Panel    │  Results tabs)                    │
│ (tree)   │                                   │
├──────────┤                                   │
│Properties│                                   │
│ Panel    │                                   │
├──────────┼───────────────────────────────────┤
│          │  Console (collapsible)             │
└──────────┴───────────────────────────────────┘
```

All panel dividers are `SplitView` handles (1 px, color from `Style.handleColor`). The left column (Project + Properties) is vertically stacked in a nested `SplitView` with `orientation: Qt.Vertical`.

## Theming

`Style.qml` is a singleton that reads `ConfigManager.isDarkMode` reactively. All QML files use `Style.*` color properties — no hardcoded colors except a few legacy items (`#3399ff` selection highlight in `ProjectPanel`, `#ff4444` abort text in `Console`).

Material theme variant (`Material.Dark` / `Material.Light`) is set on `ApplicationWindow` and propagates to all `QtQuick.Controls.Material` components automatically.

## Configuration storage

`ConfigManager` reads/writes a JSON file. Path is resolved via `QStandardPaths::AppConfigLocation` (typically `~/.config/Ryujin/`). Properties:

```json
{
  "isDarkMode": false,
  "openFoamPath": "/opt/openfoam10",
  "openFoamPaths": ["/opt/openfoam10"],
  "paraviewPath": "/usr/bin/paraview"
}
```

`openFoamPaths` accumulates all paths ever configured — intended for future multi-version support.

## Planned features (inferred from commented-out code)

- **Solution branch** in project tree: Methods, Controls, Monitors, Initialization, Run Calculation
- **Results branch**: Contours, Vectors, Pathlines, Plots, Animations, Reports
- **Mesh import**: OpenFOAM native mesh, Fluent mesh, `inv` format
- **STEP import** alongside STL
- **ParaView launch** from within the app

## Build system notes

- CMake preset `localvtk` targets a developer machine with Qt6 + VTK under `~/.local`.
- `QT_QML_GENERATE_QMLLS_INI ON` generates `.qmlls.ini` for the QML language server automatically on each `qt6_add_qml_module` call.
- Tests use CTest; currently one test file: `tests/ShellRunnerTest.cpp`.
- The `third-party/` directory is its own CMake subdirectory building a static library `qquickvtkitem`, linked privately into `appRyujin`.
