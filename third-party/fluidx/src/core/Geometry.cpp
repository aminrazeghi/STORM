#include "fluidx/Geometry.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <utility>

namespace fluidx {

namespace {
constexpr double kPi = 3.14159265358979323846;

struct EdgeKey {
  std::uint32_t a, b;
  bool operator<(const EdgeKey& o) const { return a != o.a ? a < o.a : b < o.b; }
};

// Directed edge usage: forward = min->max used, backward = max->min used.
struct EdgeUse {
  int forward = 0;
  int backward = 0;
  int total() const { return forward + backward; }
};

EdgeKey makeKey(std::uint32_t u, std::uint32_t v, bool& forward) {
  forward = u < v;
  return forward ? EdgeKey{u, v} : EdgeKey{v, u};
}
}  // namespace

Point3 operator+(const Point3& a, const Point3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Point3 operator-(const Point3& a, const Point3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Point3 operator*(const Point3& a, double s) { return {a.x * s, a.y * s, a.z * s}; }
Point3 operator*(double s, const Point3& a) { return a * s; }
double dot(const Point3& a, const Point3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Point3 cross(const Point3& a, const Point3& b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double norm(const Point3& a) { return std::sqrt(dot(a, a)); }
Point3 normalized(const Point3& a) {
  const double n = norm(a);
  return n > 0.0 ? a * (1.0 / n) : Point3{};
}
double distance(const Point3& a, const Point3& b) { return norm(a - b); }

void TriangleMesh::append(const TriangleMesh& other) {
  const auto offset = static_cast<std::uint32_t>(points.size());
  points.insert(points.end(), other.points.begin(), other.points.end());
  triangles.reserve(triangles.size() + other.triangles.size());
  for (const auto& t : other.triangles) {
    triangles.push_back({t[0] + offset, t[1] + offset, t[2] + offset});
  }
}

double signatureDistance(const Signature& a, const Signature& b) {
  const double centroid = distance(a.centroid, b.centroid);
  const double sizeTerm = std::fabs(std::sqrt(std::max(a.area, 0.0)) - std::sqrt(std::max(b.area, 0.0)));
  const double normalTerm = std::sqrt(std::max(a.area, b.area)) * (1.0 - dot(normalized(a.normal), normalized(b.normal)));
  return centroid + sizeTerm + std::max(0.0, normalTerm);
}

MeshDiagnostics diagnoseMesh(const TriangleMesh& mesh) {
  MeshDiagnostics d;
  std::map<EdgeKey, EdgeUse> edges;
  const auto nPts = static_cast<std::uint32_t>(mesh.points.size());

  for (const auto& t : mesh.triangles) {
    if (t[0] >= nPts || t[1] >= nPts || t[2] >= nPts || t[0] == t[1] || t[1] == t[2] || t[0] == t[2]) {
      ++d.degenerateTriangles;
      continue;
    }
    const Point3& p0 = mesh.points[t[0]];
    const Point3& p1 = mesh.points[t[1]];
    const Point3& p2 = mesh.points[t[2]];
    const double area2 = norm(cross(p1 - p0, p2 - p0));
    d.area += 0.5 * area2;
    d.volume += dot(p0, cross(p1, p2)) / 6.0;
    if (area2 <= 0.0) ++d.degenerateTriangles;

    for (int i = 0; i < 3; ++i) {
      const std::uint32_t u = t[i], v = t[(i + 1) % 3];
      bool fwd = false;
      EdgeKey k = makeKey(u, v, fwd);
      EdgeUse& use = edges[k];
      if (fwd) ++use.forward; else ++use.backward;
    }
  }

  for (const auto& [key, use] : edges) {
    const int n = use.total();
    if (n == 1) ++d.openEdges;
    if (n > 2) ++d.nonManifoldEdges;
    if (n == 2 && (use.forward != 1 || use.backward != 1)) ++d.orientationConflicts;
    if (n > 2 && (use.forward == 0 || use.backward == 0)) ++d.orientationConflicts;
  }
  d.watertight = d.openEdges == 0 && d.nonManifoldEdges == 0 && !edges.empty();
  d.manifold = d.nonManifoldEdges == 0;
  d.consistentOrientation = d.orientationConflicts == 0 && d.degenerateTriangles == 0 && !edges.empty();
  return d;
}

double windingNumber(const TriangleMesh& mesh, const Point3& p) {
  double total = 0.0;
  for (const auto& t : mesh.triangles) {
    const Point3 a = mesh.points[t[0]] - p;
    const Point3 b = mesh.points[t[1]] - p;
    const Point3 c = mesh.points[t[2]] - p;
    const double la = norm(a), lb = norm(b), lc = norm(c);
    const double det = dot(a, cross(b, c));
    const double denom = la * lb * lc + dot(a, b) * lc + dot(a, c) * lb + dot(b, c) * la;
    total += 2.0 * std::atan2(det, denom);  // solid angle of the triangle, signed
  }
  return total / (4.0 * kPi);
}

bool pointInsideClosedMesh(const TriangleMesh& mesh, const Point3& p) {
  return windingNumber(mesh, p) > 0.5;
}

std::vector<std::vector<std::uint32_t>> boundaryLoops(const TriangleMesh& mesh) {
  // Directed boundary edges (as used by their triangle), so loops follow the outward orientation.
  std::map<EdgeKey, EdgeUse> edges;
  std::map<EdgeKey, std::pair<std::uint32_t, std::uint32_t>> directed;
  for (const auto& t : mesh.triangles) {
    for (int i = 0; i < 3; ++i) {
      const std::uint32_t u = t[i], v = t[(i + 1) % 3];
      bool fwd = false;
      EdgeKey k = makeKey(u, v, fwd);
      EdgeUse& use = edges[k];
      if (fwd) ++use.forward; else ++use.backward;
      directed[k] = {u, v};
    }
  }
  std::map<std::uint32_t, std::uint32_t> next;
  for (const auto& [k, use] : edges) {
    if (use.total() != 1) continue;
    const auto [u, v] = directed[k];
    next[u] = v;
  }

  std::vector<std::vector<std::uint32_t>> loops;
  std::map<std::uint32_t, bool> visited;
  for (const auto& [start, _] : next) {
    if (visited[start]) continue;
    std::vector<std::uint32_t> loop;
    std::uint32_t cur = start;
    while (!visited[cur]) {
      visited[cur] = true;
      loop.push_back(cur);
      auto it = next.find(cur);
      if (it == next.end()) break;
      cur = it->second;
      if (cur == start) break;
    }
    if (loop.size() >= 3) loops.push_back(std::move(loop));
  }
  return loops;
}

Signature meshSignature(const TriangleMesh& mesh) {
  Signature s;
  Point3 areaWeighted;
  Point3 normalSum;
  double area = 0.0;
  for (const auto& t : mesh.triangles) {
    const Point3& p0 = mesh.points[t[0]];
    const Point3& p1 = mesh.points[t[1]];
    const Point3& p2 = mesh.points[t[2]];
    const Point3 n2 = cross(p1 - p0, p2 - p0);  // twice the area times the unit normal
    const double a = 0.5 * norm(n2);
    area += a;
    areaWeighted = areaWeighted + ((p0 + p1 + p2) * (a / 3.0));
    normalSum = normalSum + n2;
  }
  s.area = area;
  s.centroid = area > 0.0 ? areaWeighted * (1.0 / area) : Point3{};
  s.normal = normalized(normalSum);
  return s;
}

namespace {
// Jacobi eigen-decomposition of a symmetric 3x3 matrix. Returns eigenvalues and
// eigenvectors as columns of V.
void jacobi3(double A[3][3], double w[3], double V[3][3]) {
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) V[i][j] = (i == j) ? 1.0 : 0.0;
  for (int sweep = 0; sweep < 50; ++sweep) {
    double off = std::fabs(A[0][1]) + std::fabs(A[0][2]) + std::fabs(A[1][2]);
    if (off < 1e-300) break;
    for (int p = 0; p < 2; ++p) {
      for (int q = p + 1; q < 3; ++q) {
        if (std::fabs(A[p][q]) < 1e-300) continue;
        const double theta = 0.5 * (A[q][q] - A[p][p]) / A[p][q];
        const double t = (theta >= 0 ? 1.0 : -1.0) / (std::fabs(theta) + std::sqrt(theta * theta + 1.0));
        const double c = 1.0 / std::sqrt(t * t + 1.0), s = t * c;
        for (int k = 0; k < 3; ++k) {
          const double akp = A[k][p], akq = A[k][q];
          A[k][p] = c * akp - s * akq;
          A[k][q] = s * akp + c * akq;
        }
        for (int k = 0; k < 3; ++k) {
          const double apk = A[p][k], aqk = A[q][k];
          A[p][k] = c * apk - s * aqk;
          A[q][k] = s * apk + c * aqk;
        }
        for (int k = 0; k < 3; ++k) {
          const double vkp = V[k][p], vkq = V[k][q];
          V[k][p] = c * vkp - s * vkq;
          V[k][q] = s * vkp + c * vkq;
        }
      }
    }
  }
  for (int i = 0; i < 3; ++i) w[i] = A[i][i];
}
}  // namespace

PlaneFit fitPlane(const std::vector<Point3>& pts) {
  PlaneFit f;
  if (pts.size() < 3) return f;
  Point3 c;
  for (const auto& p : pts) c = c + p;
  c = c * (1.0 / static_cast<double>(pts.size()));

  double A[3][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
  for (const auto& p : pts) {
    const Point3 d = p - c;
    const double v[3] = {d.x, d.y, d.z};
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j) A[i][j] += v[i] * v[j];
  }
  double w[3];
  double V[3][3];
  jacobi3(A, w, V);
  // Smallest eigenvalue gives the plane normal.
  int imin = 0;
  for (int i = 1; i < 3; ++i)
    if (w[i] < w[imin]) imin = i;
  f.centroid = c;
  f.normal = normalized({V[0][imin], V[1][imin], V[2][imin]});
  double maxDev = 0.0, sumSq = 0.0;
  for (const auto& p : pts) {
    const double dev = std::fabs(dot(p - c, f.normal));
    maxDev = std::max(maxDev, dev);
    sumSq += dev * dev;
  }
  f.maxDeviation = maxDev;
  f.rmsDeviation = std::sqrt(sumSq / static_cast<double>(pts.size()));
  return f;
}

}  // namespace fluidx
