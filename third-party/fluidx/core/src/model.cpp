#include "fluidx/model.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>

#include <BRepTools.hxx>
#include <BRep_Builder.hxx>
#include <IGESCAFControl_Reader.hxx>
#include <Interface_Static.hxx>
#include <STEPCAFControl_Reader.hxx>
#include <TDF_ChildIterator.hxx>
#include <TDF_LabelSequence.hxx>
#include <TDataStd_Name.hxx>
#include <TDocStd_Document.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>
#include <XCAFApp_Application.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>

#include "fluidx/progress.hpp"
#include "geom.hpp"

namespace fluidx {
namespace {

std::string labelName(const TDF_Label& l) {
  Handle(TDataStd_Name) n;
  if (!l.FindAttribute(TDataStd_Name::GetID(), n)) return {};
  const TCollection_ExtendedString& s = n->Get();
  std::string out(s.LengthOfCString() + 1, '\0');
  char* p = out.data();
  const int len = s.ToUTF8CString(p);
  out.resize(len);
  return out;
}

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
  return s;
}

struct Leaf {
  std::string name;
  TopoDS_Shape shape;
};

void collect(const Handle(XCAFDoc_ShapeTool)& st, const TDF_Label& label, const TopLoc_Location& loc,
             const std::string& name, std::vector<Leaf>& out) {
  if (XCAFDoc_ShapeTool::IsAssembly(label)) {
    TDF_LabelSequence comps;
    XCAFDoc_ShapeTool::GetComponents(label, comps, Standard_False);
    for (int i = 1; i <= comps.Length(); ++i) {
      const TDF_Label& c = comps.Value(i);
      TDF_Label ref;
      if (!XCAFDoc_ShapeTool::GetReferredShape(c, ref)) continue;
      std::string n = labelName(ref);
      if (n.empty()) n = labelName(c);
      collect(st, ref, loc * XCAFDoc_ShapeTool::GetLocation(c), n, out);
    }
    return;
  }
  TopoDS_Shape s = XCAFDoc_ShapeTool::GetShape(label);
  if (s.IsNull()) return;
  if (!loc.IsIdentity()) s = s.Moved(loc);
  out.push_back({name.empty() ? labelName(label) : name, s});
}

std::vector<Leaf> readXcaf(const std::string& path, bool iges, const Progress* progress) {
  Handle(TDocStd_Document) doc;
  XCAFApp_Application::GetApplication()->NewDocument("MDTV-XCAF", doc);
  Handle(geom::ProgressBridge) bridge = new geom::ProgressBridge(progress, 0.0, 1.0, "reading");
  bool ok = false;
  if (iges) {
    IGESCAFControl_Reader r;
    r.SetNameMode(true);
    if (r.ReadFile(path.c_str()) != IFSelect_RetDone) throw Error("cannot read IGES file: " + path);
    ok = r.Transfer(doc, bridge->Start());
  } else {
    STEPCAFControl_Reader r;
    r.SetNameMode(true);
    r.SetColorMode(false);
    r.SetLayerMode(false);
    if (r.ReadFile(path.c_str()) != IFSelect_RetDone) throw Error("cannot read STEP file: " + path);
    ok = r.Transfer(doc, bridge->Start());
  }
  if (progress) progress->check();
  if (!ok) throw Error("failed to transfer shapes from " + path);

  Handle(XCAFDoc_ShapeTool) st = XCAFDoc_DocumentTool::ShapeTool(doc->Main());
  TDF_LabelSequence roots;
  st->GetFreeShapes(roots);
  std::vector<Leaf> leaves;
  for (int i = 1; i <= roots.Length(); ++i)
    collect(st, roots.Value(i), TopLoc_Location(), labelName(roots.Value(i)), leaves);
  return leaves;
}

}  // namespace

Model Model::load(const std::string& path, const Progress* progress) {
  namespace fs = std::filesystem;
  geom::quietOcct();
  if (!fs::exists(path)) throw Error("file not found: " + path);
  const std::string ext = lower(fs::path(path).extension().string());

  std::vector<Leaf> leaves;
  if (ext == ".brep" || ext == ".brp") {
    TopoDS_Shape s;
    BRep_Builder b;
    if (!BRepTools::Read(s, path.c_str(), b)) throw Error("cannot read BRep file: " + path);
    leaves.push_back({fs::path(path).stem().string(), s});
  } else if (ext == ".igs" || ext == ".iges") {
    leaves = readXcaf(path, true, progress);
  } else {
    leaves = readXcaf(path, false, progress);
  }

  Model m;
  m.path_ = path;
  std::map<std::string, int> seen;
  auto unique = [&](std::string n) {
    if (n.empty()) n = "body";
    int& count = seen[n];
    ++count;
    return count == 1 ? n : n + " (" + std::to_string(count) + ")";
  };

  auto addBody = [&](const std::string& base, const TopoDS_Shape& s, bool solid) {
    Body b;
    b.index = static_cast<int>(m.bodies_.size());
    b.name = unique(base);
    b.shape = s;
    TopTools_IndexedMapOfShape faces;
    TopExp::MapShapes(s, TopAbs_FACE, faces);
    b.faces = faces.Extent();
    b.bbox = geom::bbox(s);
    if (solid) {
      b.volume = geom::volume(s);
      if (b.volume < 0) {  // inside-out solid
        b.shape.Reverse();
        b.volume = -b.volume;
      }
      b.closed = b.volume > 0 && geom::isClosedSolid(b.shape);
    }
    m.bodies_.push_back(std::move(b));
  };

  for (const auto& leaf : leaves) {
    std::vector<TopoDS_Shape> solids;
    for (TopExp_Explorer ex(leaf.shape, TopAbs_SOLID); ex.More(); ex.Next()) solids.push_back(ex.Current());
    for (size_t i = 0; i < solids.size(); ++i)
      addBody(solids.size() == 1 ? leaf.name : leaf.name + "." + std::to_string(i + 1), solids[i], true);
    // Shells that are not part of a solid: kept as open bodies so the user sees them.
    int k = 0;
    for (TopExp_Explorer ex(leaf.shape, TopAbs_SHELL, TopAbs_SOLID); ex.More(); ex.Next())
      addBody(k++ == 0 ? leaf.name : leaf.name + "." + std::to_string(k), ex.Current(), false);
    if (solids.empty() && k == 0) {
      TopExp_Explorer ex(leaf.shape, TopAbs_FACE, TopAbs_SHELL);
      if (ex.More()) addBody(leaf.name, leaf.shape, false);
    }
  }
  if (m.bodies_.empty()) throw Error("no bodies found in " + path);
  return m;
}

BBox Model::bbox() const {
  BBox b;
  for (const auto& body : bodies_)
    if (body.closed) b.add(body.bbox);
  return b;
}

int Model::find(const std::string& name) const {
  for (const auto& b : bodies_)
    if (b.name == name) return b.index;
  return -1;
}

}  // namespace fluidx
