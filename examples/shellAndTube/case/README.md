Shell and Tube
==============

Steady conjugate heat transfer in a shell and tube heat exchanger (about 1.15 m long),
counter-flow: hot water through the tubes, cold water around them, through a stainless steel
tube bundle (tubes, tubesheets, baffles, and tie rods).

- Geometry: the STEP assembly `Shell and Tube Heat exchanger.step` (in `data/cad/` of STORM's
  sources), kept as CAD. Both fluids were extracted from it with fluidx in one extraction
  (no bores are found here, so the four nozzles were plugged by hand, and two plugs close a
  bolt hole the CAD cuts through the bottom shell nozzle): TubeFluid (6.90 L) and ShellFluid
  (6.69 L). The bundle's five solids were added as one merged part, Bundle. Each was converted
  to STL at 0.1 mm and 10°; the STLs are bundled as OBJs and become STLs on opening.
- Patches: tubeInlet and tubeOutlet (the axial nozzles), shellInlet (bottom nozzle) and
  shellOutlet (top nozzle), tubeWalls and shellWalls (the bolt hole's plugs are walls).
- Mesh: snappyHexMesh in three regions from a 5 x 1.5 x 1.5 mm background block
  (231 x 90 x 135), level 1 on the bundle (every interface) and on features, 2 cells between
  levels, on 8 processes, split by splitMeshRegions: about 4 million cells.
- Materials: hot water (rho 977.8, Cp 4190, mu 4.04e-4, Pr 2.55), cold water (995.7, 4178,
  7.97e-4, 5.42), both of constant density; stainless 316 (rho 8000, Cp 500, k 16.3).
- Conditions: 93.4 L/min at 80 °C into the tubes, 60 L/min at 20 °C into the shell, outlets at
  1 bar, walls adiabatic, the interfaces coupled. k-ω SST with wall functions.
- Numerics: limited non-orthogonal correction (0.33) in every region, a momentum predictor,
  relaxation p_rgh 0.3, U 0.7, h 0.9. 100 iterations, written every 50.
- Monitors: the mean temperature at each outlet.

100 iterations show the fronts moving through; a converged duty takes thousands (the original
case ran 3000). Setup from the user's OpenFOAM case `hx_case`.
