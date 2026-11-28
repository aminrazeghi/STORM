# Motorbike

OpenFOAM's `incompressible/simpleFoam/motorBike` tutorial as a STORM project: steady,
incompressible air (ν = 1.5e-5 m²/s) past a motorbike and rider at 20 m/s, with k-ω SST
and simpleFoam, started from potential flow (potentialFoam).

- Geometry: `geometry/motorBike.stl`, made from the tutorial's `motorBike.obj` when the
  project is created, its 67 parts one STL patch `motorBike` (a wall).
- Mesh: snappyHexMesh in the tutorial's 20 × 8 × 8 block of 1 m cells, levels 5 to 6 at
  the bike, level 6 on its feature edges, level 4 in a box around it and its wake, and one
  layer on the bike and the ground.
- Flow: 20 m/s at the inlet and along the moving ground, p = 0 at the outlet, and the
  top and sides as symmetry planes (the tutorial's slip walls).

STORM writes the rest of the case when the project is set up.
