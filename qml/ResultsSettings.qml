pragma Singleton
import QtQuick

// What the Postprocessing tab shows, for the session: shared by its panel, which draws it,
// and the project tree, which lists each item with its visibility
QtObject {
    // The saved time, the latest when empty
    property string time: ""
    // Whether playing through the times goes back to the first after the last
    property bool loop: false

    // The patches, coloured by a field
    property bool surfaceOn: true
    property string field: "p"
    // -1 for a vector's magnitude
    property int component: -1
    property bool autoRange: true
    property var range: [0, 1]

    // Isosurfaces of a field at values, coloured as the patches
    property bool isoOn: false
    property string isoField: "p"
    property var isoValues: []

    // A contour plane through a point, coloured by a field of its own
    property bool contourOn: false
    property var contourOrigin: null
    property var contourNormal: [0, 0, 1]
    property string contourField: "p"

    // Streamlines of U from a seed source (SeedSource: a line, sphere, cylinder, or
    // rectangle; null for a line across the mesh), coloured by a field of their own, and
    // whether the source's arrows show in the view
    property bool streamlinesOn: false
    property var seedSource: null
    property bool seedHandles: true
    property int seeds: 20
    property string streamlinesField: "U"
}
