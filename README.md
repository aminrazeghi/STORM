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
