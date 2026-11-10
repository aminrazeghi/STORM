import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// Asks what a newly imported STL's numbers mean, as an STL does not say: the unit as a
// row of buttons, and the size each would give, in metres
Dialog {
    id: root
    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(620, Overlay.overlay ? Overlay.overlay.width - 40 : 620)
    closePolicy: Popup.NoAutoClose
    padding: 0

    property string stlId: ""
    property var size: []
    // Smallest to largest, as the buttons read
    readonly property var units: {
        const order = ["mm", "cm", "m", "in", "ft"]
        return Array.from(MeshWorkflow.stlUnits()).sort(function(a, b) { return order.indexOf(a.id) - order.indexOf(b.id) })
    }
    property string unitId: "m"
    readonly property var unit: units.find(function(entry) { return entry.id === unitId }) || ({ id: "m", metres: 1 })

    function start(id, bounds) {
        stlId = id
        size = bounds ? [bounds[1] - bounds[0], bounds[3] - bounds[2], bounds[5] - bounds[4]] : []
        unitId = "m"
        open()
    }
    function length(axis) {
        return size.length === 3 ? String(Number((size[axis] * unit.metres).toPrecision(4))) : "?"
    }

    background: Rectangle { color: Style.backgroundColor; border.color: Style.handleColor; radius: 6 }

    header: ColumnLayout {
        spacing: 0
        Label {
            Layout.fillWidth: true
            Layout.margins: 14
            Layout.bottomMargin: 10
            text: qsTr("Imported Geometry Units")
            color: Style.white
            font.pixelSize: 14
            font.bold: true
            elide: Text.ElideRight
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.handleColor }
    }

    contentItem: ColumnLayout {
        spacing: 0


        GridLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.rightMargin: 18
            columns: 2
            columnSpacing: 16
            rowSpacing: 14

            Label { text: qsTr("Geometries created in"); color: Style.textColor; font.pixelSize: 12 }
            UnitButtonRow {
                Layout.fillWidth: true
                units: root.units
                current: root.unitId
                onChosen: function(id) { root.unitId = id }
            }

            Label { text: qsTr("Geometry size"); color: Style.textColor; font.pixelSize: 12 }
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Repeater {
                    model: ["X", "Y", "Z"]
                    SizeBox { required property string modelData; required property int index; Layout.fillWidth: true; axis: modelData; value: root.length(index) }
                }
            }
        }

        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.rightMargin: 18
            Layout.topMargin: 12
            visible: MeshWorkflow.busy
            wrapMode: Text.Wrap
            color: Style.warningColor
            font.pixelSize: 11
            text: qsTr("Waiting for the running job to finish.")
        }

        Item { Layout.preferredHeight: 28 }

        AppButton {
            Layout.alignment: Qt.AlignRight
            Layout.rightMargin: 14
            Layout.bottomMargin: 14
            implicitWidth: 80
            text: qsTr("OK")
            enabled: !MeshWorkflow.busy
            onClicked: {
                MeshWorkflow.setStlUnit(root.stlId, root.unit.id)
                root.close()
            }
        }
    }
}
