# Examples

Each folder here is an example project offered on STORM's start screen. Opening one copies it
into your projects folder as a new project (`vortexShed`, then `vortexShed_2`, ...), meshes it,
and leaves it on the Run tab, set up and ready to run; the bundled copy never changes.

| | | | |
|:-:|:-:|:-:|:-:|
| [<img src="flange/preview.png" width="200" alt="Flange" />](#flange)<br />[Flange](#flange) | [<img src="valve/preview.png" width="200" alt="Globe Valve" />](#globe-valve)<br />[Globe Valve](#globe-valve) | [<img src="gyroidLattice/preview.png" width="200" alt="Gyroid Lattice" />](#gyroid-lattice)<br />[Gyroid Lattice](#gyroid-lattice) | [<img src="heatSinkEnclosure/preview.png" width="200" alt="Heat Sink in an Enclosure" />](#heat-sink-in-an-enclosure)<br />[Heat Sink in an Enclosure](#heat-sink-in-an-enclosure) |
| [<img src="motorBike/preview.png" width="200" alt="Motorbike" />](#motorbike)<br />[Motorbike](#motorbike) | [<img src="shellAndTube/preview.png" width="200" alt="Shell and Tube" />](#shell-and-tube)<br />[Shell and Tube](#shell-and-tube) | [<img src="simpleHeatSink/preview.png" width="200" alt="Simple Heat Sink" />](#simple-heat-sink)<br />[Simple Heat Sink](#simple-heat-sink) | [<img src="vortexShed/preview.png" width="200" alt="Vortex Shedding" />](#vortex-shedding)<br />[Vortex Shedding](#vortex-shedding) |

The times below were measured on a 32-core desktop with OpenCFD's OpenFOAM v2606 (v2412 for
some); a laptop takes longer. The process counts are fixed when a project is created, and MPI
runs more processes than the computer has cores if it must.

## Flange

<img src="flange/preview.png" width="320" alt="Temperature in the flange at 3 s" />

Heat conducted through a steel flange from its hot bore: OpenFOAM's `basic/laplacianFoam/flange`
tutorial.

| | |
|---|---|
| Solver | laplacianFoam (transient heat conduction in a solid) |
| Geometry and mesh | The tutorial's ANSYS mesh `flange.ans` (from `tutorials/resources/geometry`), converted by Import Mesh with `ansysToFoam -scale 0.001`: 5,712 cells, patches `patch1` to `patch4` |
| Material | "Flange": k 160 W/m/K, ρ 8000 kg/m³, Cp 500 J/kg/K, which give the tutorial's DT of 4e-05 m²/s |
| Conditions | 273 K at the start; `patch2` at 273 K, the bore `patch4` at 573 K, `patch1` and `patch3` insulated |
| Run | 3 s in steps of 5 ms, written every 0.1 s, serial: a few seconds |
| Monitors | A probe of T in the flange, and its volume average |
| Checked | The probe at 315.038 K and the mean at 370.801 K at 3 s, as the tutorial's own run gives |
| Source | OpenFOAM-v2606, OpenCFD Ltd, GPL-3.0-or-later |

## Globe Valve

<img src="valve/preview.png" width="320" alt="Streamlines through the globe valve" />

Water through half of a globe valve, cut along its plane of symmetry, with its inlet pipe
extended by 2 diameters and its outlet by 4 (D = 76 mm).

| | |
|---|---|
| Solver | simpleFoam, k-ω SST |
| Geometry | `geometry/valve.stl`, 56,016 triangles in four solids: `inlet`, `outlet`, `symmetry`, `walls` (7 significant digits, still closed) |
| Mesh | snappyHexMesh in a 4 mm block (177 × 24 × 53), level 1 at the surface, 2 on the walls and features (150°), three layers on the walls, on 4 processes: 946,215 cells in about 1.5 min |
| Fluid | Water, ν 1e-6 m²/s |
| Conditions | 4.535 L/s into the inlet (the half valve's share), 5% intensity and a 5.3 mm mixing length; p = 0 at the outlet; symmetry on the cut |
| Numerics | Bounded linear upwind for U, limited corrected 0.333 laplacians, GAMG for p, relaxation p 0.3, U, k, ω 0.7 |
| Run | 2000 iterations written every 250 (the last three kept), on 4 processes |
| Monitors | The inlet's and outlet's mean p, the outlet's flow rate, y+ |
| Checked | 150 iterations whose residuals and inlet pressure (14.5 m²/s²) follow the original case's (15.0) |
| Source | The user's own case `valve_simulatoin` (its STL with the pipes extended) |

## Gyroid Lattice

<img src="gyroidLattice/preview.png" width="320" alt="Temperature through the gyroid lattice" />

Steady heat conduction through a gyroid sheet lattice in AlSi10Mg: 3 × 3 × 3 cells of 10 mm
between 2 mm plates (30 × 30 × 34 mm).

| | |
|---|---|
| Solver | laplacianFoam, made steady by overrides (`ddtSchemes steadyState`, so each step is an iteration) |
| Geometry | `geometry/lattice.obj`: the marching-cubes surface decimated from 1.48 million triangles to 150,000 (still closed, volume within 0.05%), its faces grouped as `bottom`, `top`, `sides`, `lattice_surface`; it becomes `lattice.stl` on opening |
| Mesh | snappyHexMesh inside the surface from a 0.5 mm block (62 × 62 × 70), level 1 at the surface and features, on 4 processes: 662,437 cells in about 1 min |
| Material | AlSi10Mg: k 130 W/m/K, ρ 2670 kg/m³, Cp 900 J/kg/K |
| Conditions | The top at 300 K; 50 W into the bottom, as the fixed gradient q / k = 433.106 K/m over its 888.04 mm² (laplacianFoam has no conductivity field for a heat flux condition); the sides and the lattice insulated |
| Run | 50 iterations, GAMG for T, limited corrected 0.5 schemes, on 4 processes: 7 s |
| Monitors | The bottom's average and maximum T |
| Checked | The bottom at 363.252 K on average and 364.013 K at most (the original case's 363.220 and 363.969) |
| Source | The user's own case `gyroid/lattice_conduction` (chtMultiRegionSimpleFoam on one solid region there) |

## Heat Sink in an Enclosure

<img src="heatSinkEnclosure/preview.png" width="320" alt="Temperature in the electronics enclosure" />

Two fans blow air through an electronics enclosure (300 × 200 × 100 mm) over a main board with
four vertical daughter cards and their components, and over a CPU under a finned aluminium heat
sink. From a STEP assembly of 42 parts.

| | |
|---|---|
| Solver | chtMultiRegionSimpleFoam: the air (fluid), the CPU and the heat sink (solids) |
| Geometry | `heatsink_enclosure.step` (also in `data/cad/`), kept as CAD. The air extracted with fluidx: the fan openings found as bores and plugged, the nine slots plugged by hand, every component left out as an obstacle (`geometry/air.step` and its ports). The CPU (32 × 32 × 3 mm) and the heat sink (90 × 80 mm, nine 2 mm fins 40 mm tall) as parts of their own. Each converted to STL already |
| Patches | `inlet` (both fans), `outlet` (the nine slots), `walls`; the CPU's face on the board, `CPU` |
| Mesh | snappyHexMesh in three regions from about 4 mm cells, level 2 at the surfaces and features, on 8 processes, split by splitMeshRegions: 1,861,247 cells in 2.5 min |
| Materials | Air (k-ω SST, gravity along -z); a silicon CPU (k 148 W/m/K, ρ 2330, Cp 712); an aluminium heat sink |
| Conditions | 3 m/s into both fans at 25 °C, the slots at 1 bar, walls adiabatic; 100 W into the CPU from the board; the interfaces coupled |
| Run | 300 iterations written every 100 (the last two kept), on 8 processes: 10 min |
| Monitors | The CPU's maximum temperature, the outlet's mean temperature |
| Checked | At 300 iterations the CPU is at 371.1 K at most and still warming (322 K at 50, 357 K at 200), and the air leaves 2.7 K above the inlet where 100 W would heat it by about 7.8 K at steady state: run on with Continue for the steady temperatures |
| Source | The user's own model `build_enclosure.py` (FreeCAD) |

## Motorbike

<img src="motorBike/preview.png" width="320" alt="Velocity around the motorbike" />

Air past a motorbike and rider at 20 m/s: OpenFOAM's `incompressible/simpleFoam/motorBike`
tutorial.

| | |
|---|---|
| Solver | simpleFoam, k-ω SST, started from potential flow (potentialFoam, 10 correctors) |
| Geometry | The tutorial's `motorBike.obj` (unzipped, 10 MB; it becomes an 80 MB STL on opening), its 67 parts one wall patch `motorBike` |
| Mesh | snappyHexMesh in the tutorial's 20 × 8 × 8 block, levels 5 to 6 at the bike and 6 on its features, a level-4 box around it, one layer on the bike and the ground, on 4 processes: 349,533 cells in about 1 min |
| Conditions | ν 1.5e-5 m²/s; 20 m/s at the inlet and along the moving ground; `inletOutlet` and p = 0 at the outlet; symmetry on the top and sides (the tutorial's slip) |
| Numerics | The tutorial's: bounded `linearUpwindV` for U, SIMPLEC, GAMG for p, smoothSolver for U, k, ω |
| Run | 500 iterations written every 100, on 4 processes: about 2.5 min |
| Monitors | Force coefficients on the bike (A 0.75 m², l 1.42 m), the y = 0 plane, y+ |
| Checked | Cd 0.401 and Cl 0.072 (the tutorial's own run with v2412: 0.418 and 0.069) |
| Source | OpenFOAM-v2606, OpenCFD Ltd, GPL-3.0-or-later |

## Shell and Tube

<img src="shellAndTube/preview.png" width="320" alt="Temperature in the shell and tube heat exchanger" />

Counter-flow in a shell and tube heat exchanger about 1.15 m long: hot water through the tubes,
cold water around them, through a stainless steel bundle of tubes, tubesheets, baffles, and tie
rods. From a STEP assembly.

| | |
|---|---|
| Solver | chtMultiRegionSimpleFoam: TubeFluid and ShellFluid (fluids), Bundle (solid) |
| Geometry | `Shell and Tube Heat exchanger.step` (also in `data/cad/`), kept as CAD. Both fluids extracted with fluidx in one extraction, the four nozzles plugged by hand and two plugs over a bolt hole the CAD cuts through the bottom nozzle: TubeFluid 6.90 L, ShellFluid 6.69 L. The bundle's five solids added as one merged part. Converted at 0.1 mm and 10°; the STLs are bundled as OBJs (3 MB in all) and become STLs on opening |
| Patches | `tubeInlet`, `tubeOutlet` (the axial nozzles), `shellInlet` (bottom), `shellOutlet` (top), `tubeWalls`, `shellWalls` |
| Mesh | snappyHexMesh in three regions from a 5 × 1.5 × 1.5 mm block (231 × 90 × 135), level 1 on the bundle (every interface) and features, on 8 processes, split by splitMeshRegions: 4,006,736 cells in about 7.5 minutes (TubeFluid 1,366,536, Bundle 889,439, ShellFluid 1,750,761); checkMesh flags 106 highly skewed faces (max 7.9), as the original case's mesh (7.6) |
| Materials | Hot water (ρ 977.8, Cp 4190, μ 4.04e-4, Pr 2.55) and cold water (995.7, 4178, 7.97e-4, 5.42) of constant density, k-ω SST; stainless 316 (ρ 8000, Cp 500, k 16.3) |
| Conditions | 93.4 L/min at 80 °C into the tubes, 60 L/min at 20 °C into the shell, outlets at 1 bar, walls adiabatic, the interfaces coupled |
| Numerics | Limited non-orthogonal correction (0.33) in every region, a momentum predictor, relaxation p_rgh 0.3, U 0.7, h 0.9 |
| Run | 100 iterations written every 50 (the last two kept), on 8 processes: about 12 minutes. The fronts are still moving through then; a converged duty takes thousands of iterations |
| Monitors | The mean temperature at each outlet |
| Checked | In STORM with OpenFOAM v2606: the shell side's outlet warms from 294.1 K at iteration 25 to 301.1 K at 100 (its inlet is at 293.15 K), the tube side's outlet still at 353.1 K (its inlet at 353.15 K), and every temperature between the inlets'. The picture is T on the plane y = 0 at iteration 100 |
| Source | The user's own OpenFOAM case `hx_case` (its materials, flow rates, and numerics) |

## Simple Heat Sink

<img src="simpleHeatSink/preview.png" width="320" alt="Temperature on the plane through the heat sink" />

Air through a rectangular channel (200 × 80 × 30 mm) over a copper heat sink heated at its
base. From a STEP assembly.

| | |
|---|---|
| Solver | chtMultiRegionSimpleFoam: the air (fluid), the heat sink (solid) |
| Geometry | `simpleHeatSink.step` (also in `data/cad/`), kept as CAD. The air extracted with fluidx, plugs over the channel's ends (`port_0`, `port_1`); the heat sink's bodies as a part of their own. Each converted to STL already |
| Mesh | snappyHexMesh in two regions from a 50 × 50 × 20 block, level 2 at the surfaces and features, on 4 processes, split by splitMeshRegions: 733,383 cells in under a minute |
| Materials | Air, laminar, gravity along -z; copper |
| Conditions | 0.2 m/s at 300 K into `port_0`, `port_1` at 1 bar; the channel walls by convection (h 10 W/m²/K to 293.15 K); 1000 W/m² into the heat sink's base |
| Run | 500 iterations written every 100 (the last two kept), on 4 processes: 3.5 min |
| Monitors | The interface's mean temperature, the outlet's uniformity of T |
| Checked | The interface at 311.17 K on average, the copper between 311.0 and 311.3 K |
| Source | The user's own STORM project of the STEP file |

## Vortex Shedding

<img src="vortexShed/preview.png" width="320" alt="Vortex street behind the cylinder" />

Flow past a cylinder at Re = 100: OpenFOAM's `incompressible/pimpleFoam/LES/vortexShed`
tutorial.

| | |
|---|---|
| Solver | pimpleFoam, Spalart-Allmaras DDES with van Driest's filter width |
| Mesh | The tutorial's own `blockMeshDict`: 123,200 cells |
| Conditions | ν 1e-5 m²/s; the tutorial's conditions, with symmetry on the top and bottom (the tutorial's slip) |
| Numerics | Backward in time, LUST, 5 outer correctors with U and ν̃ relaxed by 0.8, an adjustable step at Co 0.6 |
| Run | 200 s written every second (the last 50 kept), on 4 processes |
| Monitors | The cylinder's forces and coefficients, a probe in the wake |
| Checked | Δt about 0.0115 s at Co 0.6; the tutorial's Courant number (0.57 at t = 0.1 s) |
| Source | OpenFOAM-v2606, OpenCFD Ltd, GPL-3.0-or-later |

## What a folder holds

Each is bundled into the app under `:/storm/examples/<folder>/`:

- `example.json`: its `title`, a one-line `description`, its `source`, and how its mesh
  is made: `"mesh": "blockMesh"`, from the case's own `system/blockMeshDict`, or
  `"snappyHexMesh"`, STORM's own from the project's settings and STLs, started once the
  view has read them, or `"import"`, a mesh file in its `case/` converted by Import Mesh and
  checked, given by `meshImport`: `{"format": <a MeshImport format>, "file": <in case/>,
  "scale": <to metres>}`
- `preview.png`: the card's picture (480 × 285)
- `project.json`: entries of the project's `.storm` file, laid over a new project's:
  `solver` and `physics` (the solver's settings, conditions, numerics, run controls, and
  monitors), and for a snappyHexMesh example `geometry`, `stlPatches`, `meshingMethod`,
  `blockMesh`, and `snappyHexMesh`, so STORM writes the rest of the case; `cad` for CAD
  items, each with the STL it became and that conversion's `convertedHash`, so nothing is
  converted on opening (a fluid's fluidx `job` may come with it, its `cad` path relative)
- `geometry/` (optional): the STLs `geometry` lists, ASCII, with a solid per patch, and the
  STEP files `cad` names, copied into the project's `geometry/`; an `.obj` there becomes the
  `.stl` of its name (a solid per group, as Import Geometry converts it), for a surface whose
  STL is too large to bundle
- `case/`: only what STORM does not write, such as `system/blockMeshDict`, a mesh file to
  import, a `README.md`, and an empty `case.foam`; no mesh or results
