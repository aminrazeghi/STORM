# fluidx in Ryujin

A copy of fluidx's library, the parts Ryujin builds: `include/`, `src/core/`, and
`src/mesh/` (the STL backend), taken from commit `43a2f78` of the fluidx repository, which
has no public remote yet. Its CLI, GUI, tests, examples, and OpenCASCADE (B-rep) backend are
not here, so the README's build instructions describe the full project, not this copy.

`cmake/Fluidx.cmake` builds it; fluidx's own CMake files are not used. Its dependencies are
git submodules at the versions fluidx pins:

| Path | Version | License |
|---|---|---|
| `third_party/nlohmann_json` | 3.12.0 | MIT |
| `third_party/eigen` | 3.4.0 (headers only) | MPL-2.0 |
| `third_party/pmp-library` | 3.0.0 | MIT |

Change fluidx in its own repository, then copy the same directories here again.
