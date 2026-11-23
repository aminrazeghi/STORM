// A unit cube of tetrahedra: inlet at x = 0, the rest walls
SetFactory("OpenCASCADE");
Box(1) = {0, 0, 0, 1, 1, 1};
Physical Volume("fluid") = {1};
Physical Surface("inlet") = {1};
Physical Surface("walls") = {2, 3, 4, 5, 6};
Mesh.MeshSizeMin = 1;
Mesh.MeshSizeMax = 1;
