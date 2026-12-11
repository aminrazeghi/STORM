# The mixing tank of STORM's mixingTank example, in metres: a cylinder of 0.3 m diameter and
# 0.3 m height on z = 0, and a four-blade flat impeller (blades 0.1 m across, 0.02 m tall,
# 4 mm thick) on a hub at z = 0.048 to 0.072, its shaft up to z = 0.28. Each as an ASCII STL with
# named solids (the tank's side, bottom, and top apart), as snappyHexMesh and STORM's patches
# read them. Run with FreeCAD 1.1's console, from the repository's root:
#   freecadcmd scripts/examples/mixing_tank.py   (or: FreeCAD.AppImage freecadcmd ...)
import FreeCAD, Part, math, os
from FreeCAD import Vector

out = os.path.join(os.getcwd(), "examples", "mixingTank", "geometry")
R, H = 0.15, 0.30
tank = Part.makeCylinder(R, H, Vector(0, 0, 0), Vector(0, 0, 1), 360)

hub = Part.makeCylinder(0.015, 0.024, Vector(0, 0, 0.048), Vector(0, 0, 1))
shaft = Part.makeCylinder(0.006, 0.28 - 0.072, Vector(0, 0, 0.072), Vector(0, 0, 1))
impeller = hub.fuse(shaft)
for k in range(4):
    blade = Part.makeBox(0.05 - 0.01, 0.004, 0.02, Vector(0.01, -0.002, 0.05))
    blade.rotate(Vector(0, 0, 0), Vector(0, 0, 1), 90 * k)
    impeller = impeller.fuse(blade)
impeller = impeller.removeSplitter()

def facets(face, tol):
    points, triangles = face.tessellate(tol)
    flip = face.Orientation == "Reversed"
    for a, b, c in triangles:
        p = [points[a], points[b], points[c]]
        if flip:
            p = [p[0], p[2], p[1]]
        yield p

def write(path, groups, tol):
    with open(path, "w") as f:
        for name, faces in groups:
            f.write("solid %s\n" % name)
            for face in faces:
                for p in facets(face, tol):
                    n = (p[1] - p[0]).cross(p[2] - p[0])
                    if n.Length == 0:
                        continue
                    n.normalize()
                    f.write("  facet normal %.7g %.7g %.7g\n    outer loop\n" % (n.x, n.y, n.z))
                    for q in p:
                        f.write("      vertex %.7g %.7g %.7g\n" % (q.x, q.y, q.z))
                    f.write("    endloop\n  endfacet\n")
            f.write("endsolid %s\n" % name)

side = [f for f in tank.Faces if f.Surface.__class__.__name__ == "Cylinder"]
bottom = [f for f in tank.Faces if f.Surface.__class__.__name__ == "Plane" and f.CenterOfMass.z < H / 2]
top = [f for f in tank.Faces if f.Surface.__class__.__name__ == "Plane" and f.CenterOfMass.z > H / 2]
write(os.path.join(out, "tank.stl"), [("side", side), ("bottom", bottom), ("top", top)], 0.001)
write(os.path.join(out, "impeller.stl"), [("impeller", impeller.Faces)], 0.0008)
print("tank %d faces, impeller %d faces, impeller volume %.6g m3\n" %
                                             (len(tank.Faces), len(impeller.Faces), impeller.Volume))
