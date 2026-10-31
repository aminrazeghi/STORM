#ifndef VTKVIEWPORT_H
#define VTKVIEWPORT_H

#include <QQuickVTKItem.h>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

#include <vtkActor.h>
#include <vtkSmartPointer.h>

class VtkViewport : public QQuickVTKItem {
  Q_OBJECT
  QML_ELEMENT

public:
  explicit VtkViewport(QQuickItem *parent = nullptr);

  vtkUserData initializeVTK(vtkRenderWindow *renderWindow) override;

  // A new import, which is reported through stlImported if the file can be read
  Q_INVOKABLE void importStl(const QString &id, const QString &path);
  // A file the project has already
  Q_INVOKABLE void showProjectStl(const QString &path);
  Q_INVOKABLE void clearActors();
  Q_INVOKABLE void setCameraView(const QString &view);
  Q_INVOKABLE void setWireframe(bool enable);

  void addActor(const QString &id, vtkSmartPointer<vtkActor> actor);
  Q_INVOKABLE void removeActor(const QString &id);
  Q_INVOKABLE void setActorVisible(const QString &id, bool visible);
  Q_INVOKABLE void requestActorList();

  // The OpenFOAM mesh is kept apart from the imported geometry
  Q_INVOKABLE void loadMesh(const QString &caseDirectory);
  Q_INVOKABLE void clearMesh();
  Q_INVOKABLE void setMeshPatchVisible(const QString &patch, bool visible);
  // Draws a block before it is meshed, replacing the mesh on display: its six
  // named boundaries and cell divisions, from {x: [...], y: [...], z: [...]}. An
  // empty map draws nothing. A loaded mesh replaces the preview.
  Q_INVOKABLE void setBlockPreview(const QVariantMap &divisions);
  // The preview is hidden until asked for, whatever setBlockPreview is given
  Q_INVOKABLE void setBlockPreviewVisible(bool visible);

signals:
  void actorListChanged(QStringList ids);
  void stlImported(QString path);
  // Every actor as {id: [xMin, xMax, yMin, yMax, zMin, zMax]}
  void actorBoundsChanged(QVariantMap bounds);
  // {cells, bounds, patches: [{name, faces}]}
  void meshLoaded(QVariantMap mesh);
  void meshUnloaded();
  void meshLoadFailed(QString message);

private slots:
  void onCameraTimerTick();

private:
  void loadStl(const QString &id, const QString &filePath, bool newImport);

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

  void setStandardView(double posX, double posY, double posZ, double upX,
                       double upY, double upZ);
  void animateCameraTo(const double targetPos[3], const double targetFocal[3],
                       const double targetViewUp[3], double targetScale);
};

#endif // VTKVIEWPORT_H
