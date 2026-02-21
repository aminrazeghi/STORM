#ifndef VTKVIEWPORT_H
#define VTKVIEWPORT_H

#include "../third-party/QQuickVtkItem.h"
#include <QTimer>

class vtkRenderer;
class vtkActor;

class VtkViewport : public QQuickVtkItem {
  Q_OBJECT
public:
  explicit VtkViewport(QQuickItem *parent = nullptr);

  vtkUserData initializeVTK(vtkRenderWindow *renderWindow) override;

  Q_INVOKABLE void importStl(const QString &path);
  Q_INVOKABLE void setCameraView(const QString &view);
  Q_INVOKABLE void setWireframe(bool enable);

  void addActor(vtkSmartPointer<vtkActor> actor);

private slots:
  void onCameraTimerTick();

private:
  vtkRenderer *m_renderer = nullptr;
  QTimer *m_cameraTimer = nullptr;
  int m_animationSteps = 30;
  int m_currentStep = 0;

  double m_startPos[3] = {};
  double m_targetPos[3] = {};
  double m_startFocal[3] = {};
  double m_targetFocal[3] = {};
  double m_startViewUp[3] = {};
  double m_targetViewUp[3] = {};
  double m_startScale = 1.0;
  double m_targetScale = 1.0;

  // Called on the GUI thread; computes scene bounds then fires animateCameraTo
  void setStandardView(double posX, double posY, double posZ, double upX,
                       double upY, double upZ);

  // Captures start state from VTK thread, then kicks off the GUI-side timer
  void animateCameraTo(const double targetPos[3], const double targetFocal[3],
                       const double targetViewUp[3], double targetScale);
};

#endif // VTKVIEWPORT_H
