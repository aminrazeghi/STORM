# Globe valve

Steady, incompressible flow of water (ν = 1e-6 m²/s) through half of a globe valve,
cut along its plane of symmetry (y = 0), with k-ω SST and simpleFoam.

- Geometry: `geometry/valve.stl`, the fluid volume of the valve with its inlet pipe
  extended by 2 diameters and its outlet pipe by 4 (D = 76 mm), in metres, as four
  solids: `inlet` (x = 0.2716 m), `outlet` (x = -0.424 m), `symmetry`, and `walls`.
- Mesh: snappyHexMesh in a 4 mm background block, level 1 at the inlet, outlet, and
  symmetry, level 2 on the walls and their feature edges, and three layers on the walls.
- Flow: 4.535 L/s into the inlet (the half valve's share), 5% turbulence intensity and
  a 5.3 mm mixing length, and p = 0 at the outlet.

STORM writes the rest of the case when the project is set up.
