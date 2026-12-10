import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import AppConfig
import Updates
import FileAssociation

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

    readonly property bool usingShipped: ConfigManager.useShippedOpenFoam
    readonly property string activePath: ConfigManager.activeOpenFoamPath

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
                text: qsTr("Theme")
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
            TabButton {
                text: qsTr("Projects")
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

            // ── Theme tab ─────────────────────────────────────────────────
            Item {
                id: themeTab
                readonly property var themes: [
                    { id: "storm-dark",  label: "STORM Dark",  dark: true,  swatches: ["#1f232b","#242a33","#3988e8","#e7ebf1"] },
                    { id: "storm-light", label: "STORM Light", dark: false, swatches: ["#e9ecf1","#f6f7f9","#2f7de1","#1f2630"] },
                ]

                ScrollView {
                    anchors.fill: parent
                    anchors.margins: 12
                    clip: true

                    Column {
                    width: themeTab.width - 24
                    spacing: 16
                    Flow {
                        width: parent.width
                        spacing: 10

                        Repeater {
                            model: themeTab.themes

                            delegate: Rectangle {
                                // Any name from an older version is the dark one
                                property bool isSelected: (ConfigManager.theme === "storm-light") === (modelData.id === "storm-light")
                                width: 148; height: 86
                                color: modelData.swatches[0]
                                radius: 8
                                border.color: isSelected ? Style.highlightColor : Style.handleColor
                                border.width: isSelected ? 2 : 1

                                // checkmark
                                Rectangle {
                                    visible: isSelected
                                    anchors.top: parent.top; anchors.right: parent.right
                                    anchors.margins: 5
                                    width: 18; height: 18; radius: 9
                                    color: Style.highlightColor
                                    Text {
                                        anchors.centerIn: parent
                                        text: "✓"; color: "#ffffff"
                                        font.pixelSize: 11; font.bold: true
                                    }
                                }

                                Column {
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 8

                                    // colour swatches row
                                    Row {
                                        spacing: 5
                                        Repeater {
                                            model: modelData.swatches
                                            delegate: Rectangle {
                                                width: 20; height: 20; radius: 4
                                                color: modelData
                                                border.color: Qt.rgba(0,0,0,0.2)
                                                border.width: 1
                                            }
                                        }
                                    }

                                    // theme name + dark/light badge
                                    Row {
                                        spacing: 6
                                        Text {
                                            text: modelData.label
                                            color: modelData.dark ? "#ffffff" : "#1a1a1a"
                                            font.pixelSize: 11; font.bold: true
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Rectangle {
                                            width: badgeText.width + 8; height: 14; radius: 3
                                            anchors.verticalCenter: parent.verticalCenter
                                            color: modelData.dark
                                                ? Qt.rgba(0,0,0,0.35)
                                                : Qt.rgba(1,1,1,0.45)
                                            Text {
                                                id: badgeText
                                                anchors.centerIn: parent
                                                text: modelData.dark ? "dark" : "light"
                                                color: modelData.dark ? "#aaaaaa" : "#444444"
                                                font.pixelSize: 9
                                            }
                                        }
                                    }
                                }

                                HoverHandler { id: cardHover }
                                Rectangle {
                                    anchors.fill: parent; radius: parent.radius
                                    color: cardHover.hovered && !isSelected
                                        ? Qt.rgba(1,1,1,0.06) : "transparent"
                                }
                                TapHandler {
                                    onTapped: ConfigManager.theme = modelData.id
                                }
                            }
                        }
                    }
                    Column {
                        width: parent.width
                        spacing: 4
                        Label { text: qsTr("3D view"); color: Style.white; font.pixelSize: 12; font.bold: true }
                        AppCheckBox {
                            text: qsTr("Show the frame rate")
                            checked: ConfigManager.showFrameRate
                            onToggled: ConfigManager.showFrameRate = checked
                        }
                        Label {
                            width: parent.width
                            wrapMode: Text.Wrap
                            color: Style.mutedText
                            font.pixelSize: 11
                            text: qsTr("For debugging: frames per second, each frame's render time, and the triangles drawn, in the view's lower right corner.")
                        }
                    }
                    Column {
                        width: parent.width
                        spacing: 4
                        Label { text: qsTr("Updates"); color: Style.white; font.pixelSize: 12; font.bold: true }
                        AppCheckBox {
                            text: qsTr("Check for updates when STORM starts")
                            checked: ConfigManager.checkForUpdates
                            onToggled: ConfigManager.checkForUpdates = checked
                        }
                        Label {
                            width: parent.width
                            wrapMode: Text.Wrap
                            color: Style.mutedText
                            font.pixelSize: 11
                            text: qsTr("Asks GitHub (%1) for the latest release, without any details of you or your projects; a newer one shows as Update in the title bar. Help → Check for Updates asks at any time.").arg(Updates.repository)
                        }
                    }
                    }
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
                                      badge: ConfigManager.openFoamPaths.length + (ConfigManager.shippedOpenFoamPath !== "" ? 1 : 0) },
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
                                    text: selectedTool === "openfoam" ? "Installed" : "Version"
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
                                    text: ConfigManager.installedOpenFoamAllowed
                                        ? qsTr("None detected")
                                        : qsTr("This build only uses the shipped OpenFOAM")
                                    color: Style.textColor; font.pixelSize: 11
                                    wrapMode: Text.Wrap; width: parent.width - 20
                                    horizontalAlignment: Text.AlignHCenter
                                }

                                delegate: Rectangle {
                                    width: ListView.view.width
                                    height: 52
                                    property bool isActive: !usingShipped && modelData === ConfigManager.openFoamPath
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
                                        onTapped: {
                                            ConfigManager.openFoamPath = modelData
                                            ConfigManager.useShippedOpenFoam = false
                                        }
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

                            ColumnLayout {
                                spacing: 0
                                RadioButton {
                                    id: shippedOption
                                    enabled: ConfigManager.shippedOpenFoamPath !== ""
                                    checked: usingShipped
                                    text: ConfigManager.shippedOpenFoamPath !== ""
                                        ? qsTr("Shipped with STORM (%1)").arg(ConfigManager.shippedOpenFoamVersion)
                                        : qsTr("Shipped with STORM (not in this build)")
                                    contentItem: Text {
                                        text: shippedOption.text; font: shippedOption.font; color: Style.white
                                        opacity: shippedOption.enabled ? 1 : 0.5
                                        leftPadding: shippedOption.indicator.width + shippedOption.spacing
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onToggled: ConfigManager.useShippedOpenFoam = true
                                }
                                RadioButton {
                                    id: installedOption
                                    visible: ConfigManager.installedOpenFoamAllowed
                                    checked: !usingShipped
                                    text: qsTr("Installed on this computer")
                                    contentItem: Text {
                                        text: installedOption.text; font: installedOption.font; color: Style.white
                                        leftPadding: installedOption.indicator.width + installedOption.spacing
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    onToggled: ConfigManager.useShippedOpenFoam = false
                                }
                            }

                            Label {
                                text: usingShipped ? "OpenFOAM " + ConfigManager.shippedOpenFoamVersion + " (ESI)"
                                    : activePath !== "" ? shortLabel(activePath)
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
                                    text: usingShipped ? ConfigManager.shippedOpenFoamVersion
                                        : activePath !== "" ? extractVersion(activePath) : "—"
                                    color: Style.white; font.pixelSize: 11
                                }

                                Label { text: "Type:"; color: Style.textColor; font.pixelSize: 11 }
                                Label {
                                    text: usingShipped ? "ESI (shipped)"
                                        : activePath !== "" ? extractType(activePath) : "—"
                                    color: Style.white; font.pixelSize: 11
                                }

                                Label { text: "Path:"; color: Style.textColor; font.pixelSize: 11 }
                                Label {
                                    text: activePath !== "" ? basePath(activePath) : "—"
                                    color: Style.white; font.pixelSize: 11
                                    elide: Text.ElideMiddle
                                    Layout.fillWidth: true
                                }
                            }

                            // editable path override
                            Label {
                                visible: !usingShipped
                                text: "Custom path:"; color: Style.textColor; font.pixelSize: 11
                            }
							ColumnLayout {
								RowLayout {
									visible: !usingShipped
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
								Button {
									text: qsTr("Validate OpenFOAM Installation")
									contentItem: Text {
										text: parent.text; font: parent.font; color: Style.textColor
										horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
									}
									background: Rectangle { color: parent.down ? Style.highlightColor : Style.panelColor; radius: 4 }
									onClicked: {
										var error = ConfigManager.validateOpenFoamPath(activePath);
										validationDialog.title = error ? qsTr("Invalid OpenFOAM Path") : qsTr("Validation Successful");
										validationDialog.text = error || ConfigManager.describeOpenFoam(activePath);
										validationDialog.open();
									}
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

            // ── Projects tab ──────────────────────────────────────────────
            ColumnLayout {
                spacing: 8
                Label { text: qsTr("New projects are created in:"); color: Style.textColor; font.pixelSize: 11 }
                ProjectsFolderField { Layout.fillWidth: true }

                Label { Layout.topMargin: 14; text: qsTr("Project files"); color: Style.white; font.pixelSize: 12; font.bold: true }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: Style.textColor
                    font.pixelSize: 11
                    text: !FileAssociation.supported
                          ? qsTr("Projects are saved as .storm files. This system's file types cannot be set from STORM.")
                          : FileAssociation.registered
                            ? qsTr("Projects are saved as .storm files, which open with this STORM when double-clicked: %1").arg(FileAssociation.launcher)
                            : qsTr("Projects are saved as .storm files. Let the system open them with this STORM when they are double-clicked (for you only; no administrator rights needed).")
                }
                AppButton {
                    visible: FileAssociation.supported
                    text: FileAssociation.registered ? qsTr("Register Again") : qsTr("Open .storm Files with STORM")
                    onClicked: FileAssociation.registerFileType()
                }
                Item { Layout.fillHeight: true }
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
    FolderDialog {
        id: openFoamFolderDialog
        title: qsTr("Select OpenFOAM Installation Directory")
        currentFolder: ConfigManager.openFoamPath
            ? Qt.resolvedUrl(ConfigManager.openFoamPath)
            : StandardPaths.standardLocations(StandardPaths.HomeLocation)[0]
        onAccepted: {
            var path = ConfigManager.localPath(selectedFolder);
            ConfigManager.openFoamPath = path;
        }
    }

    FileDialog {
        id: paraviewFileDialog
        title: qsTr("Select ParaView Executable")
        currentFolder: ConfigManager.paraviewPath
            ? Qt.resolvedUrl(ConfigManager.paraviewPath)
            : StandardPaths.standardLocations(StandardPaths.HomeLocation)[0]
        nameFilters: ["Executables (*)"]
        onAccepted: {
            var path = ConfigManager.localPath(selectedFile);
            ConfigManager.paraviewPath = path;
        }
    }
}
