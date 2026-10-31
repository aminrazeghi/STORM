import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import QtCore
import AppConfig
import "."

// Creates <location>/<name>/ with the project file and its OpenFOAM case.
// Solver selection is a fixed default until case configuration exists.
Dialog {
    id: root
    title: qsTr("New Project")
    modal: true
    anchors.centerIn: parent
    width: 460

    readonly property bool canCreate: nameField.text.trim() !== "" && locationField.text.trim() !== ""

    function create() {
        if (canCreate && ProjectManager.newProject(locationField.text.trim(), nameField.text.trim(), "simpleFoam"))
            close();
    }

    onOpened: {
        nameField.text = "";
        nameField.forceActiveFocus();
    }

    contentItem: GridLayout {
        columns: 3
        rowSpacing: 10
        columnSpacing: 10

        Label { text: qsTr("Name:"); color: Style.textColor }
        TextField {
            id: nameField
            Layout.fillWidth: true
            Layout.columnSpan: 2
            color: Style.textColor
            placeholderText: qsTr("e.g. cavity_flow")
            onAccepted: root.create()
            background: Rectangle { color: Style.consoleBackground; border.color: Style.panelColor }
        }

        Label { text: qsTr("Location:"); color: Style.textColor }
        TextField {
            id: locationField
            Layout.fillWidth: true
            color: Style.textColor
            text: decodeURIComponent(folderDialog.currentFolder.toString().replace(/^file:\/\//, ""))
            onAccepted: root.create()
            background: Rectangle { color: Style.consoleBackground; border.color: Style.panelColor }
        }
        Button {
            text: qsTr("Browse…")
            onClicked: folderDialog.open()
        }

        Button {
            text: qsTr("Create")
            enabled: root.canCreate
            Layout.columnSpan: 3
            Layout.alignment: Qt.AlignRight
            onClicked: root.create()
        }
    }

    background: Rectangle {
        color: Style.backgroundColor
        border.color: Style.headerColor
        radius: 8
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("Select Project Location")
        currentFolder: StandardPaths.standardLocations(StandardPaths.HomeLocation)[0]
        onAccepted: locationField.text = decodeURIComponent(selectedFolder.toString().replace(/^file:\/\//, ""))
    }
}
