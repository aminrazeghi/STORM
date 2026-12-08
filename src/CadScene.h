#ifndef CADSCENE_H
#define CADSCENE_H

#include <QString>

#include <vtkPolyData.h>
#include <vtkSmartPointer.h>

#include <array>
#include <QStringList>
#include <vector>

// What a CAD layer of the view shows (VtkViewport::setCadScene): shapes tessellated on a
// worker, immutable once handed over. Points are in the CAD's millimetres, and the view
// draws them scaled to metres, as the rest of the scene is.
struct CadScene {
  struct Item {
    // Reported back when clicked: "body:3", "plug:5", "region:0", "part:valve", ...
    QString key;
    vtkSmartPointer<vtkPolyData> surface;
    // Its B-rep edges, as lines; may be null
    vtkSmartPointer<vtkPolyData> edges;
    std::array<double, 3> color{0.75, 0.76, 0.80};
    double opacity = 1;
    bool pickable = true;
    // The model's own surface, which follows the view's geometry style (solid, shaded,
    // wireframe, see-through) as an STL does; markers such as plugs and regions do not
    bool styled = false;
    // A project CAD item drawn as one shape (CadView's "cad:<id>"): its id, and its bodies'
    // own surfaces, by the index its surface's kCadBodyArray gives each triangle, for the
    // selection's outline. The bodies hidden by their eyes are left out of what is drawn.
    QString object;
    std::vector<vtkSmartPointer<vtkPolyData>> bodies;
    std::vector<bool> bodyHidden;
  };
  // An arrow drawn on top, dragged along its direction: from origin (in metres) along a
  // unit direction; role says what it changes, for its colour ("move", "length", "size", "rotate")
  struct Handle {
    std::array<double, 3> origin{};
    std::array<double, 3> direction{1, 0, 0};
    QString role;
  };

  std::vector<Item> items;
  std::vector<Handle> handles;
  // The CAD's units to the view's metres
  double scale = 0.001;
  // A new model: fit the view to it
  bool fit = false;
};

#endif // CADSCENE_H
