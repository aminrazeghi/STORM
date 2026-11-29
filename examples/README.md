# Examples

Each folder here is an example project offered on the welcome screen, bundled into
the app under `:/storm/examples/<folder>/`:

- `example.json`: its `title`, a one-line `description`, its `source`, and how its mesh
  is made: `"mesh": "blockMesh"`, from the case's own `system/blockMeshDict`, or
  `"snappyHexMesh"`, STORM's own from the project's settings and STLs, started once the
  view has read them
- `preview.png`: the card's picture
- `project.json`: entries of the project's `.storm` file, laid over a new project's:
  `solver` and `physics` (the solver's settings, conditions, numerics, run controls, and
  monitors), and for a snappyHexMesh example `geometry`, `stlPatches`, `meshingMethod`,
  `blockMesh`, and `snappyHexMesh`, so STORM writes the rest of the case
- `geometry/` (optional): the STLs `geometry` lists, ASCII, with a solid per patch, copied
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

`vortexShed` is OpenFOAM-v2606's `incompressible/pimpleFoam/LES/vortexShed` tutorial
(GPL-3.0-or-later, OpenCFD Ltd): its `blockMeshDict` and README unchanged, and its setup in
`project.json` (see CLAUDE.md for what differs).
