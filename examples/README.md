# Examples

Each folder here is an example project offered on the welcome screen, bundled into
the app under `:/storm/examples/<folder>/`:

- `example.json`: its `title`, a one-line `description`, its `source`, and how its mesh
  is made (`"mesh": "blockMesh"`, from the case's own `system/blockMeshDict`)
- `preview.png`: the card's picture
- `project.json`: entries of the project's `.foam` file, laid over a new project's:
  `solver` and `physics` (the solver's settings, conditions, numerics, run controls, and
  monitors), so STORM writes the rest of the case
- `case/`: only what STORM does not write, such as `system/blockMeshDict`, and an empty
  `case.foam`; no mesh or results

Opening an example copies it into the projects folder as a new project of that name
(`vortexShed`, then `vortexShed_2`, ...), so the bundled one never changes.

`vortexShed` is OpenFOAM-v2606's `incompressible/pimpleFoam/LES/vortexShed` tutorial
(GPL-3.0-or-later, OpenCFD Ltd): its `blockMeshDict` and README unchanged, and its setup in
`project.json` (see CLAUDE.md for what differs).
