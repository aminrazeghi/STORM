import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// Asks for what one edit of an STL needs; kind is scale, translate, rotate, split, or rename
Dialog {
    id: root
    modal: true
    anchors.centerIn: Overlay.overlay
    width: 340

    property string kind: ""
    property string stlId: ""
    signal renameAccepted(string id, string newId)

    readonly property bool usesVector: kind === "scale" || kind === "translate"
    readonly property var entries: [xField, yField, zField]
    readonly property bool usesAngle: kind === "rotate" || kind === "split"
    readonly property bool valid: kind === "rename" ? nameField.text.trim() !== ""
                                : usesAngle ? !isNaN(parseFloat(angleField.text))
                                : !isNaN(parseFloat(xField.text)) && !isNaN(parseFloat(yField.text)) && !isNaN(parseFloat(zField.text))

    function start(editKind, id) {
        kind = editKind
        stlId = id
        title = { scale: qsTr("Scale %1"), translate: qsTr("Translate %1"), rotate: qsTr("Rotate %1"), split: qsTr("Split %1"), rename: qsTr("Rename %1") }[editKind].arg(id)
        for (const field of entries)
            field.text = editKind === "scale" ? "1" : "0"
        angleField.text = editKind === "split" ? "30" : "0"
        nameField.text = id
        open()
    }
    onOpened: {
        const first = kind === "rename" ? nameField : usesAngle ? angleField : xField
        first.forceActiveFocus()
        first.selectAll()
    }
    function apply() {
        if (!valid)
            return
        const x = parseFloat(xField.text), y = parseFloat(yField.text), z = parseFloat(zField.text)
        if (kind === "scale")
            MeshWorkflow.scaleStl(stlId, x, y, z)
        else if (kind === "translate")
            MeshWorkflow.translateStl(stlId, x, y, z)
        else if (kind === "rotate")
            MeshWorkflow.rotateStl(stlId, axisBox.currentIndex, parseFloat(angleField.text), centreBox.currentIndex === 1)
        else if (kind === "split")
            MeshWorkflow.splitStl(stlId, parseFloat(angleField.text))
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
                : root.kind === "split" ? qsTr("Divides it into parts wherever its faces meet at more than this angle, in degrees. Each part becomes a patch in snappyHexMesh.")
                : qsTr("The project's copy of the file is renamed.")
        }
        RowLayout {
            visible: root.usesVector
            Layout.fillWidth: true
            spacing: 4
            TextField { id: xField; Layout.fillWidth: true; Layout.preferredWidth: 10; color: Style.white; onAccepted: root.apply(); background: Rectangle { color: Style.consoleBackground; border.color: Style.panelColor; radius: 3 } }
            TextField { id: yField; Layout.fillWidth: true; Layout.preferredWidth: 10; color: Style.white; onAccepted: root.apply(); background: Rectangle { color: Style.consoleBackground; border.color: Style.panelColor; radius: 3 } }
            TextField { id: zField; Layout.fillWidth: true; Layout.preferredWidth: 10; color: Style.white; onAccepted: root.apply(); background: Rectangle { color: Style.consoleBackground; border.color: Style.panelColor; radius: 3 } }
        }
        RowLayout {
            visible: root.usesAngle
            Layout.fillWidth: true
            spacing: 4
            TextField { id: angleField; Layout.fillWidth: true; color: Style.white; onAccepted: root.apply(); background: Rectangle { color: Style.consoleBackground; border.color: Style.panelColor; radius: 3 } }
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
            text: root.kind === "split" ? qsTr("This changes the project's copy and cannot be undone here.")
                : qsTr("This changes the project's copy and cannot be undone here. The domain is autosized again if this STL sets it.")
        }
        Label {
            Layout.fillWidth: true
            visible: root.kind === "split" && MeshWorkflow.stlPatches.some(function(patch) { return patch.stl === root.stlId })
            wrapMode: Text.Wrap
            color: Style.warningColor
            font.pixelSize: 11
            text: qsTr("Splitting makes new parts, so this STL's patches will be removed.")
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 6
            Button { text: qsTr("Cancel"); onClicked: root.close() }
            Button { text: qsTr("Apply"); enabled: root.valid; onClicked: root.apply() }
        }
    }
}
