#ifndef CADMODEL_H
#define CADMODEL_H

// A STEP file read by fluidx and tessellated for the view, shared by CadView (the project's
// CAD) and FluidDomainController (the part a fluid domain is extracted from). Only with
// fluidx (STORM_HAS_FLUIDX).
#ifdef STORM_HAS_FLUIDX

#include <QString>

#include <fluidx/model.hpp>
#include <fluidx/progress.hpp>

#include <vtkPolyData.h>
#include <vtkSmartPointer.h>

#include <memory>
#include <vector>

struct CadModel {
  struct Body {
    vtkSmartPointer<vtkPolyData> surface;
    vtkSmartPointer<vtkPolyData> edges;
  };
  // The file read, by path, size, and time, so an edited file is read again
  QString key;
  std::shared_ptr<fluidx::Model> model;
  // By body index
  std::vector<Body> bodies;
  // Every body's surface and edges as one each, for the view: a model of hundreds of
  // bodies drawn as two actors a body made every frame hundreds of draw calls
  vtkSmartPointer<vtkPolyData> surface;
  vtkSmartPointer<vtkPolyData> edges;
};

// The cell array of a model's surface and edges that gives each cell's body
inline constexpr const char *kCadBodyArray = "storm_body";

// The key a file is cached under
QString cadModelKey(const QString &path);
// Reads and tessellates; throws fluidx::Error, fluidx::Cancelled, or Standard_Failure.
// Call it off the GUI thread.
std::shared_ptr<CadModel> loadCadModel(const QString &path, const fluidx::Progress *progress = nullptr);
// The tessellation's deviation for a model this size, in its millimetres
double cadDisplayDeflection(const fluidx::BBox &box);

#endif // STORM_HAS_FLUIDX

#endif // CADMODEL_H
