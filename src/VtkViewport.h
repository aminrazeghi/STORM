#ifndef VTKVIEWPORT_H
#define VTKVIEWPORT_H

#include "../third-party/QQuickVtkItem.h"

class VtkViewport : public QQuickVtkItem {
  Q_OBJECT
public:
  vtkUserData initializeVTK(vtkRenderWindow *renderWindow) override;

  Q_INVOKABLE void importStl(const QString &path);
  Q_INVOKABLE void setCameraView(const QString &view);
  Q_INVOKABLE void setWireframe(bool enable);
};

#endif // VTKVIEWPORT_H
