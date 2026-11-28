// STEP to STL with OpenCASCADE: compiled only when it is found (cmake/Occt.cmake)
#include "GeometryConverter.h"

#include <QFileInfo>

#include <BRepBndLib.hxx>
#include <BRepBuilderAPI_MakeVertex.hxx>
#include <BRepExtrema_DistShapeShape.hxx>
#include <BRep_Builder.hxx>
#include <BRepMesh_IncrementalMesh.hxx>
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

// Every body of the document's assemblies, placed where the assemblies put it
std::vector<Body> bodies(const Handle(XCAFDoc_ShapeTool) & tool) {
  std::vector<Body> found;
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
    const TopoDS_Shape shape = XCAFDoc_ShapeTool::GetShape(label);
    if (!shape.IsNull())
      found.push_back({name, shape.Moved(parent)});
  };
  TDF_LabelSequence roots;
  tool->GetFreeShapes(roots);
  for (const TDF_Label &root : roots)
    visit(root, TopLoc_Location());
  return found;
}

// Every body of a STEP file in metres, placed by its assemblies; false with error, or
// throws Standard_Failure
bool readStepBodies(const QString &source, std::vector<Body> &found, QString &error) {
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
  found = bodies(XCAFDoc_DocumentTool::ShapeTool(document->Main()));
  return true;
}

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
      BRepMesh_IncrementalMesh mesher(body.shape, linear, false, options.angularDeflection, true);
      for (TopExp_Explorer faces(body.shape, TopAbs_FACE); faces.More(); faces.Next()) {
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
      BRepMesh_IncrementalMesh mesher(body.shape, linear, false, options.angularDeflection, true);
      std::vector<Triangle> triangles;
      for (TopExp_Explorer faces(body.shape, TopAbs_FACE); faces.More(); faces.Next()) {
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

} // namespace GeometryConverter
