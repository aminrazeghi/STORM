
#include "VtkViewport.h"

#include <array>
#include <vtkActor.h>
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
#include <vtkPolyDataMapper.h>
#include <vtkProp.h>
#include <vtkPropPicker.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkRenderer.h>
#include <vtkSTLReader.h>
#include <vtkSphereSource.h>

#include <QDebug>
#include <QFileInfo>

namespace {
// Handle mouse events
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

    // Pick from this location.
    vtkNew<vtkPropPicker> picker;
    picker->Pick(clickPos[0], clickPos[1], 0, this->GetDefaultRenderer());

    // If we picked something before, reset its property
    if (this->LastPickedActor) {
      this->LastPickedActor->GetProperty()->DeepCopy(this->LastPickedProperty);
    }
    this->LastPickedActor = picker->GetActor();
    if (this->LastPickedActor) {
      // Save the property of the picked actor so that we can
      // restore it next time
      this->LastPickedProperty->DeepCopy(this->LastPickedActor->GetProperty());
      // Highlight the picked actor by changing its properties
      this->LastPickedActor->GetProperty()->SetColor(
          colors->GetColor3d("Red").GetData());
      this->LastPickedActor->GetProperty()->SetDiffuse(1.0);
      this->LastPickedActor->GetProperty()->SetSpecular(0.0);
      this->LastPickedActor->GetProperty()->EdgeVisibilityOn();
    }

    // Forward events
    vtkInteractorStyleTrackballCamera::OnLeftButtonDown();
  }

private:
  vtkActor *LastPickedActor;
  vtkProperty *LastPickedProperty;
};

vtkStandardNewMacro(MouseInteractorHighLightActor);
} // namespace

namespace {
struct MyVtkData : vtkObject {
  static MyVtkData *New();
  vtkTypeMacro(MyVtkData, vtkObject);

  // Place all your persistant VTK objects here
  vtkSmartPointer<vtkRenderer> renderer;
  vtkSmartPointer<vtkActor> currentActor;
};

vtkStandardNewMacro(MyVtkData);
} // namespace

QQuickVTKItem::vtkUserData
VtkViewport::initializeVTK(vtkRenderWindow *renderWindow) {
  auto vtk = vtkNew<MyVtkData>();

  vtkNew<vtkNamedColors> colors;

  // A renderer and render window
  vtkNew<vtkRenderer> renderer;
  renderWindow->AddRenderer(renderer);
  vtk->renderer = renderer;

  // Set the custom type to use for interaction.
  vtkNew<MouseInteractorHighLightActor> style;
  style->SetDefaultRenderer(renderer);
  renderWindow->GetInteractor()->SetInteractorStyle(style);

  vtkNew<vtkMinimalStandardRandomSequence> randomSequence;
  randomSequence->SetSeed(8775070);

  vtkNew<vtkConeSource> coneSource;

  renderer->SetBackground(colors->GetColor3d("SteelBlue").GetData());
  renderer->SetBackgroundAlpha(1.0);
  return vtk;
}

VtkViewport::VtkViewport(QQuickItem *parent) : QQuickVTKItem(parent) {
  // Timer lives on the GUI thread - safe to create here
  m_cameraTimer = new QTimer(this);
  m_cameraTimer->setInterval(16); // ~60 FPS
  connect(m_cameraTimer, &QTimer::timeout, this,
          &VtkViewport::onCameraTimerTick);
}

void VtkViewport::addActor(vtkSmartPointer<vtkActor> actor) {
  dispatch_async([actor](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    vtk->renderer->AddActor(actor);
    vtk->renderer->ResetCamera();
    renderWindow->Render();
  });
}

