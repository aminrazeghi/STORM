import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import QtCore
import AppConfig

Rectangle {
    id: root
    color: Style.backgroundColor

    signal finished

    function showSetup() {
        stackLayout.currentIndex = 0;
    }

    function showProjects() {
        stackLayout.currentIndex = 1;
    }

    function showSolvers() {
        stackLayout.currentIndex = 2;
    }

    StackLayout {
        id: stackLayout
        anchors.fill: parent
        currentIndex: 0

        // 1. Setup Page
        Item {
            ColumnLayout {
                anchors.centerIn: parent
                width: 500
                spacing: 20

                Label {
                    text: qsTr("Welcome! Please configure OpenFOAM.")
                    font.pixelSize: 20
                    font.bold: true
                    color: Style.textColor
                    Layout.alignment: Qt.AlignHCenter
                }

                GridLayout {
                    columns: 3
                    rowSpacing: 10
                    columnSpacing: 10
                    Layout.fillWidth: true

                    Label {
                        text: qsTr("OpenFOAM Path:")
                        color: Style.textColor
                    }
                    TextField {
                        id: openFoamPathField
                        text: ConfigManager.openFoamPath
                        Layout.fillWidth: true
                        color: Style.textColor
                        background: Rectangle {
                            color: Style.consoleBackground
                            border.color: Style.panelColor
                        }
                        onEditingFinished: ConfigManager.openFoamPath = text
                    }
                    Button {
                        text: qsTr("Browse...")
                        contentItem: Text {
                            text: parent.text
                            font: parent.font
                            color: Style.textColor
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            color: parent.down ? Style.highlightColor : Style.panelColor
                            radius: 4
                        }
                        onClicked: openFoamFolderDialog.open()
                    }

                    Label {
                        text: qsTr("ParaView Path:")
                        color: Style.textColor
                    }
                    TextField {
                        id: paraviewPathField
                        text: ConfigManager.paraviewPath
                        Layout.fillWidth: true
                        color: Style.textColor
                        background: Rectangle {
                            color: Style.consoleBackground
                            border.color: Style.panelColor
                        }
                        onEditingFinished: ConfigManager.paraviewPath = text
                    }
                    Button {
                        text: qsTr("Browse...")
                        contentItem: Text {
                            text: parent.text
                            font: parent.font
                            color: Style.textColor
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            color: parent.down ? Style.highlightColor : Style.panelColor
                            radius: 4
                        }
                        onClicked: paraviewFileDialog.open()
                    }
                }

                Button {
                    text: qsTr("Next")
                    Layout.alignment: Qt.AlignRight
                    enabled: ConfigManager.openFoamPath !== ""
                    contentItem: Text {
                        text: parent.text
                        font: parent.font
                        color: parent.enabled ? Style.textColor : "gray"
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        color: parent.down ? Style.highlightColor : Style.panelColor
                        radius: 4
                        opacity: parent.enabled ? 1.0 : 0.5
                    }
                    onClicked: showProjects()
                }
            }
        }

        // 2. Project Page
        Item {
            ColumnLayout {
                anchors.centerIn: parent
                spacing: 20

                Label {
                    text: qsTr("Get Started")
                    font.pixelSize: 24
                    font.bold: true
                    color: Style.textColor
                    Layout.alignment: Qt.AlignHCenter
                }

                RowLayout {
                    spacing: 20

                    Button {
                        text: qsTr("New Project")
                        Layout.preferredWidth: 150
                        Layout.preferredHeight: 100
                        contentItem: ColumnLayout {
                            spacing: 5
                            Text {
                                text: "+"
                                font.pixelSize: 30
                                color: Style.textColor
                                Layout.alignment: Qt.AlignHCenter
                            }
                            Text {
                                text: parent.parent.text
                                font: parent.parent.font
                                color: Style.textColor
                                Layout.alignment: Qt.AlignHCenter
                            }
                        }
                        background: Rectangle {
                            color: parent.down ? Style.highlightColor : Style.panelColor
                            radius: 8
                            border.color: Style.headerColor
                        }
                        onClicked: showSolvers()
                    }

                    Button {
                        text: qsTr("Open Project")
                        Layout.preferredWidth: 150
                        Layout.preferredHeight: 100
                        contentItem: ColumnLayout {
                            spacing: 5
                            Text {
                                text: "📂"
                                font.pixelSize: 30
                                color: Style.textColor
                                Layout.alignment: Qt.AlignHCenter
                            }
                            Text {
                                text: parent.parent.text
                                font: parent.parent.font
                                color: Style.textColor
                                Layout.alignment: Qt.AlignHCenter
                            }
                        }
                        background: Rectangle {
                            color: parent.down ? Style.highlightColor : Style.panelColor
                            radius: 8
                            border.color: Style.headerColor
                        }
						onClicked:
						{
							if(ProjectManager.isDebugBuild()) {
								console.log("debug build");
								if (ProjectManager.openProject("dummy")) {
									root.finished();
								}
							} else {
								openFoamFileDialog.open()
							}
						}
                    }
                }
            }
        }

        // 3. Solver Selection Page
        FocusScope {
            focus: stackLayout.currentIndex === 2

            Keys.onReturnPressed: {
                if (solverList.currentIndex !== -1
                        && projectPathField.text !== ""
                        && projectNameField.text.trim() !== "") {
                    var solver = solverList.model[solverList.currentIndex];
                    if (ProjectManager.newProject(projectPathField.text,
                                                  projectNameField.text.trim(),
                                                  solver)) {
                        root.finished();
                    }
                }
            }

            ColumnLayout {
                anchors.centerIn: parent
                spacing: 20
                width: 400

                Label {
                    text: qsTr("New Project")
                    font.pixelSize: 24
                    font.bold: true
                    color: Style.textColor
                    Layout.alignment: Qt.AlignHCenter
                }

                Label {
                    text: qsTr("Project Name:")
                    color: Style.textColor
                }
                TextField {
                    id: projectNameField
                    Layout.fillWidth: true
                    color: Style.textColor
                    placeholderText: qsTr("e.g. cavity_flow")
                    background: Rectangle {
                        color: Style.consoleBackground
                        border.color: Style.panelColor
                    }
                }

                Label {
                    text: qsTr("Select Solver:")
                    color: Style.textColor
                }

                ListView {
                    id: solverList
                    Layout.fillWidth: true
                    Layout.preferredHeight: 200
                    clip: true
                    model: ["simpleFoam", "pimpleFoam", "icoFoam", "interFoam", "rhoSimpleFoam"]

                    function getSolverTooltip(solverName) {
                        var tooltips = {
                            "simpleFoam": "Steady-state solver for incompressible, turbulent flows",
                            "pimpleFoam": "Transient solver for incompressible, turbulent flows using PIMPLE algorithm",
                            "icoFoam": "Transient solver for incompressible, laminar flows of Newtonian fluids",
                            "interFoam": "Solver for two incompressible, isothermal immiscible fluids using VOF method",
                            "rhoSimpleFoam": "Steady-state solver for compressible, turbulent flows"
                        };
                        return tooltips[solverName] || "";
                    }

                    delegate: ItemDelegate {
                        id: delegateItem
                        width: parent.width
                        text: modelData
                        highlighted: ListView.isCurrentItem

                        property bool isHovered: false

                        contentItem: Text {
                            text: parent.text
                            color: Style.textColor
                            font: parent.font
                            verticalAlignment: Text.AlignVCenter
                            leftPadding: 10
                        }
                        background: Rectangle {
                            color: parent.highlighted ? Style.highlightColor : "transparent"
                            opacity: parent.highlighted ? 0.3 : 1.0
                        }
                        onClicked: solverList.currentIndex = index

                        HoverHandler {
                            id: hoverHandler
                            onHoveredChanged: delegateItem.isHovered = hovered
                        }

                        ToolTip {
                            visible: delegateItem.isHovered
                            text: solverList.getSolverTooltip(modelData)
                            delay: 500
                        }
                    }

                    // background: Rectangle {
                    //     color: Style.consoleBackground
                    //     border.color: Style.panelColor
                    // }
                }

                Label {
                    text: qsTr("Project Path:")
                    color: Style.textColor
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    TextField {
                        id: projectPathField
                        Layout.fillWidth: true
                        color: Style.textColor
                        placeholderText: qsTr("Select project folder...")
                        background: Rectangle {
                            color: Style.consoleBackground
                            border.color: Style.panelColor
                        }
                    }

                    Button {
                        text: qsTr("Browse...")
                        contentItem: Text {
                            text: parent.text
                            font: parent.font
                            color: Style.textColor
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            color: parent.down ? Style.highlightColor : Style.panelColor
                            radius: 4
                        }
                        onClicked: projectFolderDialog.open()
                    }
                }

                RowLayout {
                    Layout.alignment: Qt.AlignRight
                    spacing: 10

                    Button {
                        text: qsTr("Back")
                        contentItem: Text {
                            text: parent.text
                            font: parent.font
                            color: Style.textColor
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            color: parent.down ? Style.highlightColor : Style.panelColor
                            radius: 4
                        }
                        onClicked: showProjects()
                    }

                    Button {
                        id: createProjectButton
                        text: qsTr("Create Project")
                        enabled: solverList.currentIndex !== -1
                                 && projectPathField.text !== ""
                                 && projectNameField.text.trim() !== ""
                        contentItem: Text {
                            text: parent.text
                            font: parent.font
                            color: parent.enabled ? Style.textColor : "gray"
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        background: Rectangle {
                            color: parent.down ? Style.highlightColor : Style.panelColor
                            radius: 4
                            opacity: parent.enabled ? 1.0 : 0.5
                        }
                        onClicked: {
                            var solver = solverList.model[solverList.currentIndex];
                            if (ProjectManager.newProject(projectPathField.text,
                                                          projectNameField.text.trim(),
                                                          solver)) {
                                root.finished();
                            }
                        }
                    }
                }
            }
        }
    }

    FolderDialog {
        id: projectFolderDialog
        title: qsTr("Select New Project Folder")
        currentFolder: StandardPaths.standardLocations(StandardPaths.HomeLocation)[0]
        onAccepted: {
            var path = selectedFolder.toString();
            path = path.replace(/^(file:\/{2})|(qrc:\/{2})|(http:\/{2})/, "");

            // Validate that the path is not empty and exists
            if (path === "") {
                console.warn("Invalid path: empty path selected");
                errorDialog.text = "Invalid path: Please select a valid directory.";
                errorDialog.open();
                return;
            }

            // Check if path contains invalid characters or is malformed
            if (path.includes("..") || path.trim() === "") {
                console.warn("Invalid path: malformed path");
                errorDialog.text = "Invalid path: The selected path is malformed.";
                errorDialog.open();
                return;
            }

            projectPathField.text = path;
        }
    }

    FolderDialog {
        id: openFoamFolderDialog
        title: qsTr("Select OpenFOAM Installation Directory")
        currentFolder: ConfigManager.openFoamPath ? "file://" + ConfigManager.openFoamPath : StandardPaths.standardLocations(StandardPaths.HomeLocation)[0]
        onAccepted: {
            var path = selectedFolder.toString();
            path = path.replace(/^(file:\/{2})|(qrc:\/{2})|(http:\/{2})/, "");
            ConfigManager.openFoamPath = path;
        }
    }

    FileDialog {
        id: paraviewFileDialog
        title: qsTr("Select ParaView Executable")
        currentFolder: ConfigManager.paraviewPath ? "file://" + ConfigManager.paraviewPath : StandardPaths.standardLocations(StandardPaths.HomeLocation)[0]
        nameFilters: ["Executables (*)"]
        onAccepted: {
            var path = selectedFile.toString();
            path = path.replace(/^(file:\/{2})|(qrc:\/{2})|(http:\/{2})/, "");
            ConfigManager.paraviewPath = path;
        }
    }

    FileDialog {
        id: openFoamFileDialog
        title: qsTr("Open Project")
        nameFilters: ["STORM project files (*.foam)", "All files (*)"]
        onAccepted: {
            var path = selectedFile.toString().replace(/^file:\/\//, "");
            if (ProjectManager.openProject(path)) {
                root.finished();
            }
        }
    }

    Connections {
        target: ProjectManager
        function onErrorOccurred(message) {
            errorDialog.text = message;
            errorDialog.open();
        }
    }

    Connections {
        target: ConfigManager
        function onOpenFoamPathValidationFailed(error) {
            errorDialog.text = error;
            errorDialog.open();
        }
    }

    // Error dialog for validation errors
    Dialog {
        id: errorDialog
        property alias text: errorLabel.text
        title: qsTr("Error")
        modal: true
        anchors.centerIn: parent

        contentItem: ColumnLayout {
            spacing: 10
            Label {
                id: errorLabel
                color: Style.textColor
                wrapMode: Text.WordWrap
                Layout.preferredWidth: 300
            }
            Button {
                text: qsTr("OK")
                Layout.alignment: Qt.AlignRight
                contentItem: Text {
                    text: parent.text
                    font: parent.font
                    color: Style.textColor
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    color: parent.down ? Style.highlightColor : Style.panelColor
                    radius: 4
                }
                onClicked: errorDialog.close()
            }
        }

        background: Rectangle {
            color: Style.backgroundColor
            border.color: Style.headerColor
            radius: 8
        }
    }
}
