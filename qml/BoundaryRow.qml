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

    readonly property string badge: {
        const preset = patch.preset || ""
        if (preset === "velocityInlet" || (patch.role === "inlet" && preset === ""))
            return "U"
        if (preset === "massFlowInlet")
            return "M"
        if (preset.indexOf("ressure") >= 0 || preset === "opening" || patch.role === "outlet" || patch.role === "opening")
            return "P"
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
            color: Style.patchColor(root.patch.role === "opening" ? "outlet" : root.patch.role) || Style.handleColor
        }
        Text {
            Layout.fillWidth: true
            text: root.patch.name || ""
            color: Style.white
            font.pixelSize: 12
            elide: Text.ElideRight
        }
        Text { text: root.patch.role || qsTr("no role"); color: Style.mutedText; font.pixelSize: 10 }
        Rectangle {
            id: badgeBox
            implicitWidth: 22
            implicitHeight: 18
            radius: 3
            color: badgeHover.hovered ? Style.accentBackground : "transparent"
            border.color: root.badge === "?" ? Style.errorColor : Style.highlightColor
            ToolTip.text: qsTr("Boundary type")
            ToolTip.visible: badgeHover.hovered
            ToolTip.delay: 500
            HoverHandler { id: badgeHover; cursorShape: Qt.PointingHandCursor }
            TapHandler {
                onTapped: {
                    root.chosen()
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
