Simple Heat Sink
================

Conjugate heat transfer: air flows through a rectangular channel (200 x 80 x 30 mm) over a
copper heat sink (a base plate with fins, 50 x 50 x 23 mm) whose base is heated.

- Geometry: the STEP assembly `simpleHeatSink.step` (in `data/cad/` of STORM's sources),
  kept as CAD. Its fluid, the channel's air around the heat sink, was extracted with fluidx
  (Fluid Domain, plugs over the channel's two ends, port_0 and port_1, which became the
  patches inlet and outlet), and
  the heat sink's bodies were made a part of their own; each was converted to STL.
- Regions: the air (fluid) and the heat sink (solid, copper), meshed together by
  snappyHexMesh (level 2 at the surfaces and features) and split by splitMeshRegions, on
  4 processes.
- Air (laminar, gravity along -z): 0.2 m/s into the inlet at 300 K, the outlet at
  1 bar; the channel walls lose heat by convection, h = 10 W/m^2/K to 293.15 K.
- Heat sink: 1000 W/m^2 into its outer faces (its base, flush with the channel's floor),
  coupled to the air at their interface.
- chtMultiRegionSimpleFoam, 500 iterations written every 100 (the last two kept); monitors
  of the interface's mean temperature and the outlet's uniformity of T.
