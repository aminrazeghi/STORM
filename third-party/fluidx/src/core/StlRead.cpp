#include <cctype>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <tuple>

#include "fluidx/Extractor.hpp"

namespace fluidx {

namespace {

// Key for merging coincident vertices: exact bit pattern of the coordinates.
using VertexKey = std::tuple<std::uint64_t, std::uint64_t, std::uint64_t>;

std::uint64_t bits(double d) {
  std::uint64_t u = 0;
  std::memcpy(&u, &d, sizeof u);
  return u;
}

class Welder {
 public:
  explicit Welder(TriangleMesh& m) : mesh_(m) {}
  std::uint32_t id(const Point3& p) {
    VertexKey k{bits(p.x), bits(p.y), bits(p.z)};
    auto [it, inserted] = index_.try_emplace(k, static_cast<std::uint32_t>(mesh_.points.size()));
    if (inserted) mesh_.points.push_back(p);
    return it->second;
  }

 private:
  TriangleMesh& mesh_;
  std::map<VertexKey, std::uint32_t> index_;
};

bool parseAscii(const std::string& data, TriangleMesh& out, std::string& error) {
  std::istringstream in(data);
  std::string word;
  Welder w(out);
  std::array<std::uint32_t, 3> tri{};
  int vcount = 0;
  bool inFacet = false;
  while (in >> word) {
    for (auto& c : word) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (word == "vertex") {
      Point3 p;
      if (!(in >> p.x >> p.y >> p.z)) {
        error = "malformed vertex line in ASCII STL";
        return false;
      }
      if (vcount >= 3) {
        error = "facet with more than three vertices in ASCII STL";
        return false;
      }
      tri[static_cast<std::size_t>(vcount++)] = w.id(p);
    } else if (word == "endfacet") {
      if (vcount == 3) out.triangles.push_back(tri);
      vcount = 0;
      inFacet = false;
    } else if (word == "facet") {
      inFacet = true;
    }
  }
  (void)inFacet;
  if (out.triangles.empty()) {
    error = "no facets found in ASCII STL";
    return false;
  }
  return true;
}

bool parseBinary(const std::string& data, TriangleMesh& out, std::string& error) {
  if (data.size() < 84) {
    error = "binary STL is truncated";
    return false;
  }
  std::uint32_t count = 0;
  std::memcpy(&count, data.data() + 80, 4);
  const std::size_t expected = 84 + static_cast<std::size_t>(count) * 50;
  if (data.size() < expected) {
    error = "binary STL is truncated: header claims " + std::to_string(count) + " facets";
    return false;
  }
  Welder w(out);
  const char* p = data.data() + 84;
  for (std::uint32_t f = 0; f < count; ++f, p += 50) {
    std::array<std::uint32_t, 3> tri{};
    for (int v = 0; v < 3; ++v) {
      float xyz[3];
      std::memcpy(xyz, p + 12 + 12 * v, 12);
      tri[static_cast<std::size_t>(v)] = w.id({xyz[0], xyz[1], xyz[2]});
    }
    out.triangles.push_back(tri);
  }
  return true;
}

}  // namespace

bool readStlFile(const std::filesystem::path& path, TriangleMesh& out, std::string& error) {
  out = TriangleMesh{};
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    error = "cannot open STL: " + path.string();
    return false;
  }
  const std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  // Binary files may start with "solid" too; trust the size check over the header.
  const bool looksAscii = data.size() >= 5 && data.compare(0, 5, "solid") == 0;
  bool ok = false;
  if (looksAscii) {
    ok = parseAscii(data, out, error);
    if (!ok) {
      out = TriangleMesh{};
      if (data.size() >= 84) ok = parseBinary(data, out, error);
    }
  } else {
    ok = parseBinary(data, out, error);
  }
  return ok;
}

}  // namespace fluidx
