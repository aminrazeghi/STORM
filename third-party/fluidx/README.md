# fluidx

Extracts the internal fluid domain of a solid part (valve, pipe fitting, manifold) and writes
snappyHexMesh-ready geometry: a multi-solid ASCII STL with `walls` plus one solid per opening,
a JSON report, and in exact mode a BREP and STEP solid.

The library is plain C++17 with no Qt, VTK or OpenCASCADE types in its public headers
(`include/fluidx/`). It is intended to be embedded in the Ryujin GUI later.

## Contents

- [Build](#build)
- [CLI](#cli)
- [GUI](#gui)
- [Configuration (`case.json`)](#configuration-casejson)
- [Algorithms](#algorithms)
- [Tests](#tests)
- [Results](#results)
- [Known limitations](#known-limitations)
- [Dependencies and licenses](#dependencies-and-licenses)

## Build

Requirements: CMake 3.20+, a C++17 compiler, git. Tested with GCC 15.2 on Linux.

Third-party sources are git submodules under `third_party/`, each pinned to a release tag:

| Submodule | Tag |
|---|---|
| `third_party/nlohmann_json` | v3.12.0 |
| `third_party/eigen` | 3.4.0 |
| `third_party/pmp-library` | 3.0.0 |
| `third_party/Catch2` | v3.16.1 |
| `third_party/occt` | V7_9_3 |

Clone with the submodules:

```sh
git clone --recurse-submodules <repository-url>
# or, in an existing clone:
git submodule update --init --recursive
```

Configure does not download anything. If a submodule is empty, CMake stops with the command above.

- **OpenCASCADE 7.9.3** is built from `third_party/occt` into the build tree.
  The first build takes a long time; later builds reuse it.
- **VTK 9.3 or newer** must be installed locally. This environment uses a local VTK 9.6
  development build in `~/.local`:

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH=$HOME/.local -DVTK_DIR=$HOME/.local/lib/cmake/vtk-9.6
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Options: `FLUIDX_WITH_OCCT`, `FLUIDX_WITH_VTK` (each backend can be turned off),
`FLUIDX_BUILD_CLI`, `FLUIDX_BUILD_TESTS`. The snappyHexMesh test needs OpenFOAM: it looks for
`$WM_PROJECT_DIR/etc/bashrc`, then `/usr/lib/openfoam/openfoam2606/etc/bashrc`, then the PATH.
Without OpenFOAM it is skipped.

Build with `-Wall -Wextra` (`-DCMAKE_CXX_FLAGS="-Wall -Wextra"`) to see warnings. The
library itself builds without warnings under that setting.

## CLI

```sh
fluidx extract  part.step --config case.json --mode exact --out out/
fluidx extract  part.stl  --config case.json --mode snappy --cell-size 1e-3 --out out/
fluidx openings part.step --seed x y z [--auto-openings]     # list detected openings
fluidx openings part.step --config case.json                  # with rim points
fluidx validate fluid.stl                                     # watertight / manifold / volume
```

Options for `extract`: `--mode exact|snappy`, `--cap auto|planar|fill|disc`, `--cell-size X`,
`--auto-openings`, `--out DIR`. Results are printed as JSON on stdout. Exit codes: `0`
success, `1` extraction or validation failed, `2` usage or input error.

Outputs in the `--out` directory:

| File | Written when | Content |
|---|---|---|
| `fluid.stl` | always on success | multi-solid ASCII STL: `walls`, then one solid per opening |
| `fluid.brep`, `fluid.step` | exact mode, B-rep input | the sewn fluid solid |
| `report.json` | always on success | openings, totals, `locationInMesh`, warnings, timings |

## GUI

`fluidx-gui` is a Qt Quick front end. It imports an STL file, takes the seed and the openings
from clicks on the part (or typed coordinates), runs the same extraction as the CLI on a worker
thread, and shows the fluid domain in a VTK view embedded in QML.

```sh
cmake --build build --target fluidx-gui
./build/gui/fluidx-gui
```

Workflow:

1. **Import STL...** loads the part (STL only; the viewer needs a triangle mesh).
2. **Pick seed on part**, then click the inner wall of the cavity you want to keep. The seed is
   placed 0.5 % of the diagonal into the fluid, along the wall normal.
3. **Add opening by click**, then click on the rim of each opening (where the bore meets the
   face). Each click adds one opening; names and coordinates can be edited in the panel.
4. Set the parameters (mode, cap method, feature angle, deflections, output folder) and press
   **Extract fluid domain**. The result panel shows volume, area, watertightness, openings and
   issues. The fluid walls are drawn in blue and each opening cap in its own color.

**Pick depth** chooses which surface along the click ray is used. A translucent part has several
surfaces on one ray: depth 1 is the outer surface, depth 2 the bore wall behind it. Use depth 2
for the seed when you want the cavity wall, and depth 1 for the opening rims.

Scripted mode, for smoke tests and screenshots (the same controller and view as the GUI):

```sh
fluidx-gui --part part.stl --seed 9,0,30 --opening 10,0,0 --opening 0,10,60 \
           --run --out out/ --grab shot.png
fluidx-gui --part part.stl --click 458,384 --click-mode seed --pick-depth 2 --run --out out/
```

`--click x,y` sends a real mouse press and release to the view (view coordinates, pixels), so
the picking path runs as it does for a user. The GUI needs Qt 6.5 or newer and a VTK build with
the `GUISupportQtQuick` module. If either is missing, CMake skips the GUI and the rest builds.
Turn it off with `-DFLUIDX_BUILD_GUI=OFF`.

## Configuration (`case.json`)

```json
{
  "seed": [9.0, 0.0, 30.0],
  "openings": [
    { "point": [10.0, 0.0, 0.0], "patch": "inlet",  "type": "patch" },
    { "point": [0.0, 10.0, 60.0], "patch": "outlet", "type": "patch" }
  ],
  "mode": "exact",
  "cap": "auto",
  "planarTolerance": 0.0,
  "discFactor": 1.08,
  "featureAngleDeg": 30.0,
  "cellSize": 0.0,
  "autoOpenings": false,
  "linearDeflection": 0.0,
  "angularDeflection": 0.1,
  "walls": "walls"
}
```

- `seed`: a point on or near one wetted face, inside the cavity. Required.
- `openings`: a point near each opening's rim, its snappy patch name, and its type
  (`patch` or `wall`). Coordinates are in the units of the file (millimetres in the test cases).
- `mode`: `exact` requires a closed, manifold, consistently oriented result; `snappy` allows
  discs and overlaps and only warns.
- `cap`: `auto` (planar if the rim is planar within tolerance, else fill; in snappy mode a
  disc is the last fallback), `planar`, `fill`, or `disc` (snappy mode only).
- `planarTolerance`, `linearDeflection`: `0` means derived from the part's bounding box
  (1e-4 and 1e-4 of the diagonal).
- `featureAngleDeg`: dihedral angle above which an edge is sharp (mesh backend).
- `autoOpenings`: run the convexity heuristic; the results are suggestions only.
- `cellSize`: stored in the config and used by the snappyHexMesh test to size its background
  mesh. The library does not yet enforce it (see limitations).

Errors (missing seed, rim point far from every opening, a disc in exact mode, and so on)
come back as `issues` with severity `error`, and the result has `"ok": false`.

## Algorithms

Both backends produce the same outputs and checks. The shared code (`src/core/`) handles
configuration, opening matching, cap planning, validation policy, `locationInMesh` and the STL
writer; it has no kernel types.

**Convention.** Convexity is measured on the solid. A rim is a convex edge of the solid (a bore
meets a flange face). A cavity corner is concave on the solid and is crossed by the flood fill.

**Geometric signatures.** Openings are described by centroid, area and normal, with a distance
(`signatureDistance`). User rim points are matched to openings by distance to the opening's
boundary polyline, each opening used once.

### B-rep backend (OpenCASCADE)

1. Read STEP (`STEPControl_Reader`) or BREP. Sew the faces (`BRepBuilderAPI_Sewing`) so
   that faces meeting along an edge share it.
2. Seed face: nearest face to the seed (`BRepExtrema_DistShapeShape`).
3. Rim loops: for each rim point, the edges within the rim tolerance that border two faces. For
   each such edge, the connected set of rim-type edges through shared vertices is a candidate
   loop (seams and duplicated edges are excluded). A tangent (filleted) rim gives two candidates,
   one per side.
4. Choice: all rims start with their first candidate applied, so the flood cannot leak through an
   opening that is not yet marked. Then each rim picks the candidate whose wetted boundary is
   nearest to the rim point; ties within 2 % of the diagonal are broken by the larger wetted area
   (this picks the rounded side of a fillet).
5. Wetted set: flood over faces, never crossing a barrier edge. Openings are the closed free bounds
   of the wetted set (`ShapeAnalysis_FreeBounds`).
6. Caps: planar via `BRepLib_FindSurface` + `BRepBuilderAPI_MakeFace`; fill via
   `BRepOffsetAPI_MakeFilling` (area sanity check against the projected rim); disc via a circle
   face (snappy only).
7. Tessellation: `BRepMesh_IncrementalMesh` on the wetted faces and caps, welded by coordinate.
   Walls and caps are oriented to point out of the fluid. Validation runs on this mesh.
8. Exact mode: sewn shell, `ShapeFix_Shape`, `ShapeFix_Shell`, `ShapeFix_Solid` (orientation),
   `BRepCheck_Analyzer`, then BREP and STEP output.

### Mesh backend (VTK + PMP)

1. `vtkSTLReader` → `vtkCleanPolyData` (point merging) → `vtkTriangleFilter`.
2. Edge adjacency; dihedral angle per edge; convexity on the solid from the two triangles'
   normals and centroids.
3. Seed triangle: `vtkCellLocator`.
4. Barrier: the chain of sharp convex edges nearest each rim point, joined through shared
   vertices. A rim point with no sharp rim nearby falls back to convex edges above 0.5°
   (a tangent, filleted rim). The fallback only runs when the sharp search fails.
5. Flood fill over triangles, never crossing a barrier edge. Openings are the boundary loops of
   the wetted set.
6. Caps: planar by ear clipping on the rim's plane (`triangulatePolygon`); fill by
   `pmp::fill_hole` (Liepa), followed by `pmp::minimize_area` on a cap-only mesh (the rim
   stays fixed) to remove bulge; disc by a fan (snappy only).
7. Validation and `locationInMesh` (winding number of the closed surface, so no ray-casting
   edge cases).

### Auto-openings heuristic

With no rim points, every sharp convex edge is a candidate rim and the fluid is flooded from
the seed. The loops that result are reported as suggestions with a confidence (0.9 for planar
loops, 0.5 otherwise). The heuristic never sets the openings by itself.

## Tests

`ctest --test-dir build` runs these groups (Catch2 test executable `fluidx_tests`):

| CTest name | What it checks |
|---|---|
| `generate_synthetic_cases` | writes the eight cases (STEP, fine and coarse STL, `case.json`, `expected.json`) |
| `unit` | geometry (diagnostics, winding number, plane fit), config JSON, STL round trip, cap planning, rim matching, validation policy, `locationInMesh` |
| `robustness` | missing seed, rim point far from every opening, closed part with openings, missing file, malformed config, unsupported input |
| `synthetic_mesh` | mesh backend, fine and coarse STL, exact and snappy: opening count, watertight/manifold/oriented, volume, `locationInMesh`, STL names; case 5 auto → fill, forced disc fails in exact mode, snappy disc works; case 7 seeded cavity |
| `synthetic_brep` | B-rep backend, STEP, exact and snappy: same checks plus BREP/STEP output; case 5 rules; case 7 |
| `heuristic` | auto-openings suggestions with confidence in [0, 1]; mismatches are reported with `WARN` and do not fail |
| `snappy` | blockMesh, snappyHexMesh, checkMesh and cell volumes with OpenFOAM v2606: planar caps, fill caps, oversized discs; no leak (within 5 % of the fluid volume) |
| `realworld` | skipped: no verified openly licensed model yet (see `tests/data/external/SOURCES.md`) |

Volume tolerances: B-rep 0.5 % against the reference fluid volume; fine mesh 2 %; coarse mesh 5 %
(not required by the spec, checked to catch regressions). The reference is analytic for cases
1, 2, 3, 7 and 8, and an OpenCASCADE boolean (envelope minus solid) for cases 4, 5 and 6.

## Results

Generated by `scripts/results_table.py build` (volume error is relative to the reference fluid
volume; watertight means the closed fluid surface has no open edges). Times are wall-clock
seconds for one extraction on this machine.

| case | backend | mode | openings (found/expected) | caps | volume error | watertight | time [s] | note |
|---|---|---|---|---|---|---|---|---|
| case1_straight_pipe | mesh fine | exact | 2/2 | planar | -0.03 % | yes | 0.03 |  |
| case1_straight_pipe | mesh fine | snappy | 2/2 | planar | -0.03 % | yes | 0.03 |  |
| case1_straight_pipe | mesh coarse | exact | 2/2 | planar | -2.55 % | yes | 0.01 |  |
| case1_straight_pipe | mesh coarse | snappy | 2/2 | planar | -2.55 % | yes | 0.01 |  |
| case1_straight_pipe | B-rep | exact | 2/2 | planar | -0.04 % | yes | 0.02 |  |
| case1_straight_pipe | B-rep | snappy | 2/2 | planar | -0.04 % | yes | 0.01 |  |
| case2_elbow90 | mesh fine | exact | 2/2 | planar | -0.04 % | yes | 0.67 |  |
| case2_elbow90 | mesh fine | snappy | 2/2 | planar | -0.04 % | yes | 0.60 |  |
| case2_elbow90 | mesh coarse | exact | 2/2 | planar | -3.18 % | yes | 0.02 |  |
| case2_elbow90 | mesh coarse | snappy | 2/2 | planar | -3.18 % | yes | 0.02 |  |
| case2_elbow90 | B-rep | exact | 2/2 | planar | -0.06 % | yes | 0.09 |  |
| case2_elbow90 | B-rep | snappy | 2/2 | planar | -0.06 % | yes | 0.08 |  |
| case3_equal_tee | mesh fine | exact | 3/3 | planar | -0.03 % | yes | 0.05 |  |
| case3_equal_tee | mesh fine | snappy | 3/3 | planar | -0.03 % | yes | 0.04 |  |
| case3_equal_tee | mesh coarse | exact | 3/3 | planar | -2.11 % | yes | 0.01 |  |
| case3_equal_tee | mesh coarse | snappy | 3/3 | planar | -2.11 % | yes | 0.02 |  |
| case3_equal_tee | B-rep | exact | 3/3 | planar | -0.03 % | yes | 0.03 |  |
| case3_equal_tee | B-rep | snappy | 3/3 | planar | -0.03 % | yes | 0.03 |  |
| case4_valve_body | mesh fine | exact | 2/2 | planar | -0.03 % | yes | 0.34 |  |
| case4_valve_body | mesh fine | snappy | 2/2 | planar | -0.03 % | yes | 0.34 |  |
| case4_valve_body | mesh coarse | exact | 2/2 | planar | -2.65 % | yes | 0.02 |  |
| case4_valve_body | mesh coarse | snappy | 2/2 | planar | -2.65 % | yes | 0.02 |  |
| case4_valve_body | B-rep | exact | 2/2 | planar | -0.06 % | yes | 0.10 |  |
| case4_valve_body | B-rep | snappy | 2/2 | planar | -0.06 % | yes | 0.08 |  |
| case5_oblique_port | mesh fine | exact | 1/1 | fill | -0.08 % | yes | 0.14 |  |
| case5_oblique_port | mesh fine | snappy | 1/1 | fill | -0.08 % | yes | 0.14 |  |
| case5_oblique_port | mesh coarse | exact | 1/1 | fill | -1.04 % | yes | 0.02 |  |
| case5_oblique_port | mesh coarse | snappy | 1/1 | fill | -1.04 % | yes | 0.02 |  |
| case5_oblique_port | B-rep | exact | 1/1 | fill | -0.03 % | yes | 0.05 |  |
| case5_oblique_port | B-rep | snappy | 1/1 | fill | -0.03 % | yes | 0.04 |  |
| case6_rounded_stepped | mesh fine | exact | 2/2 | planar | -1.47 % | yes | 0.64 |  |
| case6_rounded_stepped | mesh fine | snappy | 2/2 | planar | -1.47 % | yes | 0.44 |  |
| case6_rounded_stepped | mesh coarse | exact | 2/2 | planar | -3.68 % | yes | 0.03 |  |
| case6_rounded_stepped | mesh coarse | snappy | 2/2 | planar | -3.68 % | yes | 0.02 |  |
| case6_rounded_stepped | B-rep | exact | 2/2 | planar | -0.04 % | yes | 0.12 |  |
| case6_rounded_stepped | B-rep | snappy | 2/2 | planar | -0.04 % | yes | 0.10 |  |
| case7_two_cavities | mesh fine | exact | 2/2 | planar | -0.03 % | yes | 0.03 |  |
| case7_two_cavities | mesh fine | snappy | 2/2 | planar | -0.03 % | yes | 0.03 |  |
| case7_two_cavities | mesh coarse | exact | 2/2 | planar | -2.55 % | yes | 0.01 |  |
| case7_two_cavities | mesh coarse | snappy | 2/2 | planar | -2.55 % | yes | 0.02 |  |
| case7_two_cavities | B-rep | exact | 2/2 | planar | -0.04 % | yes | 0.02 |  |
| case7_two_cavities | B-rep | snappy | 2/2 | planar | -0.04 % | yes | 0.02 |  |
| case8_thin_wall_open_pipe | mesh fine | exact | 2/2 | planar | -0.03 % | yes | 0.03 |  |
| case8_thin_wall_open_pipe | mesh fine | snappy | 2/2 | planar | -0.03 % | yes | 0.03 |  |
| case8_thin_wall_open_pipe | mesh coarse | exact | 2/2 | planar | -2.55 % | yes | 0.01 |  |
| case8_thin_wall_open_pipe | mesh coarse | snappy | 2/2 | planar | -2.55 % | yes | 0.01 |  |
| case8_thin_wall_open_pipe | B-rep | exact | 2/2 | planar | -0.04 % | yes | 0.02 |  |
| case8_thin_wall_open_pipe | B-rep | snappy | 2/2 | planar | -0.04 % | yes | 0.02 |  |

## Known limitations

- **Smooth rims.** Tangent (filleted) rims have no sharp edge. The B-rep backend handles them by
  topology. The mesh backend uses a 0.5° dihedral fallback that is tuned for tessellations
  produced at the deflections used here. Other tessellations may need a different threshold, and
  the mesh backend then reports the failure rather than leaking.
- **Equal-radius T-junctions (B-rep, exact mode).** Two equal-radius bores meeting at right
  angles produce intersection loops that touch, and `BRepCheck` reports `IntersectingWires`. The
  STL and the mesh checks pass (case 3). The sewn solid is still written, with a warning. The BREP
  or STEP may need repair before CAD use.
- **Auto-openings is weak.** Internal junctions where a bore enters a larger cavity (for example
  a valve bore meeting a spherical chamber) are convex on the solid and are suggested as openings.
  Use the suggestions only as a starting point and always set the rim points. The heuristic
  never sets the openings itself.
- **Disc caps are not watertight by design.** A disc overlaps the flange, so it only works in
  snappy mode, where overlaps are allowed. Exact mode rejects it.
- **Fill caps.** `BRepOffsetAPI_MakeFilling` and `pmp::fill_hole` can overshoot. The B-rep cap is
  checked against the projected rim area (ratio in [0.9, 3.0]), and the mesh cap is relaxed with
  `pmp::minimize_area` before the check. Fill caps on strongly saddle-shaped rims are accurate to
  about 1 % in volume on the coarse mesh and 0.1 % on the fine mesh. For case 5 the cap area
  is 352 mm² against the 351 mm² expected for the cylinder patch.
- **`cellSize` is not enforced.** The library stores the value, but the "leak-free at a minimum
  cell size" check is only done by the snappyHexMesh test. A feature smaller than the cell size
  is not detected by the library.
- **Input quality.** The mesh backend welds points exactly after VTK's merge. The input STL must
  be closed and outward oriented. Non-closed input is reported as a warning, and the flood fill
  can then leak. Self-intersection checks (optional in the spec) are not implemented.
- **Coarse meshes.** Coarse STL gives volume errors up to 3.7 % on these cases (tested to 5 %).
  Use a fine tessellation for volume-critical work.
- **Real-world models.** None are fetched yet. See `tests/data/external/SOURCES.md`.
- **No Analysis Situs code** is used. The `repatch` approach was not needed.

### Limitations hit in OpenCASCADE and PMP

- `BRepOffsetAPI_MakeFilling` gives no control over the fill's shape: it can bulge and
  its area must be checked. Its area check is a heuristic.
- `BRepBuilderAPI_Sewing` does not merge every duplicated edge. A duplicate edge can make the
  nearest-edge search pick the wrong loop, which is why candidates come from rim-type edges only.
- `BRepCheck_Analyzer` reports intersecting wires for equal-radius bores (see above).
- `pmp::fill_hole` does not bound the cap's area or shape. It is followed by
  `pmp::minimize_area` on a cap-only mesh.
- OpenCASCADE's STEP reader and writer print progress banners to stdout. They are silenced for
  the duration of the call.

## Dependencies and licenses

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). OpenCASCADE (LGPL-2.1 with exception),
VTK (BSD-3-Clause), PMP-Library (MIT), Eigen (MPL-2.0), nlohmann/json (MIT), Catch2 (BSL-1.0).
Qt 6 (used under the LGPL-3 option, linked dynamically, optional GUI only) is listed in
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
OpenFOAM (GPL-3.0) is only executed by the optional snappy test, not linked or distributed.
