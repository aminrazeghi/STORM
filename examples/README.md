# Examples

Each folder here is an example project offered on the welcome screen, bundled into
the app under `:/storm/examples/<folder>/`:

- `example.json`: its `title`, a one-line `description`, its `source`, and how its mesh
  is made: `"mesh": "blockMesh"`, from the case's own `system/blockMeshDict`, or
  `"snappyHexMesh"`, STORM's own from the project's settings and STLs, started once the
  view has read them, or `"import"`, a mesh file in its `case/` converted by Import Mesh and
  checked, given by `meshImport`: `{"format": <a MeshImport format>, "file": <in case/>,
  "scale": <to metres>}`
- `preview.png`: the card's picture
- `project.json`: entries of the project's `.storm` file, laid over a new project's:
  `solver` and `physics` (the solver's settings, conditions, numerics, run controls, and
  monitors), and for a snappyHexMesh example `geometry`, `stlPatches`, `meshingMethod`,
  `blockMesh`, and `snappyHexMesh`, so STORM writes the rest of the case
- `geometry/` (optional): the STLs `geometry` lists, and STEP files a `cad` entry names, ASCII, with a solid per patch, copied
  into the project's `geometry/`; an `.obj` there becomes the `.stl` of its name (a solid
  per group, as Import Geometry converts it), for a surface whose STL is too large to
  bundle
- `case/`: only what STORM does not write, such as `system/blockMeshDict`, and an empty
  `case.foam`; no mesh or results

Opening an example copies it into the projects folder as a new project of that name
(`vortexShed`, then `vortexShed_2`, ...), so the bundled one never changes.

`valve` is half of a globe valve (water, k-ω SST, simpleFoam; see its `case/README.md`),
from the case in `ryujin_examples/valve_simulatoin`: its STL with the pipes extended
(`splitSTL.py` there), written with 7 significant digits (still closed: every edge has two
triangles), and its meshing, conditions, numerics, and monitors in `project.json`.

`motorBike` is OpenFOAM-v2606's `incompressible/simpleFoam/motorBike` tutorial
(GPL-3.0-or-later, OpenCFD Ltd): its `motorBike.obj` (from `tutorials/resources/geometry`,
unzipped: 10 MB, an 80 MB STL once converted) and its setup in `project.json`, the 67
parts one wall patch `motorBike` (see CLAUDE.md for what differs).

`flange` is OpenFOAM-v2606's `basic/laplacianFoam/flange` tutorial (GPL-3.0-or-later,
OpenCFD Ltd): its mesh, `flange.ans` from `tutorials/resources/geometry` (the same file as
Foundation 12's), converted by `ansysToFoam -scale 0.001`, and its setup in `project.json`;
the tutorial's DT of 4e-05 m²/s comes from a material of κ 160, ρ 8000, Cp 500 (see its
`case/README.md`).

`gyroidLattice` is the user's own case `gyroid/lattice_conduction` (a gyroid sheet lattice
made by `gyroid_geometry.py`, run there with chtMultiRegionSimpleFoam on one solid region): its
surface `geometry/lattice.obj`, decimated from 1.48 million triangles to 150,000 (still closed,
volume within 0.05%) with the faces regrouped as `bottom`, `top`, `sides`, and
`lattice_surface` and written to 7 significant digits (5.6 MB); laplacianFoam made steady, its
bottom's 50 W as a fixed gradient q / k (see its `case/README.md`).

`simpleHeatSink` is the user's own STORM project of the STEP assembly in
`data/cad/simpleHeatSink.step` (a copper heat sink in an air channel): the STEP kept as CAD
with what was made of it in STORM, the fluid fluidx extracted (its ports' STEPs too) and the
heat sink's bodies, each with the STL it became (`cad` in `project.json`, converted already,
so nothing is converted on opening), the heat sink a solid region, and
chtMultiRegionSimpleFoam's setup (see its `case/README.md`). A `cad` entry may carry
fluidx's job; its `cad` path is relative here, as the job's settings and plugs are what the
Fluid Domain section restores.

`vortexShed` is OpenFOAM-v2606's `incompressible/pimpleFoam/LES/vortexShed` tutorial
(GPL-3.0-or-later, OpenCFD Ltd): its `blockMeshDict` and README unchanged, and its setup in
`project.json` (see CLAUDE.md for what differs).
