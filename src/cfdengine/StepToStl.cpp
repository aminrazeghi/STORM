// STEP to STL with OpenCASCADE: compiled only when it is found (cmake/Occt.cmake)
#include "GeometryConverter.h"

#include <QFileInfo>

#include <BRepBndLib.hxx>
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
#include <TopoDS_Face.hxx>
#include <UnitsMethods_LengthUnit.hxx>
#include <XCAFApp_Application.hxx>
#include <XCAFDoc_DocumentTool.hxx>
#include <XCAFDoc_ShapeTool.hxx>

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

} // namespace

Result stepToStl(const QString &source, const QString &stl, const StepOptions &options) {
  Result result;
  const QString fileName = QFileInfo(source).fileName();
  try {
    Handle(TDocStd_Document) document;
    const Handle(XCAFApp_Application) application = XCAFApp_Application::GetApplication();
    application->NewDocument("MDTV-XCAF", document);
    // The application keeps every document it made until it is closed, with all its
    // shapes: about 120 kB for a small file at each import, as ASan found. Closed on
    // every way out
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
      result.error = QObject::tr("%1 could not be read as a STEP file.").arg(fileName);
      return result;
    }
    if (!reader.Transfer(document)) {
      result.error = QObject::tr("%1 was read, but none of its shapes could be translated.").arg(fileName);
      return result;
    }
    const std::vector<Body> found = bodies(XCAFDoc_DocumentTool::ShapeTool(document->Main()));

    Bnd_Box box;
    for (const Body &body : found)
      BRepBndLib::Add(body.shape, box);
    if (box.IsVoid()) {
      result.error = QObject::tr("%1 has no shapes with surfaces.").arg(fileName);
      return result;
    }
    const double diagonal = std::sqrt(box.SquareExtent());
    const double linear = options.linearDeflection > 0 ? options.linearDeflection : options.relativeDeflection * diagonal;

    QStringList taken;
    QStringList none;
    const QString fallback = partName(QFileInfo(source).completeBaseName(), none);
    std::vector<std::vector<std::array<std::array<double, 3>, 3>>> parts;
    int unmeshed = 0;
    for (const Body &body : found) {
      BRepMesh_IncrementalMesh mesher(body.shape, linear, false, options.angularDeflection, true);
      std::vector<std::array<std::array<double, 3>, 3>> triangles;
      for (TopExp_Explorer faces(body.shape, TopAbs_FACE); faces.More(); faces.Next()) {
        const TopoDS_Face &face = TopoDS::Face(faces.Current());
        TopLoc_Location location;
        const Handle(Poly_Triangulation) mesh = BRep_Tool::Triangulation(face, location);
        if (mesh.IsNull()) {
          ++unmeshed;
          continue;
        }
        const gp_Trsf placement = location.Transformation();
        // A reversed face's triangles turn the other way
        const bool reversed = face.Orientation() == TopAbs_REVERSED;
        for (int i = 1; i <= mesh->NbTriangles(); ++i) {
          int a, b, c;
          mesh->Triangle(i).Get(a, b, c);
          if (reversed)
            std::swap(b, c);
          std::array<std::array<double, 3>, 3> triangle;
          const int corners[3] = {a, b, c};
          for (int k = 0; k < 3; ++k) {
            const gp_Pnt p = mesh->Node(corners[k]).Transformed(placement);
            triangle[size_t(k)] = {p.X(), p.Y(), p.Z()};
          }
          triangles.push_back(triangle);
        }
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
