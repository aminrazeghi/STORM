<p align="center">
  <img src="icons/icons/storm_png_icons/storm_icon_256.png" width="96" height="96" alt="STORM" />
</p>

<h1 align="center">STORM</h1>

<p align="center"><em>Simulation Toolkit for OpenFOAM Runs and Monitoring</em></p>

<p align="center">
  <strong>A desktop app for OpenFOAM: from CAD to results in one window.</strong><br />
  Import geometry, extract the fluid domain, mesh it, set up the physics, run the solver and watch
  it converge, then look at the flow, without writing a dictionary by hand. Every case STORM
  writes is a normal OpenFOAM case that also runs from a terminal.
</p>

<div align="center">

[![Download for Linux][badge-linux]][releases]
[![Download for Windows][badge-windows]][releases]

</div>

<p align="center">
  <a href="https://github.com/aminrazeghi/STORM/actions/workflows/build.yml"><img src="https://github.com/aminrazeghi/STORM/actions/workflows/build.yml/badge.svg" alt="Build" /></a>
  <a href="https://github.com/aminrazeghi/STORM/releases/latest"><img src="https://img.shields.io/github/v/release/aminrazeghi/STORM?label=release" alt="Latest release" /></a>
  <a href="https://github.com/aminrazeghi/STORM/releases"><img src="https://img.shields.io/github/downloads/aminrazeghi/STORM/total?label=downloads" alt="Downloads" /></a>
  <a href="#licence"><img src="https://img.shields.io/badge/licence-MIT%20OR%20Apache--2.0-blue" alt="Licence: MIT OR Apache-2.0" /></a>
  <a href="https://github.com/aminrazeghi/STORM/stargazers"><img src="https://img.shields.io/github/stars/aminrazeghi/STORM?style=flat" alt="Stars" /></a>
</p>

![STORM opening the Globe Valve example: snappyHexMesh meshes half a globe valve to 946,215 cells on 4 processes, simpleFoam runs with live residuals and pressure monitors, then Postprocessing shows pressure and velocity on the walls and streamlines through the valve](docs/screenshots/valve-example.gif)

*The Globe Valve example, recorded in STORM 0.2.1 with OpenFOAM v2606: meshed by snappyHexMesh
to 946,215 cells on 4 processes, then 250 iterations of simpleFoam with k-ω SST, stopped there
for the recording, and the results in the same window. The meshing and the run are sped up 20×
and 40×.*

