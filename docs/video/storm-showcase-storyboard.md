# STORM showcase: storyboard for social media

**Goal:** show how much STORM covers, not how to use it. That means fluid volumes pulled out of real assemblies,
meshes from simple to multi-region, and a range of OpenFOAM solvers with results that hold up. The globe valve
opens and closes the film, and the middle is a run of galleries.

**Audience:** engineers who know CFD, or want to, and find OpenFOAM hard to set up.

**Tone:** fast, confident, and visual. Each shot shows one thing working. Text is a short label plus one number, and
every number has been run (see [Claims check](#claims-check)).

**Pieces:**

| Piece | Length | Where | Frame |
|---|---|---|---|
| Hero film | about 2:10 | YouTube, LinkedIn, the website | 16:9, 1920×1080 |
| Clip series (7 clips) | 15–25 s each | LinkedIn, X, Shorts, Reels: one a week | 1:1 or 9:16 |
| Teaser | 15 s | Shorts, Reels, TikTok | 9:16 |

All three are cut from the same recordings, so each shot below is recorded once.

**Music:** driving electronic, about 110 BPM. Cut on the beat in the galleries and slow down for the valve at either
end. **No voice is needed**: the text column works as on-screen captions. Subtitle it anyway.

**Label strip:** each gallery shot has a lower-third, the same style throughout:
`solver · physics` on the first line and `the number` on the second. For example:
`interFoam · free surface, adaptive mesh` / `32³ cells → 101,032 as it runs`.

---

## Hero film (about 2:10)

`REC` says what to record, and from which project or example.

### 0 · Hook (0:00–0:06)

| # | Time | On screen | Text | REC |
|---|---|---|---|---|
| 0.1 | 0:00–0:04 | Eight results at 0.5 s each, cut on the beat: motorbike streamlines, dam break splash, shell and tube temperature, four-phase dam break, vortex street, mixing tank, gyroid lattice, CPU heat sink | **CAD to CFD. No terminal.** | Postprocessing of each example, pre-run |
| 0.2 | 0:04–0:06 | STORM logo on the dark view grid | **STORM** — Simulation Toolkit for OpenFOAM Runs and Monitoring | Welcome screen with the logo laid over it |

### 1 · Real CAD, as it comes (0:06–0:18)

| # | Time | On screen | Text | REC |
|---|---|---|---|---|
| 1.1 | 0:06–0:09 | Import Geometry → the globe valve's STEP file; the assembly appears and the view fits to it | Import STEP as CAD, in its own units. | `data/cad/globe_valve.step` (33 bodies) |
| 1.2 | 0:09–0:13 | The shell and tube assembly. Filter the body list by "bolt" and tick all, so 32 bolts and nuts light up cyan; then Delete Ticked and they're gone | Clean up assemblies in place. | `Shell and Tube Heat exchanger.step`: Parts section, Delete Ticked |
| 1.3 | 0:13–0:16 | Tick the bundle's five solids → Combine Ticked → one body | Combine bodies into one solid. | Same project: Combine Ticked |
| 1.4 | 0:16–0:18 | Select a body in the tree → X-ray around it → Isolate | Inspect body by body. | Tree: select, X, H |

### 2 · Fluid extraction gallery (0:18–0:52), the centrepiece

Three assemblies in a row, each harder than the one before. Keep the same camera move each time: the solid CAD,
then the bodies go see-through, then the blue fluid appears inside.

| # | Time | On screen | Text | REC |
|---|---|---|---|---|
| 2.1 | 0:18–0:22 | Globe valve → Extract Fluid Domain…; orange plugs appear on the openings; Skip Through-Holes leaves the bolt holes open | The fluid isn't in the CAD. **STORM finds it.** | Fluid Domain section on the valve |
| 2.2 | 0:22–0:27 | Extract Fluid (time-lapse with a clock); the blue volume fills the valve; the ports turn into coloured patches | **Globe valve: 2.82 L of fluid, in about a minute.** | Extract Fluid, then Add to Project and the Meshing tab's conversion |
| 2.3 | 0:27–0:31 | Heat sink enclosure: 42 parts (boards, cards, chips, a finned heat sink, fans). Pick Face, one click on the back wall, and nine slot plugs appear at once | **Nine slots. One click.** | `heatsink_enclosure.step`: Pick Face (All Openings) on the back wall |
| 2.4 | 0:31–0:36 | Extract → the air fills the box around every component; the components stay as obstacles | The air around every component, sealed at 11 openings: 4.76 L. | Extract Fluid on the enclosure (time-lapse) |
| 2.5 | 0:36–0:42 | Shell and tube: extract once; the tube side and the shell side show as two regions in different colours. Keep the first as one fluid, then New Fluid and keep the other | **Two fluids from one assembly.** Tube side 6.90 L, shell side 6.69 L. | The Shell and Tube flow (as `ShellAndTubeTest` builds it): Fluid Domain, New Fluid |
| 2.6 | 0:42–0:46 | Add the bundle as a solid region. All three regions appear together, each in its colour | Fluid, fluid, solid. Ready for conjugate heat transfer. | Geometry: region Solid on the bundle |
| 2.7 | 0:46–0:52 | Split by Plane on the valve: drag the orange plane to the middle, Split; the half is capped with a purple symmetry patch | Symmetric? Cut it in half and mesh half the cells. | Split by Plane on the valve's STEP |

### 3 · Meshing gallery (0:52–1:10)

| # | Time | On screen | Text | REC |
|---|---|---|---|---|
| 3.1 | 0:52–0:56 | Valve: the "Ready to mesh?" checklist all green → Generate Mesh. The button's label runs through Refining… Snapping… Adding layers… (time-lapse) | One click. Parallel, with boundary layers. | Globe Valve example, 4 processes |
| 3.2 | 0:56–0:59 | The slice slides through the valve's cells, showing the refinement and the wall layers | **946,215 cells. Mesh OK.** | Mesh Quality → slice |
| 3.3 | 0:59–1:03 | Shell and tube mesh: three regions in their colours, then the tree's region rows | **Multi-region: 4.0 million cells, three regions.** | Shell and Tube example, mesh shown |
| 3.4 | 1:03–1:06 | Motorbike surface mesh, refined at the bike, with a slice at y = 0 | snappyHexMesh around 67 parts. 349,533 cells. | Motorbike example |
| 3.5 | 1:06–1:08 | Gyroid lattice: the sheet lattice meshed inside | Inside a 3-D-printed lattice: 662,437 cells. | Gyroid Lattice example |
| 3.6 | 1:08–1:10 | Import Mesh's format list (Fluent, Gmsh, STAR-CD, ANSYS…) → the flange appears | Or bring a mesh from anywhere. | Flange example: Import Mesh section |

### 4 · Describe the physics, not the solver (1:10–1:18)

| # | Time | On screen | Text | REC |
|---|---|---|---|---|
| 4.1 | 1:10–1:14 | Solver wizard: questions slide by, one click each; answers collect as chips at the top | Describe the physics. | SolverWizard on a new project |
| 4.2 | 1:14–1:16 | The suggestion card → Use | STORM picks the OpenFOAM solver. | Solver card |
| 4.3 | 1:16–1:18 | Grid of the 11 solver cards, appearing one after another | **11 OpenFOAM solvers, set up in the window.** | Solver browser, or the cards laid out in editing |

### 5 · Solver gallery (1:18–1:52)

About 3 s per shot, each with the label strip. Each one is a pre-run example opened in Postprocessing and played
with the time controls. Where the example compares with a published result, show both numbers.

| # | Time | On screen | Label strip | REC |
|---|---|---|---|---|
| 5.1 | 1:18–1:21 | Motorbike: streamlines and the y = 0 plane coloured by U | `simpleFoam · k-ω SST, external aero` / **Cd 0.401 · OpenFOAM's tutorial: 0.418** | Motorbike |
| 5.2 | 1:21–1:24 | Vortex street behind the cylinder, played | `pimpleFoam · LES (DDES)` / Vortex shedding at Re 100 | Vortex Shedding |
| 5.3 | 1:24–1:27 | Dam Break 3D with mesh edges on: the refinement follows the splash | `interFoam · free surface, adaptive mesh` / 32³ cells → 101,032 as it runs | Dam Break 3D, Show the mesh's edges |
| 5.4 | 1:27–1:30 | Four-phase dam break: water, oil, mercury, and air, each in its colour | `multiphaseInterFoam · four phases` / Water, oil, mercury, air | Four-Phase Dam Break, Phases colouring |
| 5.5 | 1:30–1:33 | Weir overflow: water over the weir | `interFoam · k-ε, free-surface inlet` / **Water fraction 0.2378 · tutorial: 0.2357** | Weir Overflow |
| 5.6 | 1:33–1:36 | Rising bubble taking its shape, with the benchmark's numbers | `interFoam · surface tension` / **Hysing benchmark: rise 0.237 · reference 0.2417** | Rising Bubble |
| 5.7 | 1:36–1:39 | Mixing tank: the free surface dips at the turning impeller | `interFoam + rotating zone (MRF)` / Impeller at 200 rpm | Mixing Tank |
| 5.8 | 1:39–1:43 | Shell and tube: T on the plane y = 0, hot tube side and cool shell side, the bundle between | `chtMultiRegionSimpleFoam · conjugate heat transfer` / Two fluids and a steel bundle, 4.0 M cells | Shell and Tube |
| 5.9 | 1:43–1:46 | Enclosure: T on the CPU and its finned heat sink, air streamlines from the fans | `chtMultiRegionSimpleFoam · electronics cooling` / CPU at 100 W, fans at 3 m/s | Heat Sink in an Enclosure |
| 5.10 | 1:46–1:49 | Flange warming from the bore; then the gyroid lattice's T | `laplacianFoam · conduction` / **Flange mean T 370.8 K, the same as OpenFOAM's run** | Flange, Gyroid Lattice |
| 5.11 | 1:49–1:52 | The power-law pipe's velocity profile on the exact curve (a plot laid over the view) | `non-Newtonian · power law` / **Within 0.15% of the exact solution** | `tests/benchmarks/powerLawPipe` (see the notes) |

### 6 · Set up and watch it run (1:52–2:00)

Fast and on the beat. This is a reminder that all of the gallery was done in the window.

| # | Time | On screen | Text | REC |
|---|---|---|---|---|
| 6.1 | 1:52–1:54 | Boundary Conditions: click a patch letter, choose a preset; the patch lights up | Boundary conditions by role. | Valve |
| 6.2 | 1:54–1:56 | From Database: the polymer melts, the steels | 21 fluids, 22 solids built in. | Transport Properties |
| 6.3 | 1:56–2:00 | Run: the residuals fall and the monitor graphs fill (time-lapse with a clock) | Run on your cores. Watch it live. | Globe Valve example, Run tab with graphs |

### 7 · Close (2:00–2:10)

| # | Time | On screen | Text | REC |
|---|---|---|---|---|
| 7.1 | 2:00–2:03 | The valve again, pressure on its walls and a contour plane through it (bookend to 1.1) | From CAD… | Valve, Postprocessing |
| 7.2 | 2:03–2:06 | File browser on `case/` (`0/`, `constant/`, `system/`), then Export for HPC → `Allrun` in an editor | **…to a real OpenFOAM case.** Take it to your cluster. | The case folder and an exported `Allrun` |
| 7.3 | 2:06–2:10 | Logo; "OpenFOAM included. Linux: AppImage, deb, rpm, Arch."; the link | **STORM** · the download link | End card (see [Before publishing](#before-publishing)) |

---

## Clip series

Each clip stands alone: a hook line in the first second, one capability, a number, then the logo. Post one a week
and link the hero film. They reuse the hero's recordings, cropped to the view and the panel.

| # | Title (hook text) | Length | Shots | Closing number |
|---|---|---|---|---|
| 1 | **The fluid isn't in the CAD.** | 20 s | 1.1, 2.1, 2.2, 3.1 | 2.82 L in about a minute |
| 2 | **Nine slots. One click.** | 15 s | 2.3, 2.4, then 5.9 | 4.76 L of air, sealed at 11 openings |
| 3 | **Two fluids and a solid, from one STEP file.** | 25 s | 1.2, 1.3, 2.5, 2.6, 3.3, 5.8 | 4.0 M cells, three regions |
| 4 | **Free surfaces, from the window.** | 20 s | 5.3, 5.4, 5.7, 5.6, Export Animation | 32³ → 101,032 cells as it runs |
| 5 | **Checked against OpenFOAM's own tutorials.** | 20 s | 5.1, 5.5, 5.10, 5.11; each number side by side with the reference | Cd 0.401 / 0.418 |
| 6 | **Describe the physics. Not the solver.** | 15 s | 4.1, 4.2, 4.3 | 11 solvers |
| 7 | **From the window to the cluster.** | 15 s | 6.3, 7.2, a parallel run's step list | An `Allrun` of every command |

## Teaser (15 s, vertical)

1. 0–4 s — The enclosure CAD, then the air appears around every component: **"The fluid isn't in the CAD."**
2. 4–8 s — The shell and tube's three regions, then its mesh: **"STORM finds it, meshes it…"**
3. 8–12 s — Dam break splash, then the motorbike's streamlines: **"…and solves it with OpenFOAM."**
4. 12–15 s — Logo and link.

---

## Recording notes

- **Window:** 1920×1080, the app maximised, dark theme, and the frame-rate counter off (Preferences → Theme). Use a
  clean projects folder. Keep the Console collapsed unless the shot is about it.
- **How to record:** each REC line is short enough for the replay script used for the flange tutorial (`replay.py`:
  the pointer glides to each control, and every step's time is logged). Record each shot on its own and edit them
  together.
- **Pre-run everything in the solver gallery.** Open each example and run it once beforehand. The long ones, with
  this machine's times:

  | Example | Meshing | Run |
  |---|---|---|
  | Shell and Tube | 7.5 min, 8 processes | 100 iterations in 12 min |
  | Heat Sink in an Enclosure | 2.5 min | 300 iterations in 10 min |
  | Motorbike | about 1 min | about 2.5 min |
  | Weir Overflow | — | 4.3 min |
  | Dam Break 3D | — | about 2 min |

  The rest take under a minute.
- **Extraction shots (2.x)** are live, not pre-run: the fluid appearing is the point. Time-lapse the wait with a clock
  in the corner ("1:10 real time"). The valve takes about 70 s. Time the enclosure and the shell and tube during the
  take, and put the real time on screen.
- **Shell and tube (1.2, 1.3, 2.5, 2.6):** record it from a fresh import of the STEP file, following the steps
  `ShellAndTubeTest` takes. The example project has these steps done already, so use it for 3.3 and 5.8 only.
- **Power-law pipe (5.11):** this is a benchmark in the tests, not an example. Make a project from
  `tests/benchmarks/powerLawPipe` (import its blockMeshDict, then simpleFoam, laminar, power law with K 1 and
  n 0.5), run it, and plot the profile against the exact curve in editing. Otherwise drop the shot and keep 5.10.
- **Gallery look:** keep the same camera move and timing for every gallery shot (a slow orbit of about 15° over the
  shot), so the galleries read as a set.
- **Pointer:** enlarge it or add a soft halo, and add a click ripple on each click.

## Claims check

Use only what has been run. Every figure comes from `CLAUDE.md` and `examples/README.md`.

| Claim | Source |
|---|---|
| Globe valve fluid: 2,818,811 mm³ (2.82 L) in about 70 s | Fluid domain, "Checked" |
| Enclosure: one click on the back wall plugs the nine slots; the air sealed at all eleven openings, 4.76 L | Fluid domain, "Every opening of a face" |
| Shell and tube: tube side 6.90 L, shell side 6.69 L, from one extraction | Solvers, "The shell and tube end to end" |
| 32 bolts and nuts deleted, the bundle combined into one solid | CAD, "Bodies as a part" |
| Valve mesh: 946,215 cells, Mesh OK | Examples, Globe Valve |
| Shell and tube mesh: 4,006,736 cells in three regions | Examples, Shell and Tube |
| Motorbike: 349,533 cells; Cd 0.401 against the tutorial's 0.418 | Examples, Motorbike |
| Gyroid lattice: 662,437 cells | Examples, Gyroid Lattice |
| Dam Break 3D: 32³ cells, 101,032 at the end, refined as it runs | Examples, Dam Break 3D |
| Weir overflow: water fraction 0.2378 against the tutorial's 0.2357 | Examples, Weir Overflow |
| Rising bubble: peak rise 0.237 against Hysing's 0.2417 | Examples, Rising Bubble |
| Flange mean T 370.8 K, the same as OpenFOAM's own run | Examples, Flange |
| Power-law pipe: velocity profile within 0.15% of the exact solution | Power-law flow in a pipe |
| 11 solvers whose cases STORM writes and runs | Solvers, Generated so far |
| 21 fluids and 22 solids | Materials database |
| Linux packages with OpenFOAM included | Packaging |

### Before publishing

The repository is private for now, so the end card needs a link people can open, such as a release page or a
website. Only say "open source" once the code is public. It is licensed MIT or Apache-2.0.

### Don't say

- **"Windows":** the installer has not been run on Windows.
- **A temperature for the enclosure's CPU:** the run was still warming (371 K at 300 iterations). Show the colours and
  leave the number out.
- **"ESI and Foundation" for conjugate heat transfer:** the CHT solvers are ESI only. The single-region solvers run on
  both.
- **"Accurate" or "validated" in general:** give the comparison where there is one, with both numbers.
- **Anything about convergence beyond the residuals falling.**
