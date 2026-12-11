import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// One boundary in the Boundary Conditions list: its role's colour, its name, and what
// it mainly sets (U for a velocity inlet, P for a pressure patch, W for a wall)
Rectangle {
    id: root

    property var patch: ({})
    property bool selected: false
    // For the letter's menu of boundary types
    property var presets: []
    property var roles: []
    signal chosen()
    // A double click on the name renames the patch in the mesh
    signal renamed(string newName)

    readonly property string badge: {
        const preset = patch.preset || ""
        if (preset === "velocityInlet" || (patch.role === "inlet" && preset === ""))
            return "U"
        if (preset === "massFlowInlet")
            return "M"
        // Volume of fluid: a free-surface inlet or outlet, and the atmosphere above a free surface
        if (preset === "freeSurfaceInlet" || preset === "freeSurfaceOutlet")
            return "F"
        if (preset === "atmosphere")
            return "A"
        if (patch.role === "inlet")
            return "U"
        if (preset.indexOf("ressure") >= 0 || preset === "opening" || patch.role === "outlet" || patch.role === "opening")
            return "P"
        if (preset === "heatFluxWall" || preset === "heatPowerWall" || preset === "convectiveWall")
            return "H"
        // The faces between two regions of a conjugate case: coupled, by the mesh
        if (patch.role === "interface")
            return "I"
        return ({ wall: "W", empty: "E", symmetry: "S", symmetryPlane: "S", wedge: "Wg", cyclic: "C" })[patch.role] || "?"
    }

    implicitHeight: 30
    color: selected ? Style.accentBackground : hover.hovered ? Style.hoverColor : "transparent"

    HoverHandler { id: hover }
    TapHandler { onTapped: root.chosen() }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        spacing: 8
        Rectangle {
            implicitWidth: 6
            implicitHeight: 16
            radius: 1
            color: Style.patchColor(root.patch.role === "opening" ? "outlet" : root.patch.role === "interface" ? "wall" : root.patch.role) || Style.handleColor
        }
        PatchNameCell {
            Layout.fillWidth: true
            name: root.patch.name || ""
            // An interface's two sides name each other, so it keeps its name
            editable: root.patch.role !== "interface"
            onRenamed: function(newName) { root.renamed(newName) }
        }
        Text { text: root.patch.role || qsTr("no role"); color: Style.mutedText; font.pixelSize: 10 }
        Rectangle {
            id: badgeBox
            implicitWidth: 22
            implicitHeight: 18
            radius: 3
            color: badgeHover.hovered ? Style.accentBackground : "transparent"
            border.color: root.badge === "?" ? Style.errorColor : Style.highlightColor
            readonly property bool fixed: root.patch.role === "interface"
            ToolTip.text: fixed ? qsTr("Coupled to the region on its other side: its conditions follow the two regions") : qsTr("Boundary type")
            ToolTip.visible: badgeHover.hovered
            ToolTip.delay: 500
            HoverHandler { id: badgeHover; cursorShape: badgeBox.fixed ? Qt.ArrowCursor : Qt.PointingHandCursor }
            TapHandler {
                onTapped: {
                    root.chosen()
                    if (!badgeBox.fixed)
                        typeMenu.popup(badgeBox, 0, badgeBox.height)
                }
            }
            BoundaryTypeMenu { id: typeMenu; patch: root.patch; presets: root.presets; roles: root.roles }
            Text {
                anchors.centerIn: parent
                text: root.badge
                color: root.badge === "?" ? Style.errorColor : Style.highlightColor
                font.pixelSize: 10
                font.bold: true
            }
        }
    }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Style.handleColor; opacity: 0.6 }
}