![STORM showing OpenFOAM's motorbike tutorial after a simpleFoam run, seen from the side: the rider and bike in see-through grey on the y = 0 plane coloured by velocity in sixteen bands, the stagnation point red at the helmet and the slow wake blue behind, a horizontal legend below, and the Colours & Legend section beside the project tree](docs/screenshots/motorbike-results.png)

*OpenFOAM's motorbike tutorial, opened from STORM's examples: meshed by snappyHexMesh to 349,611
cells in about three minutes, then potentialFoam and 500 iterations of simpleFoam with k-ω SST on 4
processes (OpenFOAM v2606; both alongside another case's run on the same machine). The view shows
the y = 0 plane coloured by velocity (0 to 28 m/s): the stagnation point at the helmet and the wake
behind the rider. The run's drag coefficient is 0.397; the tutorial's own run gives 0.418.*

> **Early release.** STORM is young and changing fast. The workflow below works end to end for
> steady and transient incompressible flow, buoyant flow, VoF, and conjugate heat transfer, but
> expect rough edges, and check your results as you would any CFD: a run that finishes is not
> proof of a correct solution.

## Download

- **Linux (x86_64):** the AppImage or the tar.gz from the [latest release][releases]. Both ship
  their own OpenFOAM (OpenCFD's) and Open MPI, so nothing else needs installing. Preferences can
  switch to an OpenFOAM already on the computer. They need a glibc at least as new as Ubuntu
  24.04's.
- **Windows (x64):** an installer, also on the [releases page][releases], with OpenCFD's Windows
  build of OpenFOAM and MS-MPI. **It has not been tested yet**: please report what you find.

OpenFOAM cannot read paths with spaces or non-ASCII characters, so keep projects (and the app)
somewhere without them. STORM says so when a path won't work.

Projects are saved as `.storm` files. The Windows installer makes them open with STORM when
double-clicked; on Linux, **Preferences → Projects → Open .storm Files with STORM** does the same
for your user (and follows the AppImage if you move or update it). Projects from earlier versions,
saved as `.foam`, still open, and are renamed to `.storm` as they do.

## What it does

![The Run tab after the motorbike run: every step done, the residuals falling over 500 iterations, and live graphs of the force coefficients (Cd 0.397, Cl 0.077) and y+ beside the bike's surface mesh](docs/screenshots/motorbike-run.png)

- **Geometry:** STL, OBJ and STEP import. Name patches by clicking surfaces in the view, split an
  STL by angle, check, clean, subset, scale, rotate and translate it with OpenFOAM's own tools.
  Leave a geometry out of meshing by suppressing it.
- **CAD and fluid domains:** STEP files stay as CAD. Extract the fluid volume an assembly encloses,
  such as a valve's, with [fluidx](third-party/fluidx/STORM.md): openings are found and plugged,
  each plug becomes an inlet or outlet patch, and the point inside the fluid is set for you. Cut a
  symmetric model in half by a plane you drag in the view; the cut becomes a symmetry patch.
- **Meshing:** a background block sized around the geometry with a live preview, then
  snappyHexMesh (refinement per patch, feature edges, a refinement box, boundary layers, on
  several MPI processes, in one run or step by step) or cfMesh (`cartesianMesh`, `tetMesh`,
  `pMesh`). Or import a mesh made elsewhere: Fluent, Gmsh, STAR-CD, ANSYS, I-DEAS, GAMBIT,
  TetGen, Netgen and more. `checkMesh` reports each quality measure against its limit.
- **Physics:** a wizard that narrows the solvers by what you are simulating, or pick one by name.
  simpleFoam, pimpleFoam, pisoFoam, icoFoam, buoyantSimpleFoam, buoyantPimpleFoam, interFoam,
  multiphaseInterFoam, laplacianFoam (heat conduction in a solid), and chtMultiRegionSimpleFoam
  and chtMultiRegionFoam (conjugate heat transfer between fluid and solid regions) write complete
  cases.
  Turbulence (RANS and LES), materials, gravity, phases, the reference pressure, and volumetric heat
  sources (W or W/m³, in a region or a part of it).
- **Boundary and initial conditions:** each patch by its role (inlet, outlet, wall, ...) with
  presets (Atmosphere for a free surface), every field's condition editable, uniform initial
  values, potentialFoam initialisation, and setFields regions (a liquid filled to a level, level
  or tilted, a box, sphere, cylinder, or a closed STL, each with a velocity of its own if wanted)
  placed with arrows in the view, and a preview of the starting fields and each phase's volume.
- **Numerics and run control:** schemes, linear solvers, SIMPLE/PIMPLE controls, the interface's
  MULES controls and Courant number for volume of fluid, relaxation and convergence criteria, each change marked and resettable, with an Advanced table of every entry.
- **Running and monitoring:** run serially or in parallel with live residuals, stop and continue,
  and add monitors by purpose: probes, forces and coefficients, flow rates, patch averages,
  uniformity index, minima and maxima, Courant number, y+, time averages, phase volumes. Each is drawn live in a
  panel of graphs.
- **Results:** fields on the patches with a legend, isosurfaces (the free surface in one click,
  with each phase's volume), a cutting plane and streamlines,
  each coloured by its own field or a solid colour, with a choice of colour map, bands, and
  legend, played through the saved times; or open the case in ParaView.
- **Undo and export:** every geometry and meshing step can be undone, and Export for HPC writes
  the case with an `Allrun` of the exact commands STORM ran, to rerun it (finer, or elsewhere) on
  a cluster.
- **Both OpenFOAMs:** case generation knows the differences between OpenCFD's releases (v2306 to
  v2606 tested) and the Foundation's (11 onward, tested on 12), and offers only what the OpenFOAM in use has.

## Examples

The start screen opens seventeen examples as new projects, meshed and ready to run. Each is described
in detail, with what it was checked against, in [examples/README.md](examples/README.md).

| | | |
|:-:|---|---|
| <img src="examples/simpleHeatSink/preview.png" width="200" alt="Simple Heat Sink" /> | **[Simple Heat Sink](examples/README.md#simple-heat-sink)** | Conjugate heat transfer from a STEP file: air through a channel cools a copper heat sink heated at its base. The air extracted with fluidx, two regions, chtMultiRegionSimpleFoam. |
| <img src="examples/heatSinkEnclosure/preview.png" width="200" alt="Heat Sink in an Enclosure" /> | **[Heat Sink in an Enclosure](examples/README.md#heat-sink-in-an-enclosure)** | Two fans blow air through an electronics box of 42 parts over a 100 W CPU and its finned aluminium heat sink: three regions, k-ω SST, chtMultiRegionSimpleFoam. |
| <img src="examples/shellAndTube/preview.png" width="200" alt="Shell and Tube" /> | **[Shell and Tube](examples/README.md#shell-and-tube)** | A shell and tube heat exchanger: hot water in the tubes, cold water around them, through a stainless steel bundle. Both fluids extracted from one STEP assembly, about 4 million cells in three regions. |
| <img src="examples/gyroidLattice/preview.png" width="200" alt="Gyroid Lattice" /> | **[Gyroid Lattice](examples/README.md#gyroid-lattice)** | Steady heat conduction through a gyroid lattice block: 50 W in at the bottom, the top held at 300 K, meshed inside with snappyHexMesh. |
| <img src="examples/motorBike/preview.png" width="200" alt="Motorbike" /> | **[Motorbike](examples/README.md#motorbike)** | OpenFOAM's `simpleFoam/motorBike` tutorial: air past a motorbike and rider at 20 m/s, k-ω SST, started from potential flow. |
| <img src="examples/valve/preview.png" width="200" alt="Globe Valve" /> | **[Globe Valve](examples/README.md#globe-valve)** | Water through half a globe valve, 4.5 L/s, steady k-ω SST, with flow-rate and pressure monitors. |
| <img src="examples/flange/preview.png" width="200" alt="Flange" /> | **[Flange](examples/README.md#flange)** | OpenFOAM's `laplacianFoam/flange`: heat conducted through a flange from its bore at 573 K, its mesh imported from an ANSYS file. |
| <img src="examples/vortexShed/preview.png" width="200" alt="Vortex Shedding" /> | **[Vortex Shedding](examples/README.md#vortex-shedding)** | OpenFOAM's `pimpleFoam/LES/vortexShed`: a cylinder at Re 100 shedding vortices, Spalart-Allmaras DDES. |
| <img src="examples/damBreak/preview.png" width="200" alt="Dam Break" /> | **[Dam Break](examples/README.md#dam-break)** | OpenFOAM's `interFoam/laminar/damBreak`: a column of water collapses onto an obstacle in a tank open to the atmosphere. |
| <img src="examples/damBreak3D/preview.png" width="200" alt="Dam Break 3D" /> | **[Dam Break 3D](examples/README.md#dam-break-3d)** | A block of water collapses in a 1 m tank, the mesh refined at the free surface as it moves (`dynamicRefineFvMesh`, or the Foundation's `refiner`), on 4 processes. |
| <img src="examples/sloshingTank/preview.png" width="200" alt="Sloshing Tank" /> | **[Sloshing Tank](examples/README.md#sloshing-tank)** | Water released with its surface tilted 10° sloshes in a closed tank, at the period linear theory gives. |
| <img src="examples/risingBubble/preview.png" width="200" alt="Rising Bubble" /> | **[Rising Bubble](examples/README.md#rising-bubble)** | Hysing's benchmark, test case 1: a bubble rises and deforms in a heavier liquid, to within 2% of the reference. |
| <img src="examples/dropletImpact/preview.png" width="200" alt="Droplet Impact" /> | **[Droplet Impact](examples/README.md#droplet-impact)** | A 4 mm drop hits a pool at 2 m/s and throws up a crown: a pool filled to a level and a moving drop as its start. |
| <img src="examples/weirOverflow/preview.png" width="200" alt="Weir Overflow" /> | **[Weir Overflow](examples/README.md#weir-overflow)** | OpenFOAM's `interFoam/RAS/weirOverflow`: 75 m³/s of water over a weir and down a spillway, through a free-surface inlet and outlet, k-ε. |
| <img src="examples/mixingTank/preview.png" width="200" alt="Mixing Tank" /> | **[Mixing Tank](examples/README.md#mixing-tank)** | A tank half full of water stirred by an impeller made in FreeCAD at 200 rpm (MRF): the free surface dips at the shaft. |
| <img src="examples/damBreak4phase/preview.png" width="200" alt="Four-Phase Dam Break" /> | **[Four-Phase Dam Break](examples/README.md#four-phase-dam-break)** | OpenFOAM's `multiphaseInterFoam/laminar/damBreak4phase`: water, oil, mercury, and air collapse together, with a contact angle on the walls. |
| <img src="examples/mixerVessel2D/preview.png" width="200" alt="Mixer Vessel" /> | **[Mixer Vessel](examples/README.md#mixer-vessel)** | OpenFOAM's `multiphaseInterFoam/laminar/mixerVessel2D`: four phases stirred by a rotor turning in its own zone (MRF). |

![STORM's start screen: New Project, Open, the examples with their pictures, and recent projects](docs/screenshots/start.png)

## Tutorials

Step-by-step tutorials, each a numbered screenshot per action, build a case from nothing in STORM:

- [Flange](docs/tutorials/flange/README.md): heat conduction in a solid, its mesh imported from an ANSYS file.
- [Motorbike](docs/tutorials/motorbike/README.md): air past a motorbike: an OBJ surface, snappyHexMesh with layers, simpleFoam, and its drag.
- [Rising Bubble](docs/tutorials/rising-bubble/README.md): two-phase flow with interFoam, checked against Hysing's benchmark.
- [Heat Sink in an Enclosure](docs/tutorials/heat-sink-enclosure/README.md): conjugate heat transfer from a STEP assembly: the air extracted, three regions, a 100 W CPU.

## Build from source

You need CMake 3.21+, a C++17 compiler, Qt 6.8+ (Quick, Quick Controls, Concurrent), VTK 9.3+
with its `GUISupportQtQuick` module, and an OpenFOAM installation to run anything. OpenCASCADE
7.8+ adds STEP import and fluid-domain extraction; without it STORM builds without them.

```sh
git clone https://github.com/aminrazeghi/STORM.git
cd STORM
git submodule update --init                       # inja, which configuring needs
scripts/setup_dependencies.sh                     # optional: builds VTK 9.4 into ~/.local
cmake --preset release -DCMAKE_PREFIX_PATH=~/.local
cmake --build --preset release
ctest --preset release                            # tests; real-OpenFOAM ones need STORM_TEST_BASHRC
./build/release/appSTORM
```

`--new <folder>`, `--open <file>` and `-p <processes>` start STORM on a new project or a file;
`STORM_CLI=1 appSTORM --help` lists them. [CLAUDE.md](CLAUDE.md) describes the code in detail:
how it is organised, what each part does, and how it is tested.

### Packages

```sh
packaging/package-linux.sh            # release build, AppImage and tar.gz in dist/
packaging/package-linux.sh --help     # options, and what can be overridden
```

On Windows, in PowerShell 7 with Visual Studio 2022 (C++), CMake and 7-Zip:

```powershell
packaging/ci/install-deps-windows.ps1   # Qt, VTK, OpenCASCADE, OpenFOAM for Windows, MS-MPI, Inno Setup (into C:\deps)
packaging/package-windows.ps1           # release build and dist/storm-<version>-windows-x86_64-setup.exe
```

Pushing a tag `v<version>` that matches the version in `qml/AboutDialog.qml` builds both on
GitHub and publishes a release; "Run workflow" in the Actions tab builds any branch without
releasing.

## Contributing

Bug reports, test cases and pull requests are welcome. If a case STORM writes does not run, or
runs differently from the same case set up by hand, please open an issue with the project's
`.foam` file and the log from `case/logs/`.

## Licence

STORM is licensed under either of

- the [MIT License](LICENSE-MIT), or
- the [Apache License, Version 2.0](LICENSE-APACHE),

at your option. This includes the copy of fluidx in `third-party/fluidx`.

Unless you explicitly state otherwise, any contribution you intentionally submit for inclusion
in STORM, as defined in the Apache-2.0 licence, is dual-licensed as above, without any additional
terms or conditions.

Third-party code keeps its own licence: inja and nlohmann/json (MIT) in the source, and in the
packages Qt (LGPL-3.0), VTK (BSD-3-Clause), OpenCASCADE (LGPL-2.1 with its exception), OpenFOAM
(GPL-3.0) and Open MPI or MS-MPI. The packages ship OpenFOAM and MPI as separate programs that
STORM runs; their licence files and source links are inside the packages, next to STORM's.

This project is not approved or endorsed by OpenCFD Limited, producer and distributor of the
OpenFOAM software via www.openfoam.com, and owner of the OPENFOAM® and OpenCFD® trademarks.

[releases]: https://github.com/aminrazeghi/STORM/releases/latest
[badge-linux]: https://img.shields.io/badge/Linux-AppImage-E95420?style=for-the-badge&logo=linux&logoColor=white
[badge-windows]: https://img.shields.io/badge/Windows-Installer-0078D6?style=for-the-badge&logo=data%3Aimage%2Fsvg%2Bxml%3Bbase64%2CPHN2ZyB4bWxucz0iaHR0cDovL3d3dy53My5vcmcvMjAwMC9zdmciIHZpZXdCb3g9IjAgMCAyNCAyNCIgZmlsbD0id2hpdGUiPjxwYXRoIGQ9Ik0yIDJoOS41djkuNUgyek0xMi41IDJIMjJ2OS41aC05LjV6TTIgMTIuNWg5LjVWMjJIMnpNMTIuNSAxMi41SDIyVjIyaC05LjV6Ii8%2BPC9zdmc%2B
