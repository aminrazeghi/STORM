// STEP to STL with OpenCASCADE: compiled only when it is found (cmake/Occt.cmake)
#include "GeometryConverter.h"

#include <QFileInfo>
#include <QRegularExpression>

#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Cut.hxx>
#include <BRepAlgoAPI_Fuse.hxx>
#include <ShapeUpgrade_UnifySameDomain.hxx>
#include <TopTools_ListOfShape.hxx>
#include <BRepBndLib.hxx>
#include <BRepClass3d_SolidClassifier.hxx>
#include <BRepGProp.hxx>
#include <BRepPrimAPI_MakeBox.hxx>
#include <GProp_GProps.hxx>
#include <STEPCAFControl_Writer.hxx>
#include <STEPControl_StepModelType.hxx>
#include <gp_Ax2.hxx>
#include <gp_Trsf.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRepBuilderAPI_Transform.hxx>
#include <BRep_Builder.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRepAdaptor_Surface.hxx>
#include <BRepAlgoAPI_Splitter.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <TopTools_ListOfShape.hxx>
#include <gp_Ax3.hxx>
#include <gp_Pln.hxx>
#include <limits>
#include <BRep_Tool.hxx>
#include <Bnd_Box.hxx>
#include <Poly_Triangulation.hxx>
#include <STEPCAFControl_Reader.hxx>
#include <Standard_Failure.hxx>
#include <TDF_LabelSequence.hxx>
#include <TDataStd_Name.hxx>
#include <TDocStd_Document.hxx>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <TopoDS_Compound.hxx>
#include <TopoDS_Face.hxx>
#include <UnitsMethods_LengthUnit.hxx>
#include <XCAFApp_Application.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>

#include <algorithm>
#include <cmath>
#include <array>
#include <functional>
#include <vector>

