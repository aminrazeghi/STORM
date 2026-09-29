
#include "VtkViewport.h"
#include "Logger.h"

#include <array>
#include <vtkActor.h>
#include <vtkAlgorithm.h>
#include <vtkActorCollection.h>
#include <vtkCamera.h>
#include <vtkCameraOrientationRepresentation.h>
#include <vtkCameraOrientationWidget.h>
#include <vtkConeSource.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkMath.h>
#include <vtkMinimalStandardRandomSequence.h>
#include <vtkNamedColors.h>
#include <vtkNew.h>
#include <vtkObjectFactory.h>
#include <vtkPolyData.h>
#include <vtkPolyDataMapper.h>
#include <vtkProp.h>
#include <vtkPropPicker.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkRenderer.h>
#include <vtkSTLReader.h>
#include <vtkSmartPointer.h>
#include <vtkSphereSource.h>

#include <QDebug>
#include <QFileInfo>
#include <QMap>
#include <QStringList>

namespace {

class MouseInteractorHighLightActor : public vtkInteractorStyleTrackballCamera {
public:
  static MouseInteractorHighLightActor *New();
  vtkTypeMacro(MouseInteractorHighLightActor,
               vtkInteractorStyleTrackballCamera);

  MouseInteractorHighLightActor() {
    LastPickedActor = NULL;
    LastPickedProperty = vtkProperty::New();
  }
  virtual ~MouseInteractorHighLightActor() { LastPickedProperty->Delete(); }
  virtual void OnLeftButtonDown() override {
    vtkNew<vtkNamedColors> colors;

    int *clickPos = this->GetInteractor()->GetEventPosition();

    vtkNew<vtkPropPicker> picker;
    picker->Pick(clickPos[0], clickPos[1], 0, this->GetDefaultRenderer());

    if (this->LastPickedActor) {
      this->LastPickedActor->GetProperty()->DeepCopy(this->LastPickedProperty);
    }
    this->LastPickedActor = picker->GetActor();
    if (this->LastPickedActor) {
      this->LastPickedProperty->DeepCopy(this->LastPickedActor->GetProperty());
      this->LastPickedActor->GetProperty()->SetColor(
          colors->GetColor3d("Red").GetData());
      this->LastPickedActor->GetProperty()->SetDiffuse(1.0);
      this->LastPickedActor->GetProperty()->SetSpecular(0.0);
      this->LastPickedActor->GetProperty()->EdgeVisibilityOn();
    }

    vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
  }

private:
  vtkActor *LastPickedActor;
  vtkProperty *LastPickedProperty;
};

vtkStandardNewMacro(MouseInteractorHighLightActor);

} // namespace

namespace {

struct ActorEntry {
  vtkSmartPointer<vtkActor> actor;
  bool visible = true;
};

struct MyVtkData : vtkObject {
  static MyVtkData *New();
  vtkTypeMacro(MyVtkData, vtkObject);

  vtkSmartPointer<vtkRenderer> renderer;

  bool wireframe = false;

  QMap<QString, ActorEntry> actors;
  QMap<vtkActor *, QString> actorToId;
};

vtkStandardNewMacro(MyVtkData);

} // namespace

QQuickVTKItem::vtkUserData
VtkViewport::initializeVTK(vtkRenderWindow *renderWindow) {
  auto vtk = vtkNew<MyVtkData>();

  vtkNew<vtkNamedColors> colors;

  vtkNew<vtkRenderer> renderer;
  renderWindow->AddRenderer(renderer);
  vtk->renderer = renderer;

  vtkNew<MouseInteractorHighLightActor> style;
  style->SetDefaultRenderer(renderer);
  renderWindow->GetInteractor()->SetInteractorStyle(style);

  renderer->SetBackground(colors->GetColor3d("SteelBlue").GetData());
  renderer->SetBackgroundAlpha(1.0);
  return vtk;
}

VtkViewport::VtkViewport(QQuickItem *parent) : QQuickVTKItem(parent) {
  m_cameraTimer = new QTimer(this);
  m_cameraTimer->setInterval(16);
  connect(m_cameraTimer, &QTimer::timeout, this,
          &VtkViewport::onCameraTimerTick);
}

