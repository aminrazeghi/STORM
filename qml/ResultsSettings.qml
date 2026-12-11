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
    // Volume of fluid: each phase's interface (its fraction's 0.5) in the phase's colour
    property bool interfacesOn: false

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

    // How colours and legends look (VtkViewport.setResultsStyle): the colour of what is
    // coloured by Solid (":solid" for a field), the colour map with its bands, and where the
    // legends go; rainbow bands on a vertical legend at the left, as Fluent and CFX draw them
    property string solidColour: "#c8ccd6"
    property string colourMap: "rainbow"
    property int levels: 16
    property bool smoothColours: false
    property string legendOrientation: "vertical"
    property string legendLocation: "left"
    property string legendFormat: "scientific"
    // A phase fraction in its phases' colours, from the other phase's at 0 to its own at 1,
    // rather than the colour map
    property bool phaseColours: true
    // The cells' edges on the patches and the contour plane, to see the mesh at each time
    property bool meshEdges: false
}
