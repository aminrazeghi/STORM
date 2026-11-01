import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// What is selected in the viewport for the next patch
ColumnLayout {
    id: root
    spacing: 2

    property var viewport: null
    signal createRequested()

    readonly property int selectedCount: viewport ? viewport.selectedParts.length : 0

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 28
        color: Style.panelColor
        Text {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.leftMargin: 12
            text: qsTr("Patches")
            font.pixelSize: 11
            font.bold: true
            color: Style.textColor
        }
    }

    Label {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: root.selectedCount > 0
              ? qsTr("%n surface(s) of %1 selected.", "", root.selectedCount).arg(root.viewport.selectedStl)
              : qsTr("Click a surface in the view. Ctrl+click adds more.")
    }

    Button {
        Layout.fillWidth: true
        Layout.leftMargin: 8
        Layout.rightMargin: 8
        implicitHeight: 30
        font.pixelSize: 11
        text: qsTr("Create Patch… (Ctrl+P)")
        enabled: root.selectedCount > 0 && !MeshWorkflow.busy
        onClicked: root.createRequested()
    }

    Item { implicitHeight: 4 }
}
