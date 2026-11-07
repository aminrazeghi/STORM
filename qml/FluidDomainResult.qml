import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// What the last fluid domain extraction made, or why it made nothing, and what to do next
ColumnLayout {
    id: root

    // {id, newId, removed, useLocation, result}, or null
    property var last: null
    readonly property var result: last ? last.result : ({})
    readonly property bool ok: last !== null && result.ok === true

    visible: last !== null
    spacing: 4

    SectionTitle { title: root.ok ? qsTr("Extracted") : qsTr("Not extracted") }
    Label {
        Layout.fillWidth: true
        visible: root.ok
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.successColor
        text: !root.ok ? "" : qsTr("%1 is now in the project: %2 m³, closed by %n cap(s)%3.", "", (root.result.openings || []).length)
                                  .arg(root.last.newId)
                                  .arg(Number(root.result.volume.toPrecision(4)))
                                  .arg(root.last.removed ? qsTr(", in place of %1").arg(root.last.id) : "")
    }
    Repeater {
        model: root.ok ? root.result.openings : []
        Label {
            required property var modelData
            Layout.fillWidth: true
            font.pixelSize: 11
            color: modelData.suggested ? Style.warningColor : Style.textColor
            wrapMode: Text.Wrap
            text: qsTr("• %1: %2 cap, %3 m across").arg(modelData.name).arg(modelData.cap).arg(Number(modelData.diameter.toPrecision(3)))
                  + (!modelData.suggested ? ""
                     : modelData.confidence >= 0 ? qsTr(", found, not picked (confidence %1): check it").arg(Number(modelData.confidence).toFixed(1))
                     : qsTr(", found, not picked: check it"))
        }
    }
    Repeater {
        model: root.last ? (root.result.errors || []) : []
        Label {
            required property string modelData
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.errorColor
            text: modelData
        }
    }
    Repeater {
        model: root.last ? (root.result.warnings || []) : []
        Label {
            required property string modelData
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.warningColor
            text: modelData
        }
    }
    Label {
        Layout.fillWidth: true
        visible: root.ok
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("Next: its walls are one part and each opening another. Split by Angle divides the walls where they bend sharply, and gives the openings new names too; selecting parts and Create Patch names them as patches. Then mesh it: the background mesh fits around it, %1 and cfMesh meshes its inside, as it is closed.")
              .arg(root.last && root.last.useLocation && root.result.location
                   ? qsTr("snappyHexMesh's location in mesh is inside it,")
                   : qsTr("snappyHexMesh needs its location in mesh inside it,"))
    }
}
