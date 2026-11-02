import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// Asks what a newly imported STL's numbers mean, as an STL does not say
Dialog {
    id: root
    modal: true
    anchors.centerIn: Overlay.overlay
    width: 340
    closePolicy: Popup.NoAutoClose

    property string stlId: ""
    property var size: []
    readonly property var units: MeshWorkflow.stlUnits()
    readonly property var unit: units[unitBox.currentIndex]

    function start(id, bounds) {
        stlId = id
        size = bounds ? [bounds[1] - bounds[0], bounds[3] - bounds[2], bounds[5] - bounds[4]] : []
        title = qsTr("Units of %1").arg(id)
        unitBox.currentIndex = 0
        open()
    }
    function sizeText(factor) {
        return size.map(function(length) { return Number((length * factor).toPrecision(4)) }).join(" × ")
    }

    background: Rectangle { color: Style.backgroundColor; border.color: Style.headerColor; radius: 8 }

    contentItem: ColumnLayout {
        spacing: 8

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Style.textColor
            font.pixelSize: 11
            text: qsTr("An STL file holds numbers with no unit. Choose the one it was saved in, and it is converted to metres, which OpenFOAM uses.")
        }
        ComboBox {
            id: unitBox
            Layout.fillWidth: true
            textRole: "label"
            model: root.units
        }
        Label {
            Layout.fillWidth: true
            visible: root.size.length === 3
            wrapMode: Text.Wrap
            color: Style.textColor
            font.pixelSize: 11
            text: qsTr("Size in the file: %1\nSize in the project: %2 m").arg(root.sizeText(1)).arg(root.sizeText(root.unit.metres))
        }
        Label {
            Layout.fillWidth: true
            visible: MeshWorkflow.busy
            wrapMode: Text.Wrap
            color: Style.warningColor
            font.pixelSize: 11
            text: qsTr("Waiting for the running job to finish.")
        }
        Button {
            Layout.alignment: Qt.AlignRight
            text: qsTr("OK")
            enabled: !MeshWorkflow.busy
            onClicked: {
                MeshWorkflow.setStlUnit(root.stlId, root.unit.id)
                root.close()
            }
        }
    }
}
