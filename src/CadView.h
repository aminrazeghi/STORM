#ifndef CADVIEW_H
#define CADVIEW_H

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QVariantMap>

#include <memory>

class ProjectManager;
class VtkViewport;
struct CadModel;

/**
 * The project's CAD in the view, as the QML singleton CadGeometry: each STEP part and fluid
 * domain of the project (ProjectManager::cadItems), read and tessellated on a worker, as
 * the CAD layer "project". An item whose STL is up to date is left to the STL. A suppressed
 * item (not meshed, such as a part its fluid stands in for) is hidden, and faint when the
 * tree's eye shows it; the eye's choice lasts for the session, until the item is
 * suppressed or unsuppressed again.
 *
 * Reading needs fluidx (STORM_HAS_FLUIDX): without it nothing is shown, and STEP files are
 * converted to STL as they are imported.
 */
class CadView : public QObject {
  Q_OBJECT
  Q_MOC_INCLUDE("VtkViewport.h")
  Q_PROPERTY(VtkViewport *viewport READ viewport WRITE setViewport NOTIFY viewportChanged)
  // Files being read
  Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
  // {id: true} for each item hidden: by the eye, or as it is suppressed
  Q_PROPERTY(QVariantMap hidden READ hidden NOTIFY hiddenChanged)
  // {"<id>/<body index>": true} for each body its eye hides
  Q_PROPERTY(QVariantMap hiddenBodies READ hiddenBodies NOTIFY hiddenChanged)
  // Bumped when a model is read, as components() then has more to say
  Q_PROPERTY(int modelsRead READ modelsRead NOTIFY modelsReadChanged)
  // Whether STEP files are kept as CAD (this build reads them with fluidx)
  Q_PROPERTY(bool keepsCad READ keepsCad CONSTANT)

public:
  explicit CadView(QObject *parent = nullptr);
  ~CadView() override;

  void setProject(ProjectManager *project);
  VtkViewport *viewport() const { return m_viewport; }
  void setViewport(VtkViewport *viewport);
  bool loading() const { return !m_reading.isEmpty(); }
  QVariantMap hidden() const;
  bool keepsCad() const;

  Q_INVOKABLE void setItemVisible(const QString &id, bool visible);
  // A body of an item, by its index in the file: hidden, it is left out of what is drawn
  Q_INVOKABLE void setBodyVisible(const QString &id, int index, bool visible);
  QVariantMap hiddenBodies() const;
  int modelsRead() const { return m_modelsRead; }
  // An item's bodies once read, [{index, name}] in the file's order (an assembly's
  // structure flattened, its instances named apart); empty before, or for a file that
  // names none
  Q_INVOKABLE QVariantList components(const QString &id) const;
  // An item's bounds in metres, [xmin, xmax, ymin, ymax, zmin, zmax], once read; else empty
  Q_INVOKABLE QVariantList bounds(const QString &id) const;
  // Each item's colour by its id (MeshWorkflow::geometryColors); none keeps a part grey and
  // a fluid blue
  Q_INVOKABLE void setColors(const QVariantMap &colors);
  // The model of a file read already and unchanged since, or null
  std::shared_ptr<const CadModel> cached(const QString &path) const;
  // A model read elsewhere (the Fluid Domain section), kept for the view
  void store(const std::shared_ptr<const CadModel> &model);

signals:
  void viewportChanged();
  void loadingChanged();
  void hiddenChanged();
  void modelsReadChanged();

private:
  void refresh();
  void read(const QString &path);
  void pushScene(bool fit = false);

  QPointer<ProjectManager> m_project;
  QPointer<VtkViewport> m_viewport;
  // By path
  QHash<QString, std::shared_ptr<const CadModel>> m_models;
  QSet<QString> m_reading;
  QSet<QString> m_failed;
  // The eye's choice, by id; without one, an item shows unless it is suppressed
  QHash<QString, bool> m_shown;
  // Each item's suppression when last seen, so a change drops the eye's choice
  QHash<QString, bool> m_suppressed;
  QVariantMap m_colors;
  // Bodies hidden by their eyes: "<id>/<index>"
  QSet<QString> m_hiddenBodies;
  int m_modelsRead = 0;
  bool shown(const QString &id, bool suppressed) const { return m_shown.value(id, !suppressed); }
};

#endif // CADVIEW_H
