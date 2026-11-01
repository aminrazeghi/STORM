# Ryujin

Ryujin (previously known as STORM) is a GUI for OpenFOAM. The name comes from Ryūjin, the Japanese dragon god symbolizing the power of the ocean.


# TODOs:
- FoamEnvironment class to detect which version of OpenFOAM:
- IFoamVaraint class to abstract the interface for fork differences: variants (i.g. FoundationVarient, EsiVarient)
- DictRenderer class: wrapper around inja
- CaseParams struct: solver agnostic data struct
- ISolverPlugin: base class for IncompressiblePlugin, simpleFoam plugins, etc
- CaseManager: orchestration
- ToolchainManager: OpenFOAM, cfMesh download/probe
- Read multi-part stl, break stl files to create patches
- Split, hide, rotate, Scale, etc of STL files
- Import Obj, and Step files too (convert step to STL)
- Console doesn't contain all the logs (fix)
- Import obj and STL (and set scaling or dimension)
- feature extract in snappyHexMesh

## Packages

Release packages ship with OpenFOAM and MPI, so no OpenFOAM install is needed. On Linux,
Preferences → Tools → OpenFOAM can switch to an OpenFOAM installed on the computer. On Windows,
only the shipped one is used for now. OpenFOAM cannot read paths with spaces or non-ASCII
characters, so projects and the app itself need to be somewhere without them.

```sh
packaging/package-linux.sh            # Release build, AppImage and tar.gz in dist/
packaging/package-linux.sh --help     # options, and what can be overridden
```

On Windows, in PowerShell 7 with Visual Studio 2022 (C++), CMake and 7-Zip:

```powershell
packaging/ci/install-deps-windows.ps1   # Qt, VTK, OpenFOAM for Windows, MS-MPI, Inno Setup (into C:\deps)
packaging/package-windows.ps1           # Release build and dist/ryujin-<version>-windows-x86_64-setup.exe
```

Pushing a tag `v<version>` matching the version in `qml/AboutDialog.qml` builds both on GitHub and
publishes a release; "Run workflow" in the Actions tab builds any branch without releasing.

This project is not approved or endorsed by OpenCFD Limited, producer and distributor of the
OpenFOAM software via www.openfoam.com, and owner of the OPENFOAM® and OpenCFD® trademarks.
OpenFOAM is shipped under the GNU GPL v3; licenses and source links are in the packages.
