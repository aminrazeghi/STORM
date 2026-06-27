#ifndef VTKVIEWPORT_H
#define VTKVIEWPORT_H

#include <QQuickVTKItem.h>
#include <QTimer>

#include <vtkActor.h>
#include <vtkSmartPointer.h>

class VtkViewport : public QQuickVTKItem {
  Q_OBJECT
  QML_ELEMENT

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
  QTimer *m_cameraTimer = nullptr;
  bool m_wireframe = false;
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

  void setStandardView(double posX, double posY, double posZ, double upX,
                       double upY, double upZ);
  void animateCameraTo(const double targetPos[3], const double targetFocal[3],
                       const double targetViewUp[3], double targetScale);
};

#endif // VTKVIEWPORT_H
