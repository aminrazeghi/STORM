// Kernel-neutral geometry types shared by the core and both backends.
// No Qt, VTK or OpenCASCADE types appear in this header.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace fluidx {

struct Point3 {
  double x = 0.0, y = 0.0, z = 0.0;
};

Point3 operator+(const Point3& a, const Point3& b);
Point3 operator-(const Point3& a, const Point3& b);
Point3 operator*(const Point3& a, double s);
Point3 operator*(double s, const Point3& a);
double dot(const Point3& a, const Point3& b);
Point3 cross(const Point3& a, const Point3& b);
double norm(const Point3& a);
Point3 normalized(const Point3& a);  // returns {0,0,0} for zero-length input
double distance(const Point3& a, const Point3& b);

// Kernel-neutral closed or open triangle mesh (indices into points).
struct TriangleMesh {
  std::vector<Point3> points;
  std::vector<std::array<std::uint32_t, 3>> triangles;

  bool empty() const { return triangles.empty(); }
  void append(const TriangleMesh& other);
};

// Geometric signature used to reference faces/loops without raw indices.
// Stable across re-tessellation and (within tolerance) CAD regeneration.
struct Signature {
  Point3 centroid;
  double area = 0.0;
  Point3 normal;  // unit normal of the face or cap
};

// Distance between two signatures: centroid distance plus area and normal terms.
// Used for matching user rim points and re-applying a config to new geometry.
double signatureDistance(const Signature& a, const Signature& b);

struct MeshDiagnostics {
  bool watertight = false;           // no boundary edges
  bool manifold = false;             // no edge shared by more than two triangles
  bool consistentOrientation = false;// every interior edge traversed in opposite directions
  int openEdges = 0;
  int nonManifoldEdges = 0;
  int orientationConflicts = 0;
  int degenerateTriangles = 0;
  double volume = 0.0;               // signed volume; positive means outward normals
  double area = 0.0;
};

// Topological and metric checks on a triangle mesh. Works on any backend output.
MeshDiagnostics diagnoseMesh(const TriangleMesh& mesh);

// Generalized winding number of the closed mesh at p, in [0,1] for inside points.
// Robust to small defects; the caller decides on the threshold (0.5).
double windingNumber(const TriangleMesh& mesh, const Point3& p);
bool pointInsideClosedMesh(const TriangleMesh& mesh, const Point3& p);

// Ordered boundary loops of an open mesh (edges used by exactly one triangle).
// Each loop is a closed polyline of point indices (last point not repeated).
std::vector<std::vector<std::uint32_t>> boundaryLoops(const TriangleMesh& mesh);

// Area-weighted centroid and unit normal of a mesh (for caps and loops).
Signature meshSignature(const TriangleMesh& mesh);

// Best-fit plane (PCA) of a point set; returns the centroid and unit normal and
// the maximum absolute deviation of the points from that plane.
struct PlaneFit {
  Point3 centroid;
  Point3 normal;
  double maxDeviation = 0.0;
  double rmsDeviation = 0.0;
};
PlaneFit fitPlane(const std::vector<Point3>& pts);

}  // namespace fluidx
