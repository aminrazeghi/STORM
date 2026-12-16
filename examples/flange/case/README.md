Flange
======

OpenFOAM's basic/laplacianFoam/flange tutorial (OpenFOAM-v2606, OpenCFD Ltd, GPL-3.0-or-later),
as a STORM example.

- The mesh is the tutorial's ANSYS file, flange.ans (from tutorials/resources/geometry), in
  millimetres: STORM converts it with ansysToFoam -scale 0.001, as the tutorial's Allrun does.
  It has 5712 cells. ansysToFoam names its four patches patch1 to patch4, and STORM renames
  them after what they are: outerSurface and boltSeats (the bolt bosses' ends) insulated (zero
  gradient), mountingFace held at 273 K, and bore at 573 K.
- laplacianFoam solves dT/dt = DT laplacian(T). The tutorial gives the thermal diffusivity
  DT = 4e-05 m^2/s alone; STORM takes it from the solid's material, k / (rho Cp), so the
  material "Flange" has rho 8000 kg/m^3, Cp 500 J/kg/K, and k 160 W/m/K, which make 4e-05.
- It starts at 273 K, runs to 3 s in steps of 0.005 s, and writes every 0.1 s.
