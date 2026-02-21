#include "ReadSTL.h"
#include "VtkViewport.h"

#include <QString>
#include <vtkActor.h>
#include <vtkNew.h>
#include <vtkPolyDataMapper.h>
#include <vtkSTLReader.h>
#include <vtkSmartPointer.h>

void ReadSTL::read(VtkViewport *viewport, const QString &filename) {
  if (!viewport || filename.isEmpty())
    return;

  QString filePath = filename;
  if (filePath.startsWith("file://")) {
    filePath = filePath.mid(7);
  }

  vtkNew<vtkSTLReader> reader;
  reader->SetFileName(filePath.toStdString().c_str());
  reader->Update();

  vtkNew<vtkPolyDataMapper> mapper;
  mapper->SetInputConnection(reader->GetOutputPort());

  vtkNew<vtkActor> actor;
  actor->SetMapper(mapper);

  viewport->addActor(actor);
}