void VtkViewport::addActor(const QString &id, vtkSmartPointer<vtkActor> actor) {
  dispatch_async([this, id, actor](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    if (vtk->actors.contains(id)) {
      vtkActor *old = vtk->actors[id].actor;
      vtk->renderer->RemoveActor(old);
      vtk->actorToId.remove(old);
    }
    actor->GetProperty()->SetRepresentation(vtk->wireframe ? VTK_WIREFRAME
                                                           : VTK_SURFACE);
    vtk->renderer->AddActor(actor);
    vtk->renderer->ResetCamera();
    vtk->actors[id] = ActorEntry{actor};
    vtk->actorToId[actor.Get()] = id;
    renderWindow->Render();
    emit actorListChanged(vtk->actors.keys());
  });
}

void VtkViewport::importStl(const QString &id, const QString &path) {
  QString filePath = path;
  if (filePath.startsWith("file://"))
    filePath = filePath.mid(7);

  if (filePath.isEmpty()) {
    Logger::error(QStringLiteral("STL import failed: empty path for '%1'").arg(id));
    return;
  }
  QFileInfo info(filePath);
  if (!info.exists() || !info.isFile()) {
    Logger::error(QStringLiteral("STL import failed: file does not exist: ") + filePath);
    return;
  }
  Logger::info(QStringLiteral("Importing STL '%1' from %2").arg(id, filePath));

  dispatch_async([this, id, filePath](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;

    if (vtk->actors.contains(id)) {
      vtkActor *old = vtk->actors[id].actor;
      vtk->renderer->RemoveActor(old);
      vtk->actorToId.remove(old);
      vtk->actors.remove(id);
    }

    vtkNew<vtkSTLReader> reader;
    reader->SetFileName(filePath.toStdString().c_str());
    reader->Update();

    vtkPolyData *polyData = reader->GetOutput();
    if (reader->GetErrorCode() != 0 || !polyData ||
        polyData->GetNumberOfPoints() == 0) {
      Logger::error(QStringLiteral("STL import failed: could not read ") + filePath);
      renderWindow->Render();
      emit actorListChanged(vtk->actors.keys());
      return;
    }

    vtkNew<vtkPolyDataMapper> mapper;
    mapper->SetInputConnection(reader->GetOutputPort());

    vtkNew<vtkActor> actor;
    actor->SetMapper(mapper);
    actor->GetProperty()->SetRepresentation(vtk->wireframe ? VTK_WIREFRAME
                                                           : VTK_SURFACE);
    vtk->renderer->AddActor(actor);
    vtk->renderer->ResetCamera();
    vtk->actors[id] = ActorEntry{vtkSmartPointer<vtkActor>(actor)};
    vtk->actorToId[actor.GetPointer()] = id;
    renderWindow->Render();

    double b[6];
    polyData->GetBounds(b);
    Logger::info(QStringLiteral("STL '%1' imported: %2 points, %3 triangles, "
                                "bounds [%4, %5] x [%6, %7] x [%8, %9]")
                     .arg(id)
                     .arg(polyData->GetNumberOfPoints())
                     .arg(polyData->GetNumberOfCells())
                     .arg(b[0]).arg(b[1]).arg(b[2]).arg(b[3]).arg(b[4]).arg(b[5]));

    emit actorListChanged(vtk->actors.keys());
  });
}

void VtkViewport::removeActor(const QString &id) {
  dispatch_async([this, id](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer || !vtk->actors.contains(id))
      return;
    vtkActor *actor = vtk->actors[id].actor;
    vtk->renderer->RemoveActor(actor);
    vtk->actorToId.remove(actor);
    vtk->actors.remove(id);
    renderWindow->Render();
    emit actorListChanged(vtk->actors.keys());
  });
}

void VtkViewport::setActorVisible(const QString &id, bool visible) {
  dispatch_async([id, visible](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->actors.contains(id))
      return;
    vtk->actors[id].visible = visible;
    vtk->actors[id].actor->SetVisibility(visible ? 1 : 0);
    renderWindow->Render();
  });
}

void VtkViewport::requestActorList() {
  dispatch_async([this](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk) return;
    emit actorListChanged(vtk->actors.keys());
  });
}

void VtkViewport::setWireframe(bool enable) {
  dispatch_async([enable](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    vtk->wireframe = enable;
    for (auto &entry : vtk->actors)
      entry.actor->GetProperty()->SetRepresentation(enable ? VTK_WIREFRAME
                                                           : VTK_SURFACE);
    renderWindow->Render();
  });
}

