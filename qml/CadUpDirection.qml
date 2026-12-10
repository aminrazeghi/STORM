import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import "."

// Which way is up in a CAD part: the program its STEP file came from, how STORM turned it on
// import (SolidWorks and Inventor model with y up, STORM with z), and buttons that turn it so
// another of its axes, as it is now, points up
ColumnLayout {
    id: root

    property var cadItem
    property string cadId: ""

    Layout.fillWidth: true
    spacing: 4
    Label {
        text: qsTr("Up direction")
        font.pixelSize: 11
        color: Style.textColor
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.textColor
        readonly property string made: root.cadItem && root.cadItem.madeIn ? root.cadItem.madeIn : ""
        readonly property string before: root.cadItem && root.cadItem.upBefore ? root.cadItem.upBefore : "+z"
        readonly property string axisName: (before.charAt(0) === "-" ? "−" : "") + before.charAt(1).toUpperCase()
        text: !root.cadItem ? ""
              : root.cadItem.turned
                ? (made !== "" ? qsTr("Made in %1. Turned so the file's %2 axis is Z, STORM's up.").arg(made).arg(axisName)
                               : qsTr("Turned so the file's %1 axis is Z, STORM's up.").arg(axisName))
              : made !== "" ? qsTr("Made in %1; kept as it is, Z up.").arg(made)
              : qsTr("Kept as it is, Z up.")
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.textColor
        text: qsTr("If it lies on its side, choose which of its axes is up:")
    }
    UnitButtonRow {
        Layout.fillWidth: true
        enabled: !MeshWorkflow.busy
        opacity: enabled ? 1 : 0.5
        units: [{ id: "+x", label: "X" }, { id: "-x", label: "−X" }, { id: "+y", label: "Y" },
                { id: "-y", label: "−Y" }, { id: "+z", label: "Z" }, { id: "-z", label: "−Z" }]
        current: "+z"
        onChosen: function(axis) {
            if (axis !== "+z")
                MeshWorkflow.turnCadUp(root.cadId, axis)
        }
    }
}
