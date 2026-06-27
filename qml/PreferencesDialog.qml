import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Qt.labs.platform as Platform
import AppConfig

Window {
    id: preferencesWindow
    title: qsTr("Preferences")
    width: 600
    height: 400
    minimumWidth: 400
    minimumHeight: 300
    visible: false
    flags: Qt.Dialog
    modality: Qt.ApplicationModal
    color: Style.backgroundColor

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10

        TabBar {
            id: bar
            width: parent.width
            Layout.fillWidth: true

            background: Rectangle {
                color: Style.panelColor
            }

            TabButton {
                text: qsTr("Style")
                contentItem: Text {
                    text: parent.text
                    font: parent.font
                    color: Style.textColor
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
                background: Rectangle {
                    color: parent.checked ? Style.highlightColor : Style.panelColor
                    opacity: parent.checked ? 0.3 : 1.0
                }
            }
            TabButton {
                text: qsTr("Setup OpenFOAM")
                contentItem: Text {
                    text: parent.text
                    font: parent.font
                    color: Style.textColor
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
                background: Rectangle {
                    color: parent.checked ? Style.highlightColor : Style.panelColor
                    opacity: parent.checked ? 0.3 : 1.0
                }
            }
        }

        StackLayout {
            width: parent.width
            currentIndex: bar.currentIndex
            Layout.fillWidth: true
            Layout.fillHeight: true

            // Style Tab
            Item {
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 10

                    Label {
                        text: qsTr("Theme")
                        font.bold: true
                        color: Style.textColor
                    }

                    RadioButton {
                        text: qsTr("Light Mode")
                        checked: !ConfigManager.isDarkMode
                        contentItem: Text {
                            text: parent.text
                            font: parent.font
                            color: Style.textColor
                            leftPadding: parent.indicator.width + parent.spacing
                            verticalAlignment: Text.AlignVCenter
                        }
                        onToggled: {
                            if (checked)
                                ConfigManager.isDarkMode = false;
                        }
                    }

                    RadioButton {
                        text: qsTr("Dark Mode")
                        checked: ConfigManager.isDarkMode
                        contentItem: Text {
                            text: parent.text
                            font: parent.font
                            color: Style.textColor
                            leftPadding: parent.indicator.width + parent.spacing
                            verticalAlignment: Text.AlignVCenter
                        }
                        onToggled: {
                            if (checked)
                                ConfigManager.isDarkMode = true;
                        }
                    }

                    Item {
                        Layout.fillHeight: true
                    } // Spacer
                }
            }

            // OpenFOAM Tab
            Item {
                GridLayout {
                    anchors.fill: parent
                    anchors.margins: 10
                    columns: 3
                    rowSpacing: 10
                    columnSpacing: 10

                    Label {
                        text: qsTr("Detected OpenFOAM Installations:")
                        color: Style.textColor
                    }
                    ComboBox {
                        id: openFoamDetectedCombo
                        Layout.fillWidth: true
                        model: ConfigManager.openFoamPaths
                        textRole: ""
                        enabled: ConfigManager.openFoamPaths.length > 0
                        currentIndex: {
                            // Try to match the current openFoamPath to one of the detected entries
                            var idx = ConfigManager.openFoamPaths.indexOf(ConfigManager.openFoamPath);
                            return idx >= 0 ? idx : 0;
                        }
                        onActivated: function(index) {
                            if (index >= 0 && index < ConfigManager.openFoamPaths.length) {
                                ConfigManager.openFoamPath = ConfigManager.openFoamPaths[index];
                            }
                        }
                    }
                    Item {
                        // filler to complete the row
                    }

                    Label {
                        text: qsTr("OpenFOAM Installation Path:")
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
                        text: qsTr("ParaView Executable Path:")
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

                    Item {
                        Layout.fillHeight: true
                        Layout.columnSpan: 3
                    } // Spacer
                }
            }
        }

        // Dialog Buttons
        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 10

            Button {
                text: qsTr("OK")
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
                onClicked: preferencesWindow.close()
            }
            Button {
                text: qsTr("Cancel")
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
                onClicked: preferencesWindow.close()
            }
        }
    }

    Connections {
        target: ConfigManager
        function onOpenFoamPathValidationFailed(error) {
            validationDialog.text = error;
            validationDialog.open();
        }
    }

    Dialog {
        id: validationDialog
        property alias text: validationLabel.text
        title: qsTr("Invalid OpenFOAM Path")
        modal: true
        anchors.centerIn: parent

        contentItem: ColumnLayout {
            spacing: 10
            Label {
                id: validationLabel
                color: Style.textColor
                wrapMode: Text.WordWrap
                Layout.preferredWidth: 380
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
                onClicked: validationDialog.close()
            }
        }
        background: Rectangle {
            color: Style.backgroundColor
            border.color: Style.headerColor
            radius: 8
        }
    }

    Platform.FolderDialog {
        id: openFoamFolderDialog
        title: qsTr("Select OpenFOAM Installation Directory")
        folder: ConfigManager.openFoamPath ? "file://" + ConfigManager.openFoamPath : Platform.StandardPaths.standardLocations(Platform.StandardPaths.HomeLocation)[0]
        onAccepted: {
            var path = folder.toString();
            path = path.replace(/^(file:\/{2})|(qrc:\/{2})|(http:\/{2})/, "");
            ConfigManager.openFoamPath = path;
        }
    }

    Platform.FileDialog {
        id: paraviewFileDialog
        title: qsTr("Select ParaView Executable")
        folder: ConfigManager.paraviewPath ? "file://" + ConfigManager.paraviewPath : Platform.StandardPaths.standardLocations(Platform.StandardPaths.HomeLocation)[0]
        nameFilters: ["Executables (*)"]
        onAccepted: {
            var path = file.toString();
            path = path.replace(/^(file:\/{2})|(qrc:\/{2})|(http:\/{2})/, "");
            ConfigManager.paraviewPath = path;
        }
    }
}
