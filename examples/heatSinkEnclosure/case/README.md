Heat Sink in an Enclosure
=========================

Steady conjugate heat transfer in an electronics enclosure (300 x 200 x 100 mm, 3 mm walls
with rounded long edges): two fans blow air in through round 48 mm openings in one end, over a
main board with four vertical daughter cards, capacitors, inductors, and regulators, and over a
CPU under a finned aluminium heat sink, and out through nine slots in the other end.

- Geometry: the STEP assembly `heatsink_enclosure.step` (in `data/cad/` of STORM's sources,
  42 parts, made with FreeCAD by `build_enclosure.py`), kept as CAD. The air was extracted
  from it with fluidx: the fan openings were found as bores and plugged, and the nine slots
  were plugged by hand; the components are left out of the air as solid obstacles. The CPU
  (32 x 32 x 3 mm) and the heat sink (90 x 80 mm base, nine 2 mm fins 40 mm tall, along the
  flow) were added as parts of their own, each a solid region. Each was converted to STL.
- Patches: inlet (both fan openings), outlet (the nine slots), walls (the enclosure and every
  component the air touches); the CPU's faces not touching the heat sink or the air (on the
  board) are its patch CPU.
- Mesh: snappyHexMesh in three regions (air, CPU, HeatSink) from a block of about 4 mm cells,
  level 2 at the surfaces and features, on 8 processes, split by splitMeshRegions: about 1.86
  million cells.
- Air (k-ω SST, gravity along -z): 3 m/s into both fans at 25 °C, the slots at 1 bar; walls
  adiabatic.
- CPU: silicon (k 148, rho 2330, Cp 712) with 100 W released evenly in its volume
  (`constant/CPU/fvOptions`) and its face on the board insulated; the heat sink aluminium; the
  interfaces coupled.
- chtMultiRegionSimpleFoam, 300 iterations written every 100 (the last two kept).
- Monitors: the CPU's maximum temperature, and the mean temperature at the outlet.
