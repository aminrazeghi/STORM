import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Qt.labs.platform as Platform
import AppConfig

Window {
    id: preferencesWindow
    title: qsTr("Preferences")
    width: 780
    height: 460
    minimumWidth: 600
    minimumHeight: 380
    visible: false
    flags: Qt.Dialog
    modality: Qt.ApplicationModal
    color: Style.backgroundColor

    // ── helpers ──────────────────────────────────────────────────────────────
    function extractVersion(path) {
        var m;
        m = path.match(/OpenFOAM-v(\d+)/i);  if (m) return "v" + m[1];
        m = path.match(/OpenFOAM-(\d+)/i);    if (m) return m[1];
        m = path.match(/openfoam(\d+)/i);     if (m) return m[1];
        return "—";
    }

    function extractType(path) {
        if (/OpenFOAM-v\d+/i.test(path))                        return "ESI / OpenFOAM.com";
        if (/openfoam\d+/i.test(path) && !/OpenFOAM-/i.test(path)) return "ESI (system package)";
        if (/OpenFOAM-\d+/i.test(path))                         return "OpenFOAM Foundation";
        return "Unknown";
    }

    function shortLabel(path) {
        var ver  = extractVersion(path);
        var type = extractType(path);
        return type.includes("Foundation")
            ? "OpenFOAM " + ver
            : "OpenFOAM " + ver + " (ESI)";
    }

    // Strip /etc/bashrc suffix to show the install root
    function basePath(path) {
        return path.replace(/\/etc\/bashrc$/, "");
    }

    // ── state ─────────────────────────────────────────────────────────────
    property string selectedTool: "openfoam"

    // ── root layout ───────────────────────────────────────────────────────
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        spacing: 8

        // Tab bar
        TabBar {
            id: tabBar
            Layout.fillWidth: true
            background: Rectangle { color: Style.panelColor }

            TabButton {
                text: qsTr("Style")
                contentItem: Text {
                    text: parent.text; font: parent.font; color: Style.textColor
                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    color: parent.checked ? Style.highlightColor : Style.panelColor
                    opacity: parent.checked ? 0.3 : 1.0
                }
            }
            TabButton {
                text: qsTr("Tools")
                contentItem: Text {
                    text: parent.text; font: parent.font; color: Style.textColor
                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    color: parent.checked ? Style.highlightColor : Style.panelColor
                    opacity: parent.checked ? 0.3 : 1.0
                }
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: tabBar.currentIndex

            // ── Style tab ─────────────────────────────────────────────────
            Item {
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 10

                    Label { text: qsTr("Theme"); font.bold: true; color: Style.textColor }

                    RadioButton {
                        text: qsTr("Light Mode")
                        checked: !ConfigManager.isDarkMode
                        contentItem: Text {
                            text: parent.text; font: parent.font; color: Style.textColor
                            leftPadding: parent.indicator.width + parent.spacing
                            verticalAlignment: Text.AlignVCenter
                        }
                        onToggled: { if (checked) ConfigManager.isDarkMode = false; }
                    }
                    RadioButton {
                        text: qsTr("Dark Mode")
                        checked: ConfigManager.isDarkMode
                        contentItem: Text {
                            text: parent.text; font: parent.font; color: Style.textColor
                            leftPadding: parent.indicator.width + parent.spacing
                            verticalAlignment: Text.AlignVCenter
                        }
                        onToggled: { if (checked) ConfigManager.isDarkMode = true; }
                    }

                    Item { Layout.fillHeight: true }
                }
            }

            // ── Tools tab (3-panel layout) ─────────────────────────────────
            Item {
                // outer border
                Rectangle {
                    anchors.fill: parent
                    color: "transparent"
                    border.color: Style.headerColor
                    border.width: 1
                    radius: 4
                }

                Row {
                    anchors.fill: parent

                    // ── LEFT: tool selector ──────────────────────────────
                    Rectangle {
                        width: 130
                        height: parent.height
                        color: Style.panelColor

                        Column {
                            anchors.fill: parent
                            anchors.topMargin: 4

                            // panel header
                            Rectangle {
                                width: parent.width
                                height: 28
                                color: Style.headerColor
                                Label {
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.left: parent.left; anchors.leftMargin: 10
                                    text: "Tools"; font.bold: true; font.pixelSize: 11
                                    color: Style.white
                                }
                            }

                            Repeater {
                                model: [
                                    { id: "openfoam", label: "OpenFOAM",
                                      badge: ConfigManager.openFoamPaths.length },
                                    { id: "paraview", label: "ParaView", badge: -1 },
                                ]

                                delegate: Rectangle {
                                    width: 130
                                    height: 48
                                    color: selectedTool === modelData.id
                                        ? Qt.rgba(0.51, 0.91, 0.54, 0.18)
                                        : (hoverHandler.hovered ? Qt.rgba(1,1,1,0.05) : "transparent")

                                    // left accent bar
                                    Rectangle {
                                        width: 3; height: parent.height; anchors.left: parent.left
                                        color: Style.highlightColor
                                        visible: selectedTool === modelData.id
                                    }

                                    Column {
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.left: parent.left; anchors.leftMargin: 14
                                        spacing: 2

                                        Label {
                                            text: modelData.label
                                            color: selectedTool === modelData.id
                                                ? Style.highlightColor : Style.white
                                            font.pixelSize: 12
                                            font.bold: selectedTool === modelData.id
                                        }
                                        Label {
                                            visible: modelData.badge >= 0
                                            text: modelData.badge + " detected"
                                            color: Style.textColor; font.pixelSize: 9
                                        }
                                    }

                                    HoverHandler { id: hoverHandler }
                                    TapHandler { onTapped: selectedTool = modelData.id }
                                }
                            }
                        }
                    }

                    // separator
                    Rectangle { width: 1; height: parent.height; color: Style.headerColor }

                    // ── MIDDLE: versions list ────────────────────────────
                    Rectangle {
                        width: 190
                        height: parent.height
                        color: Style.backgroundColor

                        Column {
                            anchors.fill: parent

                            Rectangle {
                                width: parent.width; height: 28
                                color: Style.headerColor
                                Label {
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.left: parent.left; anchors.leftMargin: 10
                                    text: selectedTool === "openfoam" ? "Installations" : "Version"
                                    font.bold: true; font.pixelSize: 11; color: Style.white
                                }
                            }

                            // OpenFOAM list
                            ListView {
                                visible: selectedTool === "openfoam"
                                width: parent.width
                                height: parent.parent.height - 28
                                clip: true
                                model: ConfigManager.openFoamPaths

                                // placeholder when nothing detected
                                Label {
                                    visible: ConfigManager.openFoamPaths.length === 0
                                    anchors.centerIn: parent
                                    text: qsTr("None detected")
                                    color: Style.textColor; font.pixelSize: 11
                                    wrapMode: Text.Wrap; width: parent.width - 20
                                    horizontalAlignment: Text.AlignHCenter
                                }

                                delegate: Rectangle {
                                    width: ListView.view.width
                                    height: 52
                                    property bool isActive: modelData === ConfigManager.openFoamPath
                                    color: isActive
                                        ? Qt.rgba(0.51, 0.91, 0.54, 0.15)
                                        : (itemHover.hovered ? Qt.rgba(1,1,1,0.05) : "transparent")

                                    Rectangle {
                                        width: 3; height: parent.height; anchors.left: parent.left
                                        color: Style.highlightColor; visible: isActive
                                    }

                                    Column {
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.left: parent.left; anchors.leftMargin: 12
                                        anchors.right: parent.right; anchors.rightMargin: 6
                                        spacing: 2
                                        Label {
                                            text: shortLabel(modelData)
                                            color: isActive ? Style.highlightColor : Style.white
                                            font.pixelSize: 12; font.bold: isActive
                                            elide: Text.ElideRight; width: parent.width
                                        }
                                        Label {
                                            text: extractType(modelData)
                                            color: Style.textColor; font.pixelSize: 9
                                            elide: Text.ElideRight; width: parent.width
                                        }
                                    }

                                    HoverHandler { id: itemHover }
                                    TapHandler {
                                        onTapped: ConfigManager.openFoamPath = modelData
                                    }
                                }
                            }

                            // ParaView placeholder
                            Item {
                                visible: selectedTool === "paraview"
                                width: parent.width
                                height: parent.parent.height - 28

                                Rectangle {
                                    anchors.top: parent.top; anchors.topMargin: 4
                                    width: parent.width; height: 52
                                    color: Qt.rgba(0.51, 0.91, 0.54, 0.15)

                                    Rectangle {
                                        width: 3; height: parent.height; anchors.left: parent.left
                                        color: Style.highlightColor
                                    }
                                    Label {
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.left: parent.left; anchors.leftMargin: 12
                                        text: "ParaView"
                                        color: Style.highlightColor
                                        font.pixelSize: 12; font.bold: true
                                    }
                                }
                            }
                        }
                    }

                    // separator
                    Rectangle { width: 1; height: parent.height; color: Style.headerColor }

                    // ── RIGHT: details ───────────────────────────────────
                    Item {
                        width: parent.width - 130 - 190 - 2  // fill remaining
                        height: parent.height

                        // OpenFOAM details
                        ColumnLayout {
                            visible: selectedTool === "openfoam"
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 10

                            Label {
                                text: ConfigManager.openFoamPath !== ""
                                    ? shortLabel(ConfigManager.openFoamPath)
                                    : "No installation selected"
                                font.bold: true; font.pixelSize: 14
                                color: Style.white
                            }

                            // key-value grid
                            GridLayout {
                                columns: 2
                                columnSpacing: 12; rowSpacing: 6

                                Label { text: "Version:"; color: Style.textColor; font.pixelSize: 11 }
                                Label {
                                    text: ConfigManager.openFoamPath !== ""
                                        ? extractVersion(ConfigManager.openFoamPath) : "—"
                                    color: Style.white; font.pixelSize: 11
                                }

                                Label { text: "Type:"; color: Style.textColor; font.pixelSize: 11 }
                                Label {
                                    text: ConfigManager.openFoamPath !== ""
                                        ? extractType(ConfigManager.openFoamPath) : "—"
                                    color: Style.white; font.pixelSize: 11
                                }

                                Label { text: "Path:"; color: Style.textColor; font.pixelSize: 11 }
                                Label {
                                    text: ConfigManager.openFoamPath !== ""
                                        ? basePath(ConfigManager.openFoamPath) : "—"
                                    color: Style.white; font.pixelSize: 11
                                    elide: Text.ElideMiddle
                                    Layout.fillWidth: true
                                }
                            }

                            // editable path override
                            Label { text: "Custom path:"; color: Style.textColor; font.pixelSize: 11 }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                TextField {
                                    id: foamPathField
                                    Layout.fillWidth: true
                                    text: basePath(ConfigManager.openFoamPath)
                                    color: Style.white
                                    font.pixelSize: 11
                                    placeholderText: "/path/to/OpenFOAM-12"
                                    background: Rectangle {
                                        color: Style.consoleBackground
                                        border.color: Style.panelColor; radius: 3
                                    }
                                    onEditingFinished: ConfigManager.openFoamPath = text
                                    Connections {
                                        target: ConfigManager
                                        function onOpenFoamPathChanged() {
                                            foamPathField.text = basePath(ConfigManager.openFoamPath);
                                        }
                                    }
                                }
                                Button {
                                    text: qsTr("Browse…")
                                    contentItem: Text {
                                        text: parent.text; font: parent.font; color: Style.textColor
                                        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                                    }
                                    background: Rectangle { color: parent.down ? Style.highlightColor : Style.panelColor; radius: 4 }
                                    onClicked: openFoamFolderDialog.open()
                                }
                            }

                            Item { Layout.fillHeight: true }
                        }

                        // ParaView details
                        ColumnLayout {
                            visible: selectedTool === "paraview"
                            anchors.fill: parent
                            anchors.margins: 16
                            spacing: 10

                            Label {
                                text: "ParaView"
                                font.bold: true; font.pixelSize: 14; color: Style.white
                            }

                            GridLayout {
                                columns: 2
                                columnSpacing: 12; rowSpacing: 6

                                Label { text: "Executable:"; color: Style.textColor; font.pixelSize: 11 }
                                Label {
                                    text: ConfigManager.paraviewPath !== ""
                                        ? ConfigManager.paraviewPath : "—"
                                    color: Style.white; font.pixelSize: 11
                                    elide: Text.ElideMiddle; Layout.fillWidth: true
                                }
                            }

                            Label { text: "Executable path:"; color: Style.textColor; font.pixelSize: 11 }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                TextField {
                                    id: pvPathField
                                    Layout.fillWidth: true
                                    text: ConfigManager.paraviewPath
                                    color: Style.white; font.pixelSize: 11
                                    placeholderText: "/usr/bin/paraview"
                                    background: Rectangle {
                                        color: Style.consoleBackground
                                        border.color: Style.panelColor; radius: 3
                                    }
                                    onEditingFinished: ConfigManager.paraviewPath = text
                                    Connections {
                                        target: ConfigManager
                                        function onParaviewPathChanged() {
                                            pvPathField.text = ConfigManager.paraviewPath;
                                        }
                                    }
                                }
                                Button {
                                    text: qsTr("Browse…")
                                    contentItem: Text {
                                        text: parent.text; font: parent.font; color: Style.textColor
                                        horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                                    }
                                    background: Rectangle { color: parent.down ? Style.highlightColor : Style.panelColor; radius: 4 }
                                    onClicked: paraviewFileDialog.open()
                                }
                            }

                            Item { Layout.fillHeight: true }
                        }
                    }
                }
            }
        }

        // dialog buttons
        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 10

            Button {
                text: qsTr("Close")
                contentItem: Text {
                    text: parent.text; font: parent.font; color: Style.textColor
                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle { color: parent.down ? Style.highlightColor : Style.panelColor; radius: 4 }
                onClicked: preferencesWindow.close()
            }
        }
    }

    // ── validation error dialog ───────────────────────────────────────────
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
                color: Style.textColor; wrapMode: Text.WordWrap
                Layout.preferredWidth: 380
            }
            Button {
                text: qsTr("OK")
                Layout.alignment: Qt.AlignRight
                contentItem: Text {
                    text: parent.text; font: parent.font; color: Style.textColor
                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle { color: parent.down ? Style.highlightColor : Style.panelColor; radius: 4 }
                onClicked: validationDialog.close()
            }
        }
        background: Rectangle {
            color: Style.backgroundColor; border.color: Style.headerColor; radius: 8
        }
    }

    // ── file / folder dialogs ─────────────────────────────────────────────
    Platform.FolderDialog {
        id: openFoamFolderDialog
        title: qsTr("Select OpenFOAM Installation Directory")
        folder: ConfigManager.openFoamPath
            ? "file://" + basePath(ConfigManager.openFoamPath)
            : Platform.StandardPaths.standardLocations(Platform.StandardPaths.HomeLocation)[0]
        onAccepted: {
            var path = folder.toString().replace(/^(file:\/{2})|(qrc:\/{2})|(http:\/{2})/, "");
            ConfigManager.openFoamPath = path;
        }
    }

    Platform.FileDialog {
        id: paraviewFileDialog
        title: qsTr("Select ParaView Executable")
        folder: ConfigManager.paraviewPath
            ? "file://" + ConfigManager.paraviewPath
            : Platform.StandardPaths.standardLocations(Platform.StandardPaths.HomeLocation)[0]
        nameFilters: ["Executables (*)"]
        onAccepted: {
            var path = file.toString().replace(/^(file:\/{2})|(qrc:\/{2})|(http:\/{2})/, "");
            ConfigManager.paraviewPath = path;
        }
    }
}