void VtkViewport::importStl(const QString &path) {
  QString filePath = path;
  if (filePath.startsWith("file://")) {
    filePath = filePath.mid(7);
  }
  qDebug() << "importStl called with path:" << filePath;
  // Guard against empty or non-existent file paths to avoid crashes
  if (filePath.isEmpty()) {
    qWarning() << "importStl called with empty file path";
    return;
  }
  QFileInfo info(filePath);
  if (!info.exists() || !info.isFile()) {
    qWarning() << "importStl: file does not exist:" << filePath;
    return;
  }

  dispatch_async(
      [filePath, wireframe = m_wireframe](vtkRenderWindow *renderWindow, vtkUserData userData) {
        qDebug() << "dispatch_async started for STL import";
        auto *vtk = MyVtkData::SafeDownCast(userData);
        if (!vtk) {
          qWarning() << "vtk data is null";
          return;
        }
        if (!vtk->renderer) {
          qWarning() << "renderer is null";
          return;
        }
        if (vtk->currentActor) {
          vtk->renderer->RemoveActor(vtk->currentActor);
        }
        vtkNew<vtkSTLReader> reader;
        reader->SetFileName(filePath.toStdString().c_str());
        reader->Update();
        vtkNew<vtkPolyDataMapper> mapper;
        mapper->SetInputConnection(reader->GetOutputPort());
        vtkNew<vtkActor> actor;
        actor->SetMapper(mapper);
        actor->GetProperty()->SetRepresentation(wireframe ? VTK_WIREFRAME
                                                           : VTK_SURFACE);
        vtk->renderer->AddActor(actor);
        vtk->currentActor = actor;
        vtk->renderer->ResetCamera();
        renderWindow->Render();
      });
}

// animateCameraTo - called from the GUI thread.
// dispatch_async blocks the GUI thread while the lambda runs, so writing back
// to member variables from within the lambda is safe.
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

  // Read start camera state from VTK thread. GUI thread is blocked during this
  // lambda, so writing to member vars is safe. Then queue the timer start.
  dispatch_async([this](vtkRenderWindow *, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    auto *camera = vtk->renderer->GetActiveCamera();
    camera->GetPosition(m_startPos);
    camera->GetFocalPoint(m_startFocal);
    camera->GetViewUp(m_startViewUp);
    m_startScale = camera->GetParallelScale();
    // Queue timer start on the GUI thread (cannot call start() from here
    // directly as QTimer is not thread-safe from the VTK render thread).
    QMetaObject::invokeMethod(m_cameraTimer, "start", Qt::QueuedConnection);
  });
}

// setStandardView - called from the GUI thread.
// Uses dispatch_async to read bounds + camera start state, computes targets,
// then queues the animation start.
void VtkViewport::setStandardView(double posX, double posY, double posZ,
                                  double upX, double upY, double upZ) {
  dispatch_async([this, posX, posY, posZ, upX, upY, upZ](vtkRenderWindow *,
                                                         vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;

    // Read bounds and start-camera state (GUI thread is blocked here)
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
    // Use full bounding-box diagonal (corners 0,1,2 to 3,4,5)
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

    // Queue timer start on GUI thread
    QMetaObject::invokeMethod(m_cameraTimer, "start", Qt::QueuedConnection);
  });
}

void VtkViewport::setCameraView(const QString &view) {
  // All branches now use setStandardView (GUI thread, no dispatch_async)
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

// GUI timer tick: interpolates camera state and pushes it to the VTK thread.
void VtkViewport::onCameraTimerTick() {
  m_currentStep++;
  if (m_currentStep > m_animationSteps) {
    m_cameraTimer->stop();
    return;
  }

  double t = static_cast<double>(m_currentStep) / m_animationSteps;
  // Ease in-out: smooth step
  t = t * t * (3.0 - 2.0 * t);

  // Interpolated values (captured by value into the lambda)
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

void VtkViewport::setWireframe(bool enable) {
  m_wireframe = enable;
  dispatch_async([enable](vtkRenderWindow *renderWindow, vtkUserData userData) {
    auto *vtk = MyVtkData::SafeDownCast(userData);
    if (!vtk || !vtk->renderer)
      return;
    vtkActorCollection *actors = vtk->renderer->GetActors();
    actors->InitTraversal();
    while (vtkActor *actor = actors->GetNextActor()) {
      actor->GetProperty()->SetRepresentation(enable ? VTK_WIREFRAME
                                                     : VTK_SURFACE);
    }
    renderWindow->Render();
  });
}
