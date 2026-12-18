# Examples

Each folder here is an example project offered on STORM's start screen. Opening one copies it
into your projects folder as a new project (`vortexShed`, then `vortexShed_2`, ...), meshes it,
and leaves it on the Run tab, set up and ready to run; the bundled copy never changes.

| | | | |
|:-:|:-:|:-:|:-:|
| [<img src="damBreak/preview.png" width="200" alt="Dam Break" />](#dam-break)<br />[Dam Break](#dam-break) | [<img src="damBreak3D/preview.png" width="200" alt="Dam Break 3D" />](#dam-break-3d)<br />[Dam Break 3D](#dam-break-3d) | [<img src="dropletImpact/preview.png" width="200" alt="Droplet Impact" />](#droplet-impact)<br />[Droplet Impact](#droplet-impact) | [<img src="flange/preview.png" width="200" alt="Flange" />](#flange)<br />[Flange](#flange) |
| [<img src="damBreak4phase/preview.png" width="200" alt="Four-Phase Dam Break" />](#four-phase-dam-break)<br />[Four-Phase Dam Break](#four-phase-dam-break) | [<img src="valve/preview.png" width="200" alt="Globe Valve" />](#globe-valve)<br />[Globe Valve](#globe-valve) | [<img src="gyroidLattice/preview.png" width="200" alt="Gyroid Lattice" />](#gyroid-lattice)<br />[Gyroid Lattice](#gyroid-lattice) | [<img src="heatSinkEnclosure/preview.png" width="200" alt="Heat Sink in an Enclosure" />](#heat-sink-in-an-enclosure)<br />[Heat Sink in an Enclosure](#heat-sink-in-an-enclosure) |
| [<img src="mixerVessel2D/preview.png" width="200" alt="Mixer Vessel" />](#mixer-vessel)<br />[Mixer Vessel](#mixer-vessel) | [<img src="mixingTank/preview.png" width="200" alt="Mixing Tank" />](#mixing-tank)<br />[Mixing Tank](#mixing-tank) | [<img src="motorBike/preview.png" width="200" alt="Motorbike" />](#motorbike)<br />[Motorbike](#motorbike) | [<img src="risingBubble/preview.png" width="200" alt="Rising Bubble" />](#rising-bubble)<br />[Rising Bubble](#rising-bubble) |
| [<img src="shellAndTube/preview.png" width="200" alt="Shell and Tube" />](#shell-and-tube)<br />[Shell and Tube](#shell-and-tube) | [<img src="simpleHeatSink/preview.png" width="200" alt="Simple Heat Sink" />](#simple-heat-sink)<br />[Simple Heat Sink](#simple-heat-sink) | [<img src="sloshingTank/preview.png" width="200" alt="Sloshing Tank" />](#sloshing-tank)<br />[Sloshing Tank](#sloshing-tank) | [<img src="vortexShed/preview.png" width="200" alt="Vortex Shedding" />](#vortex-shedding)<br />[Vortex Shedding](#vortex-shedding) |
| [<img src="weirOverflow/preview.png" width="200" alt="Weir Overflow" />](#weir-overflow)<br />[Weir Overflow](#weir-overflow) |    |    |    |

The times below were measured on a 32-core desktop with OpenCFD's OpenFOAM v2606 (v2412 for
some); a laptop takes longer. The process counts are fixed when a project is created, and MPI
runs more processes than the computer has cores if it must.

## Dam Break

<img src="damBreak/preview.png" width="320" alt="The water column at 0.3 s" />

A column of water collapses onto a small obstacle in a tank open at the top: OpenFOAM's
`multiphase/interFoam/laminar/damBreak` tutorial.

| | |
|---|---|
| Solver | interFoam (two phases, volume of fluid), laminar |
| Geometry and mesh | The tutorial's `blockMeshDict` (0.584 m square, 14.6 mm deep, 2-D): 2,268 cells, patches `leftWall`, `rightWall`, `lowerWall`, `atmosphere`, and `frontAndBack` (empty; blockMesh's default patch, named) |
| Phases | water (ρ 1000 kg/m³, ν 1e-6 m²/s) and air (ρ 1, ν 1.48e-5), σ 0.07 N/m; g (0 −9.81 0), as y is up in the tutorial |
| Conditions | The walls no slip; the top the Atmosphere preset (p_rgh total pressure 0, U pressure inlet-outlet, air flowing back in) |
| Start | setFields: a box of water 0.1461 × 0.292 m in the corner |
| Run | 1 s from an adjustable step (Co 1, interface Co 1), written every 0.02 s, serial: about half a minute |
| Monitors | Phase volumes (the water's) |
| Checked | Preview Starting Fields gives 324 of 2,268 cells of water, 646.1 cm³; the water's fraction goes from 0.1302 to 0.1275 by 1 s as spray leaves through the top, as the tutorial's own run gives (0.1302 to 0.1274, v2606) |
| Source | OpenFOAM-v2606, OpenCFD Ltd, GPL-3.0-or-later |

## Dam Break 3D

<img src="damBreak3D/preview.png" width="320" alt="The free surface at 0.3 s, coloured by velocity" />

A block of water collapses in a 1 m tank open at the top, and the mesh is refined at the free
surface as it moves: the water block of OpenFOAM-12's `incompressibleVoF/damBreak3D`, in STORM's
own cube.

| | |
|---|---|
| Solver | interFoam, laminar, with refinement at the free surface (Physics → Phases): v2606's `dynamicRefineFvMesh`, 12's `refiner` |
| Geometry and mesh | STORM's `blockMeshDict`: a 1 m cube of 32 × 32 × 32 = 32,768 hexahedra; patches `walls` (the sides and bottom) and `atmosphere` (the top) |
| Phases | water and air, σ 0.07 N/m; g (0 0 −9.81) |
| Conditions | The walls no slip; the top the Atmosphere preset |
| Start | setFields: a box of water 0.6 × 0.1875 × 0.75 m in a corner (84.4 L) |
| Refinement | One level where 0.001 < α < 0.999, every step, at most 200,000 cells: 53,418 cells at 0.3 s, 101,032 at 0.6 s |
| Run | 0.6 s, Co 0.5, interface Co 0.5, written every 0.02 s, on 4 processes: about 2 min; then `reconstructParMesh` and `reconstructPar`, as the mesh differs at each time |
| Monitors | Phase volumes |
| Checked | In the app (v2606): the water 83.49 L at 0.3 s (the picture: the free surface, climbing the far wall) and 83.36 L at 0.6 s, as some spray leaves through the top. Two levels reached about 340,000 cells by 0.5 s and steps of 0.14 ms after the splash, too slow for an example |
| Source | STORM |

## Droplet Impact

<img src="dropletImpact/preview.png" width="320" alt="The crater and crown 8 ms after impact" />

A 4 mm drop of water falls at 2 m/s into a pool 10 mm deep and throws up a crown. Its start
shows two kinds of region at once: the pool filled to a level, and a sphere given a velocity of
its own.

| | |
|---|---|
| Solver | interFoam, laminar |
| Geometry and mesh | STORM's `blockMeshDict`: a 40 × 30 mm section in x and z, 0.25 mm deep (2-D), 160 × 120 = 19,200 cells of 0.25 mm; patches `walls` (the sides and bottom), `atmosphere` (the top), `frontAndBack` (empty) |
| Phases | water and air, σ 0.07 N/m |
| Start | setFields: everything below z = 10 mm water (a level), then a sphere of 2 mm radius at z = 16 mm, water moving at (0 0 −2) m/s |
| Run | 20 ms, the step at most 50 µs (surface tension's capillary limit on these cells is about 130 µs), written every 0.5 ms, on 4 processes: about 10 s |
| Monitors | Phase volumes |
| Checked | Water 103.2 mm³ at the start, the pool's and the drop's; the drop's crater and its crown at 8 ms (the picture). A planar section: the drop is a cylinder, so the splash is not an axisymmetric drop's |
| Source | STORM |

## Flange

<img src="flange/preview.png" width="320" alt="Temperature in the flange at 3 s" />

Heat conducted through a steel flange from its hot bore: OpenFOAM's `basic/laplacianFoam/flange`
tutorial.

| | |
|---|---|
| Solver | laplacianFoam (transient heat conduction in a solid) |
| Geometry and mesh | The tutorial's ANSYS mesh `flange.ans` (from `tutorials/resources/geometry`), converted by Import Mesh with `ansysToFoam -scale 0.001`: 5,712 cells; its patches `patch1` to `patch4` renamed `outerSurface`, `mountingFace`, `boltSeats`, and `bore` |
| Material | "Flange": k 160 W/m/K, ρ 8000 kg/m³, Cp 500 J/kg/K, which give the tutorial's DT of 4e-05 m²/s |
| Conditions | 273 K at the start; `mountingFace` at 273 K, the `bore` at 573 K, `outerSurface` and `boltSeats` insulated |
| Run | 3 s in steps of 5 ms, written every 0.1 s, serial: a few seconds |
| Monitors | A probe of T in the flange, and its volume average |
| Checked | The probe at 315.038 K and the mean at 370.801 K at 3 s, as the tutorial's own run gives |
| Source | OpenFOAM-v2606, OpenCFD Ltd, GPL-3.0-or-later |

## Four-Phase Dam Break

<img src="damBreak4phase/preview.png" width="320" alt="The four phases at 0.5 s, each cell in its main phase's colour" />

Columns of water and oil, the water over a pool of mercury, collapse in a tank open to the air:
OpenFOAM's `multiphase/multiphaseInterFoam/laminar/damBreak4phase` tutorial.

| | |
|---|---|
| Solver | multiphaseInterFoam (four phases, each with a fraction), laminar |
| Geometry and mesh | The tutorial's `blockMeshDict` (damBreak's tank, 2-D): 2,268 cells, patches `leftWall`, `rightWall`, `lowerWall`, `atmosphere`, and `frontAndBack` (empty; blockMesh's default patch, named) |
| Phases | water (ρ 1000 kg/m³, ν 1e-6 m²/s), oil (ρ 500, ν 1e-6), mercury (ρ 13529, ν 1.125e-7), and air (ρ 1, ν 1.48e-5), the last the gas; σ 0.07 N/m for every pair; g (0 −9.81 0) |
| Conditions | The walls no slip with Contact Angle (All Phases) at 90°; the top the Atmosphere preset (air flowing back in) |
| Start | setFields, the tutorial's three boxes: water 0.1461 × 0.292 m, oil beside it, then mercury along the bottom 0.1 m under the water |
| Numerics | The tutorial's upwind for div(ρφ,U): linear upwind splashes more oil out of the top |
| Run | 2 s, Co 0.5, interface Co 0.5, written every 0.02 s, serial: about a minute |
| Monitors | Phase volumes |
| Checked | In the app (v2606): at 2 s water 425.8, oil 540.2, and mercury 220.3 cm³, the tutorial's own run 425.8, 581.3, and 220.3 cm³ (more oil splashes out through the top in STORM's run); on 4 processes 425.7, 540.9, and 220.3 cm³. The picture: Postprocessing's Phases, each cell in its main phase's colour, at 0.5 s |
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
| Conditions | 3 m/s into both fans at 25 °C, the slots at 1 bar, walls adiabatic; 100 W released evenly in the CPU's volume (a heat source, `constant/CPU/fvOptions`), its face on the board insulated; the interfaces coupled |
| Run | 300 iterations written every 100 (the last two kept), on 8 processes: 10 min |
| Monitors | The CPU's maximum temperature, the outlet's mean temperature |
| Checked | At 300 iterations the CPU is at 370.2 K at most and still warming (321 K at 50, 357 K at 200), and the air leaves 2.7 K above the inlet where 100 W would heat it by about 7.8 K at steady state: run on with Continue for the steady temperatures |
| Source | The user's own model `build_enclosure.py` (FreeCAD) |

## Mixer Vessel

<img src="mixerVessel2D/preview.png" width="320" alt="The four phases after four seconds, seen from above" />

Water, oil, mercury, and air, a quadrant each, stirred by a four-blade rotor inside four
baffles: OpenFOAM's `multiphase/multiphaseInterFoam/laminar/mixerVessel2D` tutorial.

| | |
|---|---|
| Solver | multiphaseInterFoam with a rotating zone (MRF), laminar |
| Geometry and mesh | The tutorial's `blockMeshDict.m4`, expanded by m4 (0.2 m across, 10 mm deep, 2-D): 3,072 cells, its blocks' cell zone `rotor`; patches `rotor` and `stator` (walls), `front` and `back` (empty) |
| Phases | water, oil, mercury, and air, as Four-Phase Dam Break's; σ 0.07 N/m for every pair. The tutorial has no gravity; here g is (0 0 −9.81), along the empty direction, which changes nothing in the flow |
| Conditions | The stator no slip, the rotor Rotating Wall (MRF) (MRFnoSlip on OpenFOAM 12); every fraction zero gradient |
| Rotating zone | The mesh's `rotor`, at 2.2831853 rad/s about z |
| Start | setFields: water at x > 0, y > 0, oil at x > 0, y < 0, mercury at x < 0, y < 0, the rest air |
| Numerics | The tutorial's: limited linear for div(ρφ,U), PIMPLE without the momentum predictor, 4 correctors |
| Run | 4 s, Co 0.5, interface Co 0.5, written every 0.125 s, on 4 processes: about half a minute |
| Monitors | Phase volumes |
| Checked | In the app (v2606): every phase 75.34 cm³, a quarter of the vessel, from start to end; at 4 s each phase is the main one in as many cells as in the tutorial's own run within 2.5%, the fractions 3 to 5% apart on average. The picture: Phases at 4 s from above |
| Source | OpenFOAM-v2606, OpenCFD Ltd, GPL-3.0-or-later |

## Mixing Tank

<img src="mixingTank/preview.png" width="320" alt="The free surface dipping around the shaft" />

A cylindrical tank half full of water, stirred by a flat four-blade impeller at 200 rpm: the
free surface dips into a vortex around the shaft. The geometry was made in FreeCAD; the
impeller turns in a rotating frame (MRF).

| | |
|---|---|
| Solver | interFoam with a rotating zone (MRF), laminar |
| Geometry | `geometry/tank.stl` (solids `side`, `bottom`, `top`: D 0.3 m, H 0.3 m) and `geometry/impeller.stl` (blades 0.1 m across, 20 mm tall, 4 mm thick, on a hub at z = 48 to 72 mm, the shaft up to z = 0.28 m), written by FreeCAD 1.1's `freecadcmd` from its own solids |
| Mesh | snappyHexMesh inside the tank from 6 mm cells, the impeller at level 1 and the features at level 1, on 8 processes: 112,392 cells in 16 s ("Mesh OK"); patches `tankWalls` (side and bottom), `atmosphere` (the top), `impeller` |
| Phases | water and air, σ 0.07 N/m |
| Conditions | The tank's walls no slip, the impeller's Rotating Wall (MRF) (OpenFOAM 12 stops without it; v2606 turns the walls in the zone by itself); the top the Atmosphere preset |
| Rotating zone | A cylinder of radius 65 mm from z = 35 to 85 mm made into the cell zone `rotor` by topoSet (6,800 cells), turning at 20.944 rad/s (200 rpm) about z |
| Start | setFields: everything below z = 0.15 m water (a level) |
| Run | 3 s, Co 1, the step at most 1 ms, written every 0.05 s, on 8 processes: about 3.5 min |
| Monitors | Phase volumes |
| Checked | The water's volume held at 0.010563 m³ throughout (its fraction 0.4995); the surface dips at the shaft by 3 s (the picture). Laminar at a Reynolds number of about 33,000: a sketch of the flow, not a prediction of the vortex's depth |
| Source | STORM |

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

## Rising Bubble

<img src="risingBubble/preview.png" width="320" alt="The bubble at 3 s" />

A bubble rises and deforms in a heavier liquid: the benchmark of Hysing et al. (2009), test
case 1, a standard check of a volume-of-fluid solver.

| | |
|---|---|
| Solver | interFoam, laminar |
| Geometry and mesh | STORM's `blockMeshDict`: 1 × 2 m in x and z, 12.5 mm deep (2-D), 80 × 160 = 12,800 cells (h = 1/80); patches `topAndBottom` (no slip), `sides` (slip), `frontAndBack` (empty) |
| Phases | "Heavy liquid" ρ 1000, ν 0.01 (μ 10) and "Light liquid" ρ 100, ν 0.01 (μ 1), σ 24.5 N/m; g 0.98 m/s² down z |
| Start | setFields: everything the heavy liquid, a sphere of radius 0.25 m at (0.5 0 0.5) the light one |
| Run | 3 s, the step at most 0.5 ms, written every 0.05 s, serial: about 2.5 min. With steps of up to 10 ms, which the Courant number alone allows, the bubble rose 10% too slowly: surface tension's capillary waves need steps below about 2.6 ms here |
| Monitors | A probe of α and U at (0.5 0 1.0), and phase volumes |
| Checked | The bubble's centroid at 1.067 m at 3 s (Hysing: 1.081) and its rise velocity at most 0.237 m/s near 0.9 s (Hysing: 0.2417 at 0.92 s), from the saved fields; the liquid's volume steady to 1 part in 10⁸ |
| Source | S. Hysing et al., "Quantitative benchmark computations of two-dimensional bubble dynamics", Int. J. Numer. Meth. Fluids 60 (2009) 1259–1288 |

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
| Geometry | `simpleHeatSink.step` (also in `data/cad/`), kept as CAD. The air extracted with fluidx, plugs over the channel's ends (`port_0`, `port_1`, which make the patches `inlet` and `outlet`); the heat sink's bodies as a part of their own. Each converted to STL already |
| Mesh | snappyHexMesh in two regions from a 50 × 50 × 20 block, level 2 at the surfaces and features, on 4 processes, split by splitMeshRegions: 733,383 cells in under a minute |
| Materials | Air, laminar, gravity along -z; copper |
| Conditions | 0.2 m/s at 300 K into the `inlet`, the `outlet` at 1 bar; the channel walls by convection (h 10 W/m²/K to 293.15 K); 1000 W/m² into the heat sink's base |
| Run | 500 iterations written every 100 (the last two kept), on 4 processes: 3.5 min |
| Monitors | The interface's mean temperature, the outlet's uniformity of T |
| Checked | The interface at 311.17 K on average, the copper between 311.0 and 311.3 K |
| Source | The user's own STORM project of the STEP file |

## Sloshing Tank

<img src="sloshingTank/preview.png" width="320" alt="The surface half a period later" />

Water released with its surface tilted 10° sloshes from side to side in a closed tank. Its
start is a level surface tilted: everything below a plane through the tank's middle.

| | |
|---|---|
| Solver | interFoam, laminar |
| Geometry and mesh | STORM's `blockMeshDict`: a tank 1 m wide and 0.6 m tall in x and z, 10 mm deep (2-D), 100 × 60 = 6,000 cells; patches `walls` and `frontAndBack` (empty) |
| Phases | water and air, σ 0.07 N/m |
| Conditions | Closed: every wall no slip, the pressure's level set at a point in the air (0.5 0 0.55) |
| Start | setFields: everything below the plane through (0.5 0 0.25) with up (0.1736 0 0.9848), 0.25 m deep on average, high on the left |
| Run | 6 s, Co 0.5, interface Co 0.5, written every 0.05 s, serial: about 10 s |
| Monitors | Probes of α and p_rgh at the walls at z = 0.3 m, and phase volumes |
| Checked | Water 2.500 L at the start (2,500 of 6,000 cells) and at the end; the left wall's probe wetted every 1.43, 1.32, and 1.41 s, about linear theory's first mode, T = 2π/√(g k tanh k h) = 1.40 s with k = π/L |
| Source | STORM |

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

## Weir Overflow

<img src="weirOverflow/preview.png" width="320" alt="Velocity over the weir at 60 s" />

Water flows over a weir and down a spillway into a channel: OpenFOAM's
`multiphase/interFoam/RAS/weirOverflow` tutorial, with STORM's free-surface inlet and outlet.

| | |
|---|---|
| Solver | interFoam, k-ε |
| Geometry and mesh | The tutorial's `blockMeshDict` (a 108 × 54 m section, 1 m deep, 2-D): 5,080 cells; patches `inlet`, `outlet`, `lowerWall`, `atmosphere`, `frontAndBack` (empty; blockMesh's default patch, named) |
| Phases | water and air, σ 0.07 N/m; g (0 −9.81 0) |
| Conditions | `inlet` the Free-Surface Inlet, 75 m³/s of water per metre of width (U `variableHeightFlowRateInletVelocity`, α `variableHeightFlowRate`), k 4.14e-3 and ε 4.39e-5 fixed; `outlet` the Free-Surface Outlet; `atmosphere` the Atmosphere; `lowerWall` no slip with wall functions |
| Start | setFields: a box of water 18 × 20 m upstream of the weir |
| Run | 60 s, Co 0.2, interface Co 0.2, written every second, serial: about 4.5 min |
| Monitors | Phase volumes |
| Checked | The water's fraction goes from 0.0717 to 0.2378 at 60 s; the tutorial's own run on v2606, 0.0717 to 0.2357. STORM's case differs in the convection of U (linear upwind for the tutorial's linear), the inlet's p_rgh (fixed flux for zero gradient), and semi-implicit MULES |
| Source | OpenFOAM-v2606, OpenCFD Ltd, GPL-3.0-or-later |

## What a folder holds

The volume-of-fluid examples (Dam Break, Droplet Impact, Mixing Tank, Rising Bubble, Sloshing Tank) are
written by `scripts/examples/make_vof_examples.py`, and the mixing tank's STLs by FreeCAD from
`scripts/examples/mixing_tank.py`; their pictures were taken in STORM after a run.

Each is bundled into the app under `:/storm/examples/<folder>/`:

- `example.json`: its `title`, a one-line `description`, its `source`, and how its mesh
  is made: `"snappyHexMesh"`, STORM's own from the project's settings and STLs, started
  once the view has read them, or `"import"`, a mesh file in its `case/` converted by Import
  Mesh and checked, given by `meshImport`: `{"format": <a MeshImport format>, "file": <in
  case/>, "scale": <to metres>}`. A blockMesh example is an import of its dictionary,
  `{"format": "blockMesh", "file": "system/blockMeshDict"}`, as Import Mesh's blockMeshDict
  format brings one in: blockMesh runs on it where it is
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
