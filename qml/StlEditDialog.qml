import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// Asks for what one edit of an STL needs; kind is scale, translate, rotate, or rename
Dialog {
    id: root
    modal: true
    anchors.centerIn: Overlay.overlay
    width: 340

    property string kind: ""
    property string stlId: ""
    signal renameAccepted(string id, string newId)

    readonly property bool usesVector: kind === "scale" || kind === "translate"
    readonly property bool usesAngle: kind === "rotate"
    readonly property bool valid: kind !== "rename" || nameField.text.trim() !== ""
    // Along x, y, and z, and the angle in degrees
    property var amounts: [0, 0, 0]
    property real angle: 0

    function start(editKind, id) {
        kind = editKind
        stlId = id
        title = { scale: qsTr("Scale %1"), translate: qsTr("Translate %1"), rotate: qsTr("Rotate %1"), rename: qsTr("Rename %1") }[editKind].arg(id)
        amounts = editKind === "scale" ? [1, 1, 1] : [0, 0, 0]
        angle = 0
        nameField.text = id
        open()
    }
    onOpened: {
        const first = kind === "rename" ? nameField : usesAngle ? angleField : vectorFields.itemAt(0)
        first.forceActiveFocus()
        first.selectAll()
    }
    function apply() {
        if (!valid)
            return
        const x = amounts[0], y = amounts[1], z = amounts[2]
        if (kind === "scale")
            MeshWorkflow.scaleStl(stlId, x, y, z)
        else if (kind === "translate")
            MeshWorkflow.translateStl(stlId, x, y, z)
        else if (kind === "rotate")
            MeshWorkflow.rotateStl(stlId, axisBox.currentIndex, angle, centreBox.currentIndex === 1)
        else
            renameAccepted(stlId, nameField.text.trim())
        close()
    }

    background: Rectangle { color: Style.backgroundColor; border.color: Style.headerColor; radius: 8 }

    contentItem: ColumnLayout {
        spacing: 8

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Style.textColor
            font.pixelSize: 11
            text: root.kind === "scale" ? qsTr("Factors along x, y, and z, from the origin: 0.001 turns millimetres into metres.")
                : root.kind === "translate" ? qsTr("Distance along x, y, and z.")
                : root.kind === "rotate" ? qsTr("Angle in degrees.")
                : qsTr("The project's copy of the file is renamed.")
        }
        RowLayout {
            visible: root.usesVector
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                id: vectorFields
                model: 3
                NumberField {
                    required property int index
                    Layout.fillWidth: true
                    Layout.preferredWidth: 10
                    hint: ["x", "y", "z"][index]
                    value: root.amounts[index]
                    onEdited: function(number) {
                        const next = root.amounts.slice()
                        next[index] = number
                        root.amounts = next
                    }
                    // Once the field has reported what was typed
                    onAccepted: if (problem === "") Qt.callLater(root.apply)
                }
            }
        }
        RowLayout {
            visible: root.usesAngle
            Layout.fillWidth: true
            spacing: 4
            NumberField {
                id: angleField
                Layout.fillWidth: true
                hint: qsTr("Degrees")
                value: root.angle
                onEdited: function(number) { root.angle = number }
                onAccepted: if (problem === "") Qt.callLater(root.apply)
            }
            ComboBox { id: axisBox; visible: root.kind === "rotate"; Layout.preferredWidth: 80; model: [qsTr("x axis"), qsTr("y axis"), qsTr("z axis")] }
        }
        ComboBox {
            id: centreBox
            visible: root.kind === "rotate"
            Layout.fillWidth: true
            model: [qsTr("Around the STL's centre"), qsTr("Around the origin")]
        }
        TextField {
            id: nameField
            visible: root.kind === "rename"
            Layout.fillWidth: true
            color: Style.white
            onAccepted: root.apply()
            background: Rectangle { color: Style.consoleBackground; border.color: Style.panelColor; radius: 3 }
        }
        Label {
            Layout.fillWidth: true
            visible: root.kind !== "rename" && MeshWorkflow.hasMesh
            wrapMode: Text.Wrap
            color: Style.warningColor
            font.pixelSize: 11
            text: qsTr("The mesh in the case will not follow until you generate it again.")
        }
        Label {
            Layout.fillWidth: true
            visible: root.kind !== "rename"
            wrapMode: Text.Wrap
            color: Style.textColor
            font.pixelSize: 11
            text: qsTr("This changes the project's copy and cannot be undone here. The domain is autosized again if this STL sets it.")
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 6
            Button { text: qsTr("Cancel"); onClicked: root.close() }
            Button { text: qsTr("Apply"); enabled: root.valid; onClicked: root.apply() }
        }
    }
}