void VtkViewport::animateCameraTo(const double targetPos[3],
                                  const double targetFocal[3],
                                  const double targetViewUp[3],
                                  double targetScale) {
  for (int i = 0; i < 3; ++i) {
    m_targetPos[i] = targetPos[i];
    m_targetFocal[i] = targetFocal[i];
    m_targetViewUp[i] = targetViewUp[i];
  }
  m_targetScale = targetScale;
  m_currentStep = 0;

  dispatch_async([this](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    auto *camera = vtk->renderer->GetActiveCamera();
    camera->GetPosition(m_startPos);
    camera->GetFocalPoint(m_startFocal);
    camera->GetViewUp(m_startViewUp);
    m_startScale = camera->GetParallelScale();
    QMetaObject::invokeMethod(m_cameraTimer, "start", Qt::QueuedConnection);
  });
}

void VtkViewport::setStandardView(double posX, double posY, double posZ,
                                  double upX, double upY, double upZ) {
  dispatch_async([this, posX, posY, posZ, upX, upY, upZ](vtkRenderWindow *,
                                                         vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;

    double bounds[6] = {};
    vtk->renderer->ComputeVisiblePropBounds(bounds);
    auto *camera = vtk->renderer->GetActiveCamera();
    camera->GetPosition(m_startPos);
    camera->GetFocalPoint(m_startFocal);
    camera->GetViewUp(m_startViewUp);
    m_startScale = camera->GetParallelScale();

    double center[3] = {(bounds[0] + bounds[1]) * 0.5,
                        (bounds[2] + bounds[3]) * 0.5,
                        (bounds[4] + bounds[5]) * 0.5};
    double diag = vtkMath::Distance2BetweenPoints(&bounds[0], &bounds[3]);
    diag = std::sqrt(diag);
    double distance = 3.0 * diag;

    for (int i = 0; i < 3; ++i) {
      double axis[3] = {posX, posY, posZ};
      m_targetPos[i] = center[i] + axis[i] * distance;
      m_targetFocal[i] = center[i];
    }
    m_targetViewUp[0] = upX;
    m_targetViewUp[1] = upY;
    m_targetViewUp[2] = upZ;
    m_targetScale = diag * 0.6;
    m_currentStep = 0;

    QMetaObject::invokeMethod(m_cameraTimer, "start", Qt::QueuedConnection);
  });
}

void VtkViewport::setCameraView(const QString &view) {
  if (view == "front")
    setStandardView(0, 0, 1, 0, 1, 0);
  else if (view == "back")
    setStandardView(0, 0, -1, 0, 1, 0);
  else if (view == "left")
    setStandardView(-1, 0, 0, 0, 1, 0);
  else if (view == "right")
    setStandardView(1, 0, 0, 0, 1, 0);
  else if (view == "top")
    setStandardView(0, 1, 0, 0, 0, 1);
  else if (view == "bottom")
    setStandardView(0, -1, 0, 0, 0, -1);
}

void VtkViewport::onCameraTimerTick() {
  m_currentStep++;
  if (m_currentStep > m_animationSteps) {
    m_cameraTimer->stop();
    return;
  }

  double t = static_cast<double>(m_currentStep) / m_animationSteps;
  t = t * t * (3.0 - 2.0 * t);

  double pos[3], focal[3], viewUp[3];
  for (int i = 0; i < 3; ++i) {
    pos[i] = m_startPos[i] + t * (m_targetPos[i] - m_startPos[i]);
    focal[i] = m_startFocal[i] + t * (m_targetFocal[i] - m_startFocal[i]);
    viewUp[i] = m_startViewUp[i] + t * (m_targetViewUp[i] - m_startViewUp[i]);
  }
  double scale = m_startScale + t * (m_targetScale - m_startScale);

  std::array<double, 3> aPos{pos[0], pos[1], pos[2]};
  std::array<double, 3> aFocal{focal[0], focal[1], focal[2]};
  std::array<double, 3> aViewUp{viewUp[0], viewUp[1], viewUp[2]};

  dispatch_async([aPos, aFocal, aViewUp, scale](vtkRenderWindow *renderWindow,
                                                vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    auto *camera = vtk->renderer->GetActiveCamera();
    camera->SetPosition(aPos[0], aPos[1], aPos[2]);
    camera->SetFocalPoint(aFocal[0], aFocal[1], aFocal[2]);
    camera->SetViewUp(aViewUp[0], aViewUp[1], aViewUp[2]);
    camera->SetParallelScale(scale);
    vtk->renderer->ResetCameraClippingRange();
    renderWindow->Render();
  });
}
