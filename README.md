# STORM ( Simulation Toolkit for OpenFOAM Runs and Monitoring )

STORM is a GUI for OpenFOAM.


# TODOs:
- FoamEnvironment class to detect which version of OpenFOAM:
- IFoamVaraint class to abstract the interface for fork differences: variants (i.g. FoundationVarient, EsiVarient)
- DictRenderer class: wrapper around inja
- CaseParams struct: solver agnostic data struct
- ISolverPlugin: base class for IncompressiblePlugin, simpleFoam plugins, etc
- CaseManager: orchestration
- ToolchainManager: OpenFOAM, cfMesh download/probe
