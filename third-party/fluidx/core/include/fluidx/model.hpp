#pragma once
#include <string>
#include <vector>

#include <TopoDS_Shape.hxx>

#include "fluidx/types.hpp"

namespace fluidx {

class Progress;

// One solid of the imported assembly.
struct Body {
  int index = -1;
  std::string name;
  TopoDS_Shape shape;   // a TopoDS_Solid (or the open shell, when closed == false)
  bool closed = false;  // a closed, valid solid that can bound the fluid
  double volume = 0;
  int faces = 0;
  BBox bbox;
};

// An imported CAD file split into named bodies.
class Model {
 public:
  // Reads STEP (.step/.stp), IGES (.iges/.igs) or OCCT BRep (.brep).
  // Assembly structure is flattened; instance names are made unique.
  static Model load(const std::string& path, const Progress* progress = nullptr);

  const std::string& path() const { return path_; }
  const std::vector<Body>& bodies() const { return bodies_; }
  std::vector<Body>& bodies() { return bodies_; }
  BBox bbox() const;  // of closed bodies

  // Index of the body with that name, or -1.
  int find(const std::string& name) const;

 private:
  std::string path_;
  std::vector<Body> bodies_;
};

}  // namespace fluidx
