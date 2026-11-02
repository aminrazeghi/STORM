import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// Names the surfaces selected in the viewport as one patch, or renames a patch
Dialog {
    id: root
    modal: true
    anchors.centerIn: Overlay.overlay
    width: 340
    title: renaming ? qsTr("Rename %1").arg(renaming.name) : qsTr("Create Patch")

    required property var viewport
    // The patch being renamed, or null
    property var renaming: null
    readonly property string patchName: nameField.text.trim()

    function start() {
        if (viewport.selectedParts.length === 0)
            return
        renaming = null
        nameField.text = ""
        open()
    }
    function startRename(patch) {
        renaming = patch
        nameField.text = patch.name
        open()
    }
    onOpened: {
        nameField.forceActiveFocus()
        nameField.selectAll()
    }
    // What the patch will be: a name with no type in it keeps a renamed patch's
    function typeOfName() {
        const type = MeshWorkflow.stlPatchType(patchName)
        return renaming && type === "patch" ? renaming.type : type
    }
    function apply() {
        if (patchName === "")
            return
        if (renaming) {
            if (MeshWorkflow.renameStlPatch(renaming.stl, renaming.name, patchName))
                close()
        } else if (MeshWorkflow.createStlPatch(viewport.selectedStl, patchName, viewport.selectedParts)) {
            viewport.clearPartSelection()
            close()
        }
    }

    background: Rectangle { color: Style.backgroundColor; border.color: Style.headerColor; radius: 8 }

    contentItem: ColumnLayout {
        spacing: 8
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Style.textColor
            font.pixelSize: 11
            visible: !root.renaming
            text: qsTr("%n surface(s) of %1 become one part of the STL in constant/triSurface. Whatever no patch has stays in the file as one more patch.", "", root.viewport.selectedParts.length).arg(root.viewport.selectedStl)
        }
        TextField {
            id: nameField
            Layout.fillWidth: true
            color: Style.white
            placeholderText: qsTr("Name, such as inlet")
            onAccepted: root.apply()
            background: Rectangle { color: Style.consoleBackground; border.color: Style.panelColor; radius: 3 }
        }
        Label {
            Layout.fillWidth: true
            visible: root.patchName !== ""
            wrapMode: Text.Wrap
            color: Style.textColor
            font.pixelSize: 11
            text: visible ? qsTr("Type: %1").arg(root.typeOfName()) : ""
        }
        Label {
            Layout.fillWidth: true
            visible: MeshWorkflow.hasMesh
            wrapMode: Text.Wrap
            color: Style.warningColor
            font.pixelSize: 11
            text: qsTr("The mesh in the case will not follow until you generate it again.")
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 6
            Button { text: qsTr("Cancel"); onClicked: root.close() }
            Button { text: root.renaming ? qsTr("Rename") : qsTr("Create"); enabled: root.patchName !== ""; onClicked: root.apply() }
        }
    }
}
