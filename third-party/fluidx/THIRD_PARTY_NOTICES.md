# Third-party notices

fluidx depends on the libraries below. Every one is permissively licensed or weak-copyleft
(LGPL/MPL, used unmodified and linked as libraries). No GPL code is used, and the library
does not depend on CGAL, MeshLab, PyMeshLab or gmsh.

| Dependency | Version (pinned) | License | How it is obtained | Used by |
|---|---|---|---|---|
| OpenCASCADE Technology | 7.9.3 (tag `V7_9_3`) | LGPL-2.1 with the OCCT exception | Git submodule `third_party/occt`, built into the build tree (static libraries) | B-rep backend, synthetic case generator |
| VTK | 9.6.20260223 (development snapshot, local install in `~/.local`) | BSD-3-Clause | `find_package` (local install, not a system package) | Mesh backend: STL reader, cleaning, cell locator |
| PMP-Library (Polygon Mesh Processing) | 3.0.0 | MIT | Git submodule `third_party/pmp-library`, visualization/examples/tests disabled | Mesh backend: `pmp::fill_hole`, `pmp::minimize_area` |
| Eigen | 3.4.0 | MPL-2.0 (file-level copyleft; unmodified) | Git submodule `third_party/eigen` (headers only), exposed as `Eigen3::Eigen` | Required by PMP |
| nlohmann/json | 3.12.0 | MIT | Git submodule `third_party/nlohmann_json` | Config and result JSON |
| Catch2 | 3.16.1 | BSL-1.0 | Git submodule `third_party/Catch2` (tests only) | Test suite |
| Qt 6 (optional, GUI only) | 6.10.2 (system package) | LGPL-3.0, used under the LGPL option of Qt's LGPL-3 / GPL-2 dual license (dynamic linking) | `find_package`, only when the GUI is built | `fluidx-gui`: Qt Quick, QuickControls2, QuickDialogs2, Concurrent |
| OpenFOAM (optional, not redistributed) | v2606, `/usr/lib/openfoam/openfoam2606` | GPL-3.0 | Installed separately; only executed by the snappy test | snappyHexMesh validation test (skipped if absent) |

Notes:

- **Qt** is dual-licensed LGPL-3 / GPL-2 (and commercial). fluidx uses it under the LGPL-3
  option: Qt is linked dynamically and unmodified, so the GUI can be relinked against another
  Qt 6 build. Keep the GPL-2 option out of any distribution.
- **OpenFOAM** is GPL-3.0. It is not linked, copied or redistributed. The snappy test runs
  its `blockMesh`, `snappyHexMesh`, `checkMesh` and `postProcess` executables as separate
  programs, and the test is skipped when OpenFOAM is not installed. If OpenFOAM is
  distributed together with fluidx, its own license applies to that distribution.
- **Analysis Situs** (BSD-3-Clause) was reviewed for approach only. No code was copied or
  lifted from it, so no notice is required in this file for it.
- **Test data**: no third-party model files are committed. See
  `tests/data/external/SOURCES.md`.

## License texts

- OpenCASCADE: `LICENSE_LGPL_21.txt` in `third_party/occt`.
- VTK: `Copyright.txt` in the VTK source tree (Kitware, BSD-3-Clause).
- PMP-Library: `LICENSE.txt` in the PMP source tree (MIT).
- Eigen: `COPYING.MPL2` in the Eigen source tree (MPL-2.0).
- nlohmann/json: `LICENSE.MIT` (MIT).
- Catch2: `LICENSE.txt` (BSL-1.0).
- Qt: the copyright file of the installed package, `/usr/share/doc/qt6-base-dev/copyright` (LGPL-3 or GPL-2).
