#ifndef SCENEOBJECTS_H
#define SCENEOBJECTS_H

#include <QPoint>
#include <QString>
#include <QStringList>

/**
 * What the view shows, named one way for the project tree, the view's selection, X-ray, and
 * isolation (Qt Core only, so it is tested without VTK). Each object is a key:
 *
 *   stl:<id>             an STL of the project
 *   part:<id>/<part>     a solid of that STL (a CAD part's body, once it is an STL)
 *   cad:<id>             a CAD item kept as STEP
 *   body:<id>/<index>    a body of that CAD item, by its index in the file
 *   region:<name>        a region of a split mesh
 *   patch:<name>         a patch of the mesh shown (<region>/<patch> in a split mesh)
 *
 * Containers hold their pieces: an STL its parts, a CAD item its bodies, a region its patches
 * (a patch named <region>/...). What the view draws is leaves: parts, bodies, and patches.
 */
namespace SceneObjects {

enum class Kind { None, Stl, Part, Cad, Body, Region, Patch };

struct Key {
  Kind kind = Kind::None;
  // The STL's or CAD item's id, the region, or the patch's name
  QString owner;
  // A part's name or a body's index; empty for the others
  QString piece;
  bool isValid() const { return kind != Kind::None && !owner.isEmpty(); }
};

Key parse(const QString &key);
QString stlKey(const QString &id);
QString partKey(const QString &id, const QString &part);
QString cadKey(const QString &id);
QString bodyKey(const QString &id, int index);
QString regionKey(const QString &region);
QString patchKey(const QString &patch);

// Whether container is key or holds it
bool contains(const QString &container, const QString &key);
// Whether any of keys is key or holds it
bool coveredBy(const QStringList &keys, const QString &key);
// Whether key is geometry (an STL, a CAD item, or a piece of one) rather than the mesh
bool isGeometry(const QString &key);

// How a leaf is drawn
enum class Look { Hidden, Ghost, Normal };

// X-ray and isolation, which change how things are drawn for a while and never what the
// tree's eyes say: what each eye chose is drawn again once they end
struct Inspection {
  // X-ray: some things ghosted, faint, so what is inside shows
  bool xray = false;
  double ghostOpacity = 0.12;
  // What X-ray ghosts, the selection never: "others" everything else, "geometry" STLs and
  // CAD, "mesh" the mesh's patches
  QString scope = QStringLiteral("others");
  // Whether a click can select something ghosted
  bool ghostsPickable = false;
  // Isolation: only these, and what they hold, are drawn; empty draws everything
  QStringList isolated;

  bool isolating() const { return !isolated.isEmpty(); }
  // How a leaf is drawn: hidden by its eye or isolation, ghosted by X-ray, or as usual
  Look look(const QString &leaf, bool ownVisible, const QStringList &selection) const;
  // Whether a click can select it
  bool pickable(const QString &leaf, bool ownVisible, const QStringList &selection) const;
  // Isolation of what is left once the scene changed: keys still there stay; none left ends it
  void keepIsolated(const QStringList &existing);
};

// Clicking the same spot again goes to the next object behind the one selected; the
// objects under the pointer, nearest first, are the candidates
class PickCycle {
public:
  // The object a click at position selects, of candidates under it, nearest first
  QString pick(const QPoint &position, const QStringList &candidates, int tolerance = 4);
  int index() const { return m_index; }
  int count() const { return int(m_candidates.size()); }
  void reset();

private:
  QPoint m_position{-100000, -100000};
  QStringList m_candidates;
  int m_index = -1;
};

} // namespace SceneObjects

#endif // SCENEOBJECTS_H