namespace GeometryConverter {

namespace detail {
bool writeStl(const QString &path, const QStringList &names,
              const std::vector<std::vector<std::array<std::array<double, 3>, 3>>> &parts, QString &error);
}

namespace {

QString labelName(const TDF_Label &label) {
  Handle(TDataStd_Name) name;
  if (label.IsNull() || !label.FindAttribute(TDataStd_Name::GetID(), name))
    return {};
  const TCollection_ExtendedString &text = name->Get();
  return QString::fromUtf16(reinterpret_cast<const char16_t *>(text.ToExtString()), text.Length());
}

struct Body {
  QString name;
  TopoDS_Shape shape;
};

// Every body of the document's assemblies, placed where the assemblies put it: each part
// instance whole, or with split each of its solids apart (see below)
std::vector<Body> bodies(const Handle(XCAFDoc_ShapeTool) & tool, bool split) {
  std::vector<Body> found;
  // Faces of a split part in no shell, beside its solids or shells: fluidx leaves them out,
  // so they come after every body it has, which keeps its indices
  std::vector<Body> loose;
  std::function<void(const TDF_Label &, const TopLoc_Location &)> visit = [&](const TDF_Label &label,
                                                                           const TopLoc_Location &parent) {
    TDF_Label referred = label;
    const bool reference = XCAFDoc_ShapeTool::IsReference(label);
    if (reference)
      XCAFDoc_ShapeTool::GetReferredShape(label, referred);
    // An instance's own name, else its part's
    QString name = labelName(label);
    if (name.isEmpty() || (reference && name.startsWith(QLatin1String("=>"))))
      name = labelName(referred);
    if (XCAFDoc_ShapeTool::IsAssembly(referred)) {
      const TopLoc_Location here = reference ? parent * XCAFDoc_ShapeTool::GetLocation(label) : parent;
      TDF_LabelSequence components;
      XCAFDoc_ShapeTool::GetComponents(referred, components);
      for (const TDF_Label &component : components)
        visit(component, here);
      return;
    }
    // An instance's shape already carries its own placement
    TopoDS_Shape shape = XCAFDoc_ShapeTool::GetShape(label);
    if (shape.IsNull())
      return;
    shape = shape.Moved(parent);
    if (!split) {
      found.push_back({name, shape});
      return;
    }
    // Each solid of a part is a body, as CAD programs list them and fluidx reads them (a
    // tube bundle stored as one part of five solids is five bodies), then each shell in no
    // solid, then, with neither, the part's faces as one: fluidx::Model::load's order, so a
    // body's index here is its index in the view and the tree
    std::vector<TopoDS_Shape> solids;
    for (TopExp_Explorer explorer(shape, TopAbs_SOLID); explorer.More(); explorer.Next())
      solids.push_back(explorer.Current());
    for (size_t i = 0; i < solids.size(); ++i)
      found.push_back({solids.size() == 1 ? name : QStringLiteral("%1.%2").arg(name).arg(i + 1), solids[i]});
    int shells = 0;
    for (TopExp_Explorer explorer(shape, TopAbs_SHELL, TopAbs_SOLID); explorer.More(); explorer.Next()) {
      ++shells;
      found.push_back({shells == 1 ? name : QStringLiteral("%1.%2").arg(name).arg(shells), explorer.Current()});
    }
    if (TopExp_Explorer(shape, TopAbs_FACE, TopAbs_SHELL).More()) {
      if (solids.empty() && shells == 0) {
        found.push_back({name, shape});
      } else {
        BRep_Builder builder;
        TopoDS_Compound faces;
        builder.MakeCompound(faces);
        for (TopExp_Explorer explorer(shape, TopAbs_FACE, TopAbs_SHELL); explorer.More(); explorer.Next())
          builder.Add(faces, explorer.Current());
        loose.push_back({name + QStringLiteral(" (faces)"), faces});
      }
    }
  };
  TDF_LabelSequence roots;
  tool->GetFreeShapes(roots);
  for (const TDF_Label &root : roots)
    visit(root, TopLoc_Location());
  found.insert(found.end(), loose.begin(), loose.end());
  return found;
}

// Every body of a STEP file in metres, placed by its assemblies (split: each solid apart, in
// fluidx's order); false with error, or throws Standard_Failure
bool readStepBodies(const QString &source, std::vector<Body> &found, QString &error, bool split = false) {
  const std::lock_guard<std::mutex> lock(stepExchangeMutex());
  const QString fileName = QFileInfo(source).fileName();
  Handle(TDocStd_Document) document;
  const Handle(XCAFApp_Application) application = XCAFApp_Application::GetApplication();
  application->NewDocument("MDTV-XCAF", document);
  // The application keeps every document it made until it is closed, with all its
  // shapes: about 120 kB for a small file at each import, as ASan found. Closed on
  // every way out; the shapes found stay valid
  struct Closer {
    const Handle(XCAFApp_Application) &application;
    Handle(TDocStd_Document) &document;
    ~Closer() {
      if (!document.IsNull() && document->IsOpened())
        application->Close(document);
    }
  } closer{application, document};
  // The reader scales the file's units to the document's: metres, as OpenFOAM's
  XCAFDoc_DocumentTool::SetLengthUnit(document, 1.0, UnitsMethods_LengthUnit_Meter);

  STEPCAFControl_Reader reader;
  reader.SetNameMode(true);
  if (reader.ReadFile(QFileInfo(source).absoluteFilePath().toLocal8Bit().constData()) != IFSelect_RetDone) {
    error = QObject::tr("%1 could not be read as a STEP file.").arg(fileName);
    return false;
  }
  if (!reader.Transfer(document)) {
    error = QObject::tr("%1 was read, but none of its shapes could be translated.").arg(fileName);
    return false;
  }
  found = bodies(XCAFDoc_DocumentTool::ShapeTool(document->Main()), split);
  return true;
}

// A flat face with more loops than this (a plate under pins) is cut up to be meshed: below
// it, cutting gains nothing (the heat exchangers in data/cad, with or without it)
constexpr int kCrowdedFaceWires = 64;

using Triangle = std::array<std::array<double, 3>, 3>;

// The triangles of a meshed face, turned outward
std::vector<Triangle> faceTriangles(const TopoDS_Face &face, bool *meshed) {
  std::vector<Triangle> triangles;
  TopLoc_Location location;
  const Handle(Poly_Triangulation) mesh = BRep_Tool::Triangulation(face, location);
  *meshed = !mesh.IsNull();
  if (mesh.IsNull())
    return triangles;
  const gp_Trsf placement = location.Transformation();
  // A reversed face's triangles turn the other way
  const bool reversed = face.Orientation() == TopAbs_REVERSED;
  for (int i = 1; i <= mesh->NbTriangles(); ++i) {
    int a, b, c;
    mesh->Triangle(i).Get(a, b, c);
    if (reversed)
      std::swap(b, c);
    Triangle triangle;
    const int corners[3] = {a, b, c};
    for (int k = 0; k < 3; ++k) {
      const gp_Pnt p = mesh->Node(corners[k]).Transformed(placement);
      triangle[size_t(k)] = {p.X(), p.Y(), p.Z()};
    }
    triangles.push_back(triangle);
  }
  return triangles;
}

// A body to mesh: as it is, or with its faces cut by a grid of planes across each flat face
// of many loops. OCCT's mesher meshes faces in parallel, but a face on one thread, and it
// recovers a face's boundary in time that grows with its loops, the more so where their
// edges have loose tolerances: a water block's plate under 337 pins took 48 s, and its
// fluid's 92 s, for 17,000 triangles, so its 32 cores were idle. Cut into pieces of a few
// loops each, they take a second together. The cut is a General Fuse
// (BRepAlgoAPI_Splitter) of every face of the body, so an edge the cut splits is split in
// both faces that share it, and a closed surface stays closed (ShapeUpgrade_ShapeDivideArea
// split a hole's edge in the plate but not in the pin's wall, which left gaps). Flaws
// already in the CAD (that plate's two pins whose edges do not meet) can come out as other
// flaws, open edges as non-manifold ones. The STL does not keep faces apart.
TopoDS_Shape dividedForMeshing(const TopoDS_Shape &shape) {
  struct Crowded {
    gp_Dir normal;
    Bnd_Box box;
    int wires = 0;
  };
  std::vector<Crowded> crowded;
  for (TopExp_Explorer faces(shape, TopAbs_FACE); faces.More(); faces.Next()) {
    const TopoDS_Face &face = TopoDS::Face(faces.Current());
    int wires = 0;
    for (TopExp_Explorer wire(face, TopAbs_WIRE); wire.More(); wire.Next())
      ++wires;
    if (wires <= kCrowdedFaceWires)
      continue;
    const BRepAdaptor_Surface surface(face);
    if (surface.GetType() != GeomAbs_Plane)
      continue;
    const gp_Dir normal = surface.Plane().Axis().Direction();
    auto same = std::find_if(crowded.begin(), crowded.end(),
                             [&normal](const Crowded &other) { return other.normal.IsParallel(normal, 1e-6); });
    if (same == crowded.end())
      same = crowded.insert(crowded.end(), Crowded{normal, {}, 0});
    BRepBndLib::Add(face, same->box);
    same->wires = std::max(same->wires, wires);
  }
  if (crowded.empty())
    return shape;
  try {
    Bnd_Box all;
    BRepBndLib::Add(shape, all);
    const double reach = std::sqrt(all.SquareExtent());
    const gp_Pnt centre = (all.CornerMin().XYZ() + all.CornerMax().XYZ()) / 2;
    TopTools_ListOfShape tools;
    for (const Crowded &face : crowded) {
      // About four holes a piece: lines each way, at most eight
      const int lines = std::clamp(int(std::ceil(std::sqrt(face.wires / 4.0))), 2, 8);
      const gp_Ax3 frame(centre, face.normal);
      const gp_Dir across[2] = {frame.XDirection(), frame.YDirection()};
      for (const gp_Dir &direction : across) {
        // The crowded faces' extent along this direction
        double low = std::numeric_limits<double>::max(), high = -low;
        double x0, y0, z0, x1, y1, z1;
        face.box.Get(x0, y0, z0, x1, y1, z1);
        for (int corner = 0; corner < 8; ++corner) {
          const gp_Pnt p(corner & 1 ? x1 : x0, corner & 2 ? y1 : y0, corner & 4 ? z1 : z0);
          const double along = gp_Vec(direction).Dot(gp_Vec(gp_Pnt(0, 0, 0), p));
          low = std::min(low, along);
          high = std::max(high, along);
        }
        for (int i = 1; i < lines; ++i) {
          // Off round fractions, so a cut does not run along an edge already there
          const double at = low + (high - low) * (i + 0.0371) / lines;
          const gp_Pnt origin = gp_Pnt(0, 0, 0).Translated(gp_Vec(direction) * at);
          tools.Append(BRepBuilderAPI_MakeFace(gp_Pln(origin, direction), -2 * reach, 2 * reach, -2 * reach, 2 * reach).Face());
        }
      }
    }
    TopoDS_Compound faces;
    BRep_Builder builder;
    builder.MakeCompound(faces);
    for (TopExp_Explorer face(shape, TopAbs_FACE); face.More(); face.Next())
      builder.Add(faces, face.Current());
    TopTools_ListOfShape arguments;
    arguments.Append(faces);
    BRepAlgoAPI_Splitter splitter;
    splitter.SetArguments(arguments);
    splitter.SetTools(tools);
    splitter.SetRunParallel(true);
    splitter.Build();
    if (!splitter.IsDone() || splitter.HasErrors() || splitter.Shape().IsNull())
      return shape;
    return splitter.Shape();
  } catch (const Standard_Failure &) {
    return shape;
  }
}

// Each body turned by rotation about the origin, as a placement (the triangulation and the
// STEP writer both apply it)
void turned(std::vector<Body> &found, const CadOrientation::Rotation &rotation) {
  if (CadOrientation::isIdentity(rotation))
    return;
  const auto &r = rotation;
  gp_Trsf transform;
  transform.SetValues(r[0], r[1], r[2], 0, r[3], r[4], r[5], 0, r[6], r[7], r[8], 0);
  const TopLoc_Location location(transform);
  for (Body &body : found)
    body.shape = body.shape.Moved(location);
}

double linearDeflection(const std::vector<Body> &found, const StepOptions &options, Bnd_Box *box) {
  for (const Body &body : found)
    BRepBndLib::Add(body.shape, *box);
  if (box->IsVoid())
    return 0;
  const double diagonal = std::sqrt(box->SquareExtent());
  return options.linearDeflection > 0 ? options.linearDeflection : options.relativeDeflection * diagonal;
}

} // namespace

Result fluidToStl(const QString &source, const QStringList &ports, const QString &stl, const StepOptions &options,
                  const QString &wallsName) {
  Result result;
  const QString fileName = QFileInfo(source).fileName();
  try {
    std::vector<Body> found;
    if (!readStepBodies(source, found, result.error))
      return result;
    turned(found, options.rotation);
    Bnd_Box box;
    const double linear = linearDeflection(found, options, &box);
    if (!(linear > 0)) {
      result.error = QObject::tr("%1 has no shapes with surfaces.").arg(fileName);
      return result;
    }
    // Each port's faces, and the box around them, to test the fluid's faces against
    struct Port {
      QString name;
      TopoDS_Compound faces;
      Bnd_Box box;
    };
    std::vector<Port> portShapes;
    QStringList taken{wallsName};
    for (const QString &file : ports) {
      std::vector<Body> portBodies;
      if (!readStepBodies(file, portBodies, result.error))
        return result;
      Port port;
      QStringList none;
      port.name = partName(QFileInfo(file).completeBaseName(), taken);
      BRep_Builder builder;
      builder.MakeCompound(port.faces);
      for (const Body &body : portBodies) {
        for (TopExp_Explorer faces(body.shape, TopAbs_FACE); faces.More(); faces.Next())
          builder.Add(port.faces, faces.Current());
        BRepBndLib::Add(body.shape, port.box);
      }
      portShapes.push_back(port);
    }
    // A face on a port lies in its plane: far nearer than any wall's middle
    const double tolerance = std::max(1e-9, 1e-6 * std::sqrt(box.SquareExtent()));
    for (Port &port : portShapes)
      port.box.Enlarge(10 * tolerance);

    std::vector<std::vector<Triangle>> parts(portShapes.size() + 1);
    int unmeshed = 0;
    for (const Body &body : found) {
      const TopoDS_Shape shape = dividedForMeshing(body.shape);
      BRepMesh_IncrementalMesh mesher(shape, linear, false, options.angularDeflection, true);
      for (TopExp_Explorer faces(shape, TopAbs_FACE); faces.More(); faces.Next()) {
        const TopoDS_Face &face = TopoDS::Face(faces.Current());
        bool meshed = false;
        std::vector<Triangle> triangles = faceTriangles(face, &meshed);
        if (!meshed) {
          ++unmeshed;
          continue;
        }
        if (triangles.empty())
          continue;
        // Where its first triangle's middle is
        const Triangle &first = triangles.front();
        const gp_Pnt middle((first[0][0] + first[1][0] + first[2][0]) / 3, (first[0][1] + first[1][1] + first[2][1]) / 3,
                            (first[0][2] + first[1][2] + first[2][2]) / 3);
        size_t into = 0;
        for (size_t p = 0; p < portShapes.size() && into == 0; ++p) {
          if (portShapes[p].box.IsOut(middle))
            continue;
          BRepExtrema_DistShapeShape distance(BRepBuilderAPI_MakeVertex(middle).Vertex(), portShapes[p].faces);
          if (distance.IsDone() && distance.NbSolution() > 0 && distance.Value() <= tolerance)
            into = p + 1;
        }
        auto &part = parts[into];
        part.insert(part.end(), triangles.begin(), triangles.end());
      }
    }
    if (unmeshed > 0)
      result.warnings << QObject::tr("%n face(s) could not be triangulated and are missing from the STL.", "", unmeshed);
    QStringList names;
    std::vector<std::vector<Triangle>> written;
    for (size_t p = 0; p < parts.size(); ++p) {
      const QString name = p == 0 ? wallsName : portShapes[p - 1].name;
      if (parts[p].empty()) {
        if (p > 0)
          result.warnings << QObject::tr("No face of the fluid lies on %1, so it is not a patch.").arg(name);
        continue;
      }
      result.triangles += qint64(parts[p].size());
      names << name;
      written.push_back(std::move(parts[p]));
    }
    if (written.empty()) {
      result.error = QObject::tr("%1 has no surfaces that could be triangulated.").arg(fileName);
      return result;
    }
    result.inMetres = true;
    result.parts = names;
    if (!detail::writeStl(stl, result.parts, written, result.error))
      result.parts.clear();
  } catch (const Standard_Failure &failure) {
    result.error = QObject::tr("OpenCASCADE failed on %1: %2").arg(fileName, QString::fromUtf8(failure.GetMessageString()));
    result.parts.clear();
  }
  return result;
}

Result stepToStl(const QString &source, const QString &stl, const StepOptions &options) {
  Result result;
  const QString fileName = QFileInfo(source).fileName();
  try {
    std::vector<Body> found;
    if (!readStepBodies(source, found, result.error))
      return result;
    turned(found, options.rotation);
    Bnd_Box box;
    const double linear = linearDeflection(found, options, &box);
    if (!(linear > 0)) {
      result.error = QObject::tr("%1 has no shapes with surfaces.").arg(fileName);
      return result;
    }

    QStringList taken;
    QStringList none;
    const QString fallback = partName(QFileInfo(source).completeBaseName(), none);
    std::vector<std::vector<Triangle>> parts;
    int unmeshed = 0;
    for (const Body &body : found) {
      const TopoDS_Shape shape = dividedForMeshing(body.shape);
      BRepMesh_IncrementalMesh mesher(shape, linear, false, options.angularDeflection, true);
      std::vector<Triangle> triangles;
      for (TopExp_Explorer faces(shape, TopAbs_FACE); faces.More(); faces.Next()) {
        bool meshed = false;
        const std::vector<Triangle> face = faceTriangles(TopoDS::Face(faces.Current()), &meshed);
        if (!meshed)
          ++unmeshed;
        triangles.insert(triangles.end(), face.begin(), face.end());
      }
      if (triangles.empty())
        continue;
      result.triangles += qint64(triangles.size());
      result.parts << partName(body.name, taken, fallback);
      parts.push_back(std::move(triangles));
    }
    if (unmeshed > 0)
      result.warnings << QObject::tr("%n face(s) could not be triangulated and are missing from the STL.", "", unmeshed);
    if (parts.empty()) {
      result.error = QObject::tr("%1 has no surfaces that could be triangulated.").arg(fileName);
      return result;
    }
    result.inMetres = true;
    if (!detail::writeStl(stl, result.parts, parts, result.error))
      result.parts.clear();
  } catch (const Standard_Failure &failure) {
    result.error = QObject::tr("OpenCASCADE failed on %1: %2").arg(fileName, QString::fromUtf8(failure.GetMessageString()));
    result.parts.clear();
  }
  return result;
}


namespace {

// A STEP file of shapes, each under its name, in metres as the reader gives them
// The union of bodies' solids, with the faces between touching ones gone and the pieces of
// each face joined; a single solid is left as it is. Throws Standard_Failure
bool fuseBodies(const std::vector<Body> &bodies, TopoDS_Shape &fused, QString &error) {
  std::vector<TopoDS_Shape> solids;
  for (const Body &body : bodies) {
    for (TopExp_Explorer explorer(body.shape, TopAbs_SOLID); explorer.More(); explorer.Next())
      solids.push_back(explorer.Current());
  }
  if (solids.empty()) {
    error = QObject::tr("They have no solids to combine.");
    return false;
  }
  if (solids.size() == 1) {
    fused = solids.front();
    return true;
  }
  TopTools_ListOfShape arguments, tools;
  arguments.Append(solids.front());
  for (size_t i = 1; i < solids.size(); ++i)
    tools.Append(solids[i]);
  BRepAlgoAPI_Fuse fuse;
  fuse.SetArguments(arguments);
  fuse.SetTools(tools);
  fuse.SetRunParallel(true);
  fuse.Build();
  if (!fuse.IsDone() || fuse.HasErrors()) {
    error = QObject::tr("The bodies could not be combined into one.");
    return false;
  }
  ShapeUpgrade_UnifySameDomain unify(fuse.Shape(), true, true, false);
  unify.Build();
  fused = unify.Shape();
  return true;
}

int solidCount(const TopoDS_Shape &shape) {
  int count = 0;
  for (TopExp_Explorer explorer(shape, TopAbs_SOLID); explorer.More(); explorer.Next())
    ++count;
  return count;
}

bool writeStepShapes(const QString &path, const std::vector<Body> &shapes, QString &error) {
  const std::lock_guard<std::mutex> lock(stepExchangeMutex());
  Handle(TDocStd_Document) document;
  const Handle(XCAFApp_Application) application = XCAFApp_Application::GetApplication();
  application->NewDocument("MDTV-XCAF", document);
  struct Closer {
    const Handle(XCAFApp_Application) &application;
    Handle(TDocStd_Document) &document;
    ~Closer() {
      if (!document.IsNull() && document->IsOpened())
        application->Close(document);
    }
  } closer{application, document};
  XCAFDoc_DocumentTool::SetLengthUnit(document, 1.0, UnitsMethods_LengthUnit_Meter);
  const Handle(XCAFDoc_ShapeTool) tool = XCAFDoc_DocumentTool::ShapeTool(document->Main());
  const auto add = [&](const TopoDS_Shape &placed, const QString &name) {
    // Its placement moved into its geometry: a placed shape is written as an assembly
    // around an unnamed product (SOLID), shared by every instance of one part, which
    // fluidx then names its bodies after
    TopoDS_Shape shape = placed;
    if (!placed.Location().IsIdentity()) {
      BRepBuilderAPI_Transform moved(placed.Located(TopLoc_Location()), placed.Location().Transformation(), true);
      shape = moved.Shape();
    }
    const TDF_Label label = tool->AddShape(shape, false);
    const std::u16string text = name.toStdU16String();
    TDataStd_Name::Set(label, TCollection_ExtendedString(reinterpret_cast<const Standard_ExtString>(text.c_str())));
  };
  for (const Body &shape : shapes) {
    // A compound of several solids is written as a part each, <name>.1, <name>.2, ...: as one
    // shape, the writer nests it in a product named COMPOUND, which readers then name its
    // solids after
    if (solidCount(shape.shape) > 1) {
      int index = 0;
      for (TopExp_Explorer explorer(shape.shape, TopAbs_SOLID); explorer.More(); explorer.Next())
        add(explorer.Current(), QStringLiteral("%1.%2").arg(shape.name).arg(++index));
      continue;
    }
    add(shape.shape, shape.name);
  }
  STEPCAFControl_Writer writer;
  if (!writer.Transfer(document, STEPControl_AsIs)) {
    error = QObject::tr("The shapes could not be translated for %1.").arg(QFileInfo(path).fileName());
    return false;
  }
  if (writer.Write(QFileInfo(path).absoluteFilePath().toLocal8Bit().constData()) != IFSelect_RetDone) {
    error = QObject::tr("Cannot write %1.").arg(path);
    return false;
  }
  return true;
}

} // namespace

StepSplit splitStep(const QString &source, const QString &target, const PlaneSplit::Plane &plane, const QString &capFile,
                    const std::array<double, 3> *location) {
  StepSplit result;
  const QString fileName = QFileInfo(source).fileName();
  try {
    std::vector<Body> found;
    if (!readStepBodies(source, found, result.error))
      return result;
    Bnd_Box all;
    for (const Body &body : found)
      BRepBndLib::Add(body.shape, all);
    if (all.IsVoid()) {
      result.error = QObject::tr("%1 has no shapes.").arg(fileName);
      return result;
    }
    const double nl = std::sqrt(plane.normal[0] * plane.normal[0] + plane.normal[1] * plane.normal[1] +
                                plane.normal[2] * plane.normal[2]);
    if (!(nl > 0)) {
      result.error = QObject::tr("The plane's normal has no length.");
      return result;
    }
    const gp_Dir normal(plane.normal[0], plane.normal[1], plane.normal[2]);
    const gp_Pnt origin(plane.origin[0], plane.origin[1], plane.origin[2]);
    const double diagonal = std::sqrt(all.SquareExtent());
    double xmin, ymin, zmin, xmax, ymax, zmax;
    all.Get(xmin, ymin, zmin, xmax, ymax, zmax);
    const gp_Pnt centre((xmin + xmax) / 2, (ymin + ymax) / 2, (zmin + zmax) / 2);
    const double reach = 4 * (diagonal + origin.Distance(centre)) + 1;
    // The half of space removed: a box on the far side of the plane from the normal
    const gp_Dir xDir = std::abs(normal.X()) < 0.9 ? normal.Crossed(gp_Dir(1, 0, 0)) : normal.Crossed(gp_Dir(0, 1, 0));
    const gp_Dir yDir = normal.Crossed(xDir);
    const gp_Pnt corner = origin.Translated(gp_Vec(normal) * -reach + gp_Vec(xDir) * -reach + gp_Vec(yDir) * -reach);
    const TopoDS_Shape removedHalf = BRepPrimAPI_MakeBox(gp_Ax2(corner, normal, xDir), 2 * reach, 2 * reach, reach).Shape();
    const double eps = 1e-9 * diagonal;
    const auto side = [&](const gp_Pnt &p) { return gp_Vec(origin, p).Dot(gp_Vec(normal)); };

    std::vector<Body> kept;
    TopoDS_Compound caps;
    BRep_Builder builder;
    builder.MakeCompound(caps);
    int capFaces = 0;
    const double tolerance = std::max(1e-9, 1e-7 * diagonal);
    for (const Body &body : found) {
      Bnd_Box box;
      BRepBndLib::Add(body.shape, box);
      double a[3], b[3];
      box.Get(a[0], a[1], a[2], b[0], b[1], b[2]);
      double lowest = 1e300, highest = -1e300;
      for (int corner = 0; corner < 8; ++corner) {
        const double d = side(gp_Pnt(corner & 1 ? b[0] : a[0], corner & 2 ? b[1] : a[1], corner & 4 ? b[2] : a[2]));
        lowest = std::min(lowest, d);
        highest = std::max(highest, d);
      }
      if (lowest >= -eps) {
        kept.push_back(body);
        continue;
      }
      if (highest <= eps) {
        ++result.removed;
        continue;
      }
      BRepAlgoAPI_Cut cut(body.shape, removedHalf);
      if (!cut.IsDone()) {
        result.error = QObject::tr("OpenCASCADE could not cut %1 by the plane.").arg(body.name);
        return result;
      }
      const TopoDS_Shape shape = cut.Shape();
      int faces = 0;
      for (TopExp_Explorer explorer(shape, TopAbs_FACE); explorer.More(); explorer.Next()) {
        ++faces;
        const TopoDS_Face &face = TopoDS::Face(explorer.Current());
        BRepAdaptor_Surface surface(face);
        if (surface.GetType() != GeomAbs_Plane)
          continue;
        const gp_Pln facePlane = surface.Plane();
        if (std::abs(std::abs(facePlane.Axis().Direction().Dot(normal)) - 1) > 1e-9 ||
            std::abs(side(facePlane.Location())) > tolerance)
          continue;
        builder.Add(caps, face);
        ++capFaces;
      }
      if (faces == 0) {
        ++result.removed;
        continue;
      }
      ++result.cut;
      kept.push_back(Body{body.name, shape});
    }
    if (kept.empty()) {
      result.error = QObject::tr("Nothing of the geometry is on the side the arrow points to. Flip the plane, or move it.");
      return result;
    }
    if (result.cut == 0 && result.removed == 0) {
      result.error = QObject::tr("The plane does not cut the geometry: all of it is on the kept side. Move the plane onto it.");
      return result;
    }
    if (!writeStepShapes(target, kept, result.error))
      return result;
    for (const Body &body : kept)
      result.bodies << body.name;
    if (!capFile.isEmpty() && capFaces > 0) {
      if (!writeStepShapes(capFile, {Body{QStringLiteral("symmetry"), caps}}, result.error))
        return result;
      result.hasCap = true;
    }
    if (location) {
      const gp_Pnt given((*location)[0], (*location)[1], (*location)[2]);
      const PlaneSplit::Point mirror = PlaneSplit::mirrored(plane, *location);
      std::vector<gp_Pnt> candidates{given, gp_Pnt(mirror[0], mirror[1], mirror[2])};
      double largest = 0;
      for (const Body &body : kept) {
        GProp_GProps properties;
        BRepGProp::VolumeProperties(body.shape, properties);
        if (properties.Mass() > largest) {
          largest = properties.Mass();
          candidates.push_back(properties.CentreOfMass());
        }
      }
      for (const gp_Pnt &candidate : candidates) {
        if (side(candidate) < tolerance)
          continue;
        for (const Body &body : kept) {
          BRepClass3d_SolidClassifier classifier(body.shape, candidate, tolerance);
          if (classifier.State() == TopAbs_IN) {
            result.hasLocation = true;
            result.location = {candidate.X(), candidate.Y(), candidate.Z()};
            break;
          }
        }
        if (result.hasLocation)
          break;
      }
    }
  } catch (const Standard_Failure &failure) {
    result.error = QObject::tr("OpenCASCADE failed on %1: %2").arg(fileName, QString::fromUtf8(failure.GetMessageString()));
  }
  return result;
}

StepBodies listStepBodies(const QString &source) {
  StepBodies result;
  try {
    std::vector<Body> found;
    if (!readStepBodies(source, found, result.error, true))
      return result;
    for (const Body &body : found) {
      GProp_GProps properties;
      BRepGProp::VolumeProperties(body.shape, properties);
      result.bodies.append({body.name, std::abs(properties.Mass())});
    }
  } catch (const Standard_Failure &failure) {
    result.error = QObject::tr("OpenCASCADE failed on %1: %2").arg(QFileInfo(source).fileName(), QString::fromUtf8(failure.GetMessageString()));
  }
  return result;
}

QString extractStepBodies(const QString &source, const QString &target, const QList<int> &indices, const QString &merged) {
  QString error;
  try {
    std::vector<Body> found;
    if (!readStepBodies(source, found, error, true))
      return error;
    std::vector<Body> chosen;
    for (const int index : indices) {
      if (index < 0 || size_t(index) >= found.size())
        return QObject::tr("%1 has no body %2.").arg(QFileInfo(source).fileName()).arg(index);
      chosen.push_back(found[size_t(index)]);
    }
    if (chosen.empty())
      return QObject::tr("Choose at least one body.");
    if (!merged.isEmpty()) {
      TopoDS_Shape fused;
      if (!fuseBodies(chosen, fused, error))
        return error;
      chosen = {Body{merged, fused}};
    }
    if (!writeStepShapes(target, chosen, error))
      return error;
  } catch (const Standard_Failure &failure) {
    return QObject::tr("OpenCASCADE failed on %1: %2").arg(QFileInfo(source).fileName(), QString::fromUtf8(failure.GetMessageString()));
  }
  return {};
}

QString extractStepBodiesApart(const QString &source, const QList<QPair<int, QPair<QString, QString>>> &targets) {
  QString error;
  try {
    std::vector<Body> found;
    if (!readStepBodies(source, found, error, true))
      return error;
    if (targets.isEmpty())
      return QObject::tr("Choose at least one body.");
    for (const auto &[index, target] : targets) {
      if (index < 0 || size_t(index) >= found.size())
        return QObject::tr("%1 has no body %2.").arg(QFileInfo(source).fileName()).arg(index);
      if (!writeStepShapes(target.first, {Body{target.second, found[size_t(index)].shape}}, error))
        return error;
    }
  } catch (const Standard_Failure &failure) {
    return QObject::tr("OpenCASCADE failed on %1: %2").arg(QFileInfo(source).fileName(), QString::fromUtf8(failure.GetMessageString()));
  }
  return {};
}

// A union's name: the part's, where they are all solids of one part (<name>.1, <name>.2, ...),
// else the first's
QString turnStep(const QString &source, const QString &target, const CadOrientation::Rotation &rotation) {
  const QString fileName = QFileInfo(source).fileName();
  QString error;
  try {
    std::vector<Body> found;
    if (!readStepBodies(source, found, error))
      return error;
    if (found.empty())
      return QObject::tr("%1 has no bodies.").arg(fileName);
    turned(found, rotation);
    writeStepShapes(target, found, error);
  } catch (const Standard_Failure &failure) {
    error = QObject::tr("OpenCASCADE failed on %1: %2").arg(fileName, QString::fromUtf8(failure.GetMessageString()));
  }
  return error;
}

static QString combinedBodyName(const std::vector<Body> &bodies) {
  static const QRegularExpression solid(QStringLiteral(R"(^(.+)\.\d+$)"));
  QString base;
  for (const Body &body : bodies) {
    const QRegularExpressionMatch match = solid.match(body.name);
    if (!match.hasMatch() || (!base.isEmpty() && match.captured(1) != base))
      return bodies.front().name;
    base = match.captured(1);
  }
  return base;
}

StepBodiesEdit editStepBodies(const QString &source, const QString &target, const QList<int> &removed, const QList<int> &combined,
                              const QString &combinedName) {
  StepBodiesEdit result;
  const QString fileName = QFileInfo(source).fileName();
  try {
    std::vector<Body> found;
    if (!readStepBodies(source, found, result.error, true))
      return result;
    const auto valid = [&](const QList<int> &indices) {
      for (const int index : indices) {
        if (index < 0 || size_t(index) >= found.size()) {
          result.error = QObject::tr("%1 has no body %2.").arg(fileName).arg(index);
          return false;
        }
      }
      return true;
    };
    if (!valid(removed) || !valid(combined))
      return result;
    if (!combined.isEmpty() && combined.size() < 2) {
      result.error = QObject::tr("Choose at least two bodies to combine.");
      return result;
    }
    // The combined body takes the place of the first of them
    const int first = combined.isEmpty() ? -1 : *std::min_element(combined.begin(), combined.end());
    std::vector<Body> kept;
    for (int index = 0; index < int(found.size()); ++index) {
      if (removed.contains(index) || (combined.contains(index) && index != first))
        continue;
      if (index != first) {
        kept.push_back(found[size_t(index)]);
        continue;
      }
      std::vector<Body> chosen;
      for (const int other : combined)
        chosen.push_back(found[size_t(other)]);
      TopoDS_Shape fused;
      if (!fuseBodies(chosen, fused, result.error))
        return result;
      result.pieces = std::max(1, solidCount(fused));
      kept.push_back(Body{combinedName.isEmpty() ? combinedBodyName(chosen) : combinedName, fused});
    }
    if (kept.empty()) {
      result.error = QObject::tr("That would leave %1 with no bodies: remove the item instead.").arg(fileName);
      return result;
    }
    if (!writeStepShapes(target, kept, result.error))
      return result;
    for (const Body &body : kept)
      result.bodies += std::max(1, solidCount(body.shape));
  } catch (const Standard_Failure &failure) {
    result.error = QObject::tr("OpenCASCADE failed on %1: %2").arg(fileName, QString::fromUtf8(failure.GetMessageString()));
  }
  return result;
}

} // namespace GeometryConverter
