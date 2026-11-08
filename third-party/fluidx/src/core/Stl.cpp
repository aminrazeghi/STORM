#include <cstdio>
#include <fstream>
#include <stdexcept>

#include "fluidx/Extractor.hpp"

namespace fluidx {

void writeMultiSolidAsciiStl(const std::filesystem::path& path,
                             const std::vector<Point3>& points,
                             const std::vector<NamedSolid>& solids) {
  std::ofstream out(path);
  if (!out) throw std::runtime_error("cannot write STL: " + path.string());

  char buf[64];
  auto fmt = [&buf](double v) -> const char* {
    std::snprintf(buf, sizeof buf, "%.9e", v);
    return buf;
  };

  for (const auto& solid : solids) {
    out << "solid " << solid.name << "\n";
    for (const auto& t : solid.triangles) {
      const Point3& p0 = points.at(t[0]);
      const Point3& p1 = points.at(t[1]);
      const Point3& p2 = points.at(t[2]);
      const Point3 n = normalized(cross(p1 - p0, p2 - p0));
      out << "  facet normal " << fmt(n.x) << " " << fmt(n.y) << " " << fmt(n.z) << "\n";
      out << "    outer loop\n";
      for (const Point3* p : {&p0, &p1, &p2}) {
        out << "      vertex " << fmt(p->x) << " " << fmt(p->y) << " " << fmt(p->z) << "\n";
      }
      out << "    endloop\n";
      out << "  endfacet\n";
    }
    out << "endsolid " << solid.name << "\n";
  }
  if (!out) throw std::runtime_error("error while writing STL: " + path.string());
}

}  // namespace fluidx
