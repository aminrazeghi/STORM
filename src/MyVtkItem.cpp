
#include "MyVtkItem.h"

#include <vtkActor.h>
#include <vtkInteractorStyleTrackballCamera.h>
#include <vtkMinimalStandardRandomSequence.h>
#include <vtkNamedColors.h>
#include <vtkNew.h>
#include <vtkObjectFactory.h>
#include <vtkPolyDataMapper.h>
#include <vtkPropPicker.h>
#include <vtkProperty.h>
#include <vtkRenderWindow.h>
#include <vtkRenderWindowInteractor.h>
#include <vtkRenderer.h>
#include <vtkSphereSource.h>
#include <vtkConeSource.h>
#include <vtkSTLReader.h>
#include <vtkProp.h>
#include <vtkCamera.h>
#include <vtkCameraOrientationRepresentation.h>
#include <vtkCameraOrientationWidget.h>

#include <QFileInfo>
#include <QDebug>

namespace {
// Handle mouse events
class MouseInteractorHighLightActor : public vtkInteractorStyleTrackballCamera
{
public:
    static MouseInteractorHighLightActor* New();
    vtkTypeMacro(MouseInteractorHighLightActor,
                 vtkInteractorStyleTrackballCamera);

    MouseInteractorHighLightActor()
    {
        LastPickedActor = NULL;
        LastPickedProperty = vtkProperty::New();
    }
    virtual ~MouseInteractorHighLightActor()
    {
        LastPickedProperty->Delete();
    }
    virtual void OnLeftButtonDown() override
    {
        vtkNew<vtkNamedColors> colors;

        int* clickPos = this->GetInteractor()->GetEventPosition();

        // Pick from this location.
        vtkNew<vtkPropPicker> picker;
        picker->Pick(clickPos[0], clickPos[1], 0, this->GetDefaultRenderer());

        // If we picked something before, reset its property
        if (this->LastPickedActor)
        {
            this->LastPickedActor->GetProperty()->DeepCopy(this->LastPickedProperty);
        }
        this->LastPickedActor = picker->GetActor();
        if (this->LastPickedActor)
        {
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
    vtkActor* LastPickedActor;
    vtkProperty* LastPickedProperty;
};

vtkStandardNewMacro(MouseInteractorHighLightActor);
} // namespace

namespace {
struct MyVtkData : vtkObject
{
    static MyVtkData* New();
    vtkTypeMacro(MyVtkData, vtkObject);

    // Place all your persistant VTK objects here
    vtkSmartPointer<vtkRenderer> renderer;
    vtkSmartPointer<vtkActor> currentActor;
};

vtkStandardNewMacro(MyVtkData);
}

QQuickVtkItem::vtkUserData MyVtkItem::initializeVTK(vtkRenderWindow *renderWindow)
{
    auto vtk = vtkNew<MyVtkData>();

    vtkNew<vtkNamedColors> colors;

    // A renderer and render window
    vtkNew<vtkRenderer> renderer;
//remove    vtkNew<vtkRenderWindow> renderWindow;
    // renderWindow->SetSize(640, 480);
    renderWindow->AddRenderer(renderer);
    vtk->renderer = renderer;
    // renderWindow->SetWindowName("HighlightPickedActor");

    // An interactor
//remove    vtkNew<vtkRenderWindowInteractor> renderWindowInteractor;
//remove    renderWindowInteractor->SetRenderWindow(renderWindow);

    // Set the custom type to use for interaction.
    vtkNew<MouseInteractorHighLightActor> style;
    style->SetDefaultRenderer(renderer);

//adjust    renderWindowInteractor->SetInteractorStyle(style);
    renderWindow->GetInteractor()->SetInteractorStyle(style);

    vtkNew<vtkMinimalStandardRandomSequence> randomSequence;
    randomSequence->SetSeed(8775070);

      vtkNew<vtkConeSource> coneSource;
      // vtkNew<vtkSTLReader> reader;
      // reader->SetFileName("/home/amin/work/2-layer_spiral_die_water_tight.stl");
      // reader->Update();

      vtkNew<vtkPolyDataMapper> mapper;
      mapper->SetInputConnection(coneSource->GetOutputPort());
      // mapper->SetInputConnection(reader->GetOutputPort());;
      vtkNew<vtkActor> actor;
      actor->SetMapper(mapper);
      renderer->AddActor(actor);
      vtk->currentActor = actor;


    renderer->SetBackground(colors->GetColor3d("SteelBlue").GetData());
    return vtk;
}

void MyVtkItem::importStl(const QString &path)
{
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

    dispatch_async([filePath](vtkRenderWindow *renderWindow, vtkUserData userData) {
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
        vtk->renderer->AddActor(actor);
        vtk->currentActor = actor;
        vtk->renderer->ResetCamera();
        renderWindow->Render();
    });
}

void MyVtkItem::setCameraView(const QString &view)
{
    // Adjust camera orientation on render thread
    dispatch_async([view](vtkRenderWindow *renderWindow, vtkUserData userData) {
        auto *vtk = MyVtkData::SafeDownCast(userData);
        if (!vtk || !vtk->renderer) return;
        auto *camera = vtk->renderer->GetActiveCamera();
        if (!camera) return;
        if (view == "front") {
            camera->SetPosition(0, 0, 1);
            camera->SetViewUp(0, 1, 0);
        } else if (view == "back") {
            camera->SetPosition(0, 0, -1);
            camera->SetViewUp(0, 1, 0);
        } else if (view == "left") {
            camera->SetPosition(-1, 0, 0);
            camera->SetViewUp(0, 1, 0);
        } else if (view == "right") {
            camera->SetPosition(1, 0, 0);
            camera->SetViewUp(0, 1, 0);
        } else if (view == "top") {
            camera->SetPosition(0, 1, 0);
            camera->SetViewUp(0, 0, 1);
        } else if (view == "bottom") {
            camera->SetPosition(0, -1, 0);
            camera->SetViewUp(0, 0, -1);
        }
        vtk->renderer->ResetCamera();// fit the model
        camera->SetFocalPoint(0, 0, 0);
        vtk->renderer->ResetCameraClippingRange();
        renderWindow->Render();
    });
}

void MyVtkItem::setWireframe(bool enable)
{
    // Toggle wireframe/solid representation on render thread
    dispatch_async([enable](vtkRenderWindow *renderWindow, vtkUserData userData) {
        auto *vtk = MyVtkData::SafeDownCast(userData);
        if (!vtk || !vtk->renderer) return;
        if (vtk->currentActor) {
            vtk->currentActor->GetProperty()->SetRepresentation(enable ? VTK_WIREFRAME : VTK_SURFACE);
        }
        renderWindow->Render();
    });
}
