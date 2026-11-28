#include <algorithm>
#include <filesystem>
#include <fstream>

#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Builder.hxx>
#include <Interface_Static.hxx>
#include <STEPControl_Writer.hxx>
#include <StlAPI_Writer.hxx>
#include <TopoDS_Compound.hxx>

#include "fluidx/io.hpp"
#include "fluidx/progress.hpp"
#include "geom.hpp"

namespace fluidx {
namespace fs = std::filesystem;

void writeStep(const TopoDS_Shape& shape, const std::string& path, const std::string& name) {
  if (shape.IsNull()) throw Error("nothing to write to " + path);
  geom::quietOcct();
  STEPControl_Writer w;
  Interface_Static::SetCVal("write.step.schema", "AP214IS");
  Interface_Static::SetCVal("write.step.unit", "MM");
  if (!name.empty()) Interface_Static::SetCVal("write.step.product.name", name.c_str());
  if (w.Transfer(shape, STEPControl_AsIs) != IFSelect_RetDone) throw Error("STEP transfer failed: " + path);
  if (w.Write(path.c_str()) != IFSelect_RetDone) throw Error("cannot write " + path);
}

void writeStl(const TopoDS_Shape& shape, const std::string& path, double deflection, double angle) {
  if (shape.IsNull()) throw Error("nothing to write to " + path);
  BRepMesh_IncrementalMesh mesh(shape, deflection, Standard_False, angle, Standard_True);
  StlAPI_Writer w;
  w.ASCIIMode() = Standard_False;
  if (!w.Write(shape, path.c_str())) throw Error("cannot write " + path);
}

std::string writeOutputs(const Job& job, Result& r) {
  if (job.out_dir.empty()) throw Error("job has no out_dir");
  const fs::path out(job.out_dir);
  fs::create_directories(out);
  const std::string name = job.fluid_name.empty() ? "fluid" : job.fluid_name;

  auto isKept = [&](int id) { return std::find(r.kept.begin(), r.kept.end(), id) != r.kept.end(); };

  if (!r.fluid.IsNull()) {
    writeStep(r.fluid, (out / (name + ".step")).string(), name);
    if (job.settings.stl)
      writeStl(r.fluid, (out / (name + ".stl")).string(), job.settings.stl_deflection, job.settings.stl_angle);
  }
  if (job.settings.write_regions) {
    fs::remove_all(out / "regions");
    if (!r.regions.empty()) fs::create_directories(out / "regions");
    for (const auto& reg : r.regions)
      writeStep(reg.shape, (out / "regions" / ("region_" + std::to_string(reg.id) + ".step")).string());
  }
  if (job.settings.write_ports) {
    fs::remove_all(out / "ports");
    bool any = false;
    for (const auto& p : r.port_faces) {
      if (!isKept(p.region)) continue;
      if (!any) fs::create_directories(out / "ports");
      any = true;
      writeStep(p.shape, (out / "ports" / ("port_" + std::to_string(p.opening) + ".step")).string());
    }
  }
  std::ofstream(out / "job.json") << jobToJson(job) << "\n";
  const std::string report = reportToJson(job, r);
  std::ofstream(out / "report.json") << report << "\n";
  return report;
}

}  // namespace fluidx
