#pragma once
#include <string>

#include <TopoDS_Shape.hxx>

#include "fluidx/extract.hpp"
#include "fluidx/types.hpp"

namespace fluidx {

// job.json (same schema as the legacy fluidx tool; unknown keys are ignored).
Job jobFromJson(const std::string& text);
Job loadJob(const std::string& path);
std::string jobToJson(const Job& job);

std::string openingsToJson(const std::vector<Opening>& openings);
std::string reportToJson(const Job& job, const Result& result);

// Writes fluid.step, fluid.stl, regions/, ports/, job.json and report.json into
// job.out_dir. Returns the report JSON.
std::string writeOutputs(const Job& job, Result& result);

void writeStep(const TopoDS_Shape& shape, const std::string& path, const std::string& name = {});
void writeStl(const TopoDS_Shape& shape, const std::string& path, double deflection,
              double angle = 0.35);

}  // namespace fluidx
