# fluidx in STORM

A copy of the library part of fluidx, which extracts the fluid volume (the wetted cavity)
enclosed by the solid parts of a CAD assembly with OpenCASCADE: `core/` (the pipeline,
`fluidx::core`, OCCT only) and `vtk/` (OCCT shapes to `vtkPolyData`, for the view). Taken
from commit `59a12f6` of the fluidx repository (`~/coding/fluidx`), which has no public
remote yet. Its CLI, GUI, tests, and sample models are not here.

Since that commit, `core/src/pick.cpp` and `core/include/fluidx/openings.hpp` also have
`plugsOnFace` (a plug for every opening of a picked flat face; `plugAtPoint` now shares its
steps), made in `~/coding/fluidx` and copied here, not yet committed there.

`cmake/Fluidx.cmake` builds it; fluidx's own CMake files are not used. It needs
OpenCASCADE 7.8 or newer (`TKDESTEP`, `TKDE`) and nlohmann/json, which is the single
header inja bundles (3.11.3, `third-party/inja/third_party/include`), so fluidx needs no
submodule of its own.

Change fluidx in its own repository, then copy `core/include`, `core/src`, `vtk/include`,
and `vtk/src` here again and update the commit above.

Licence: fluidx is by the same author as STORM and is licensed as STORM is, under the MIT
License or the Apache License 2.0 at your option (`LICENSE-MIT` and `LICENSE-APACHE` at the
repository root).
