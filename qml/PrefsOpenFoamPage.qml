import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import AppConfig
import "."

// Preferences' OpenFOAM page: the shipped or an installed OpenFOAM, the installations
// found, another one by its folder, and a check of the one in use
ColumnLayout {
    id: root

    required property var prefs
    Layout.fillWidth: true
    // A page with nothing shown takes no room
    visible: prefs.pageShown("openfoam")
    spacing: 0

    readonly property bool usingShipped: ConfigManager.useShippedOpenFoam && ConfigManager.shippedOpenFoamPath !== ""
    readonly property string activePath: ConfigManager.activeOpenFoamPath

    function version(path) {
        let m = path.match(/OpenFOAM-v(\d+)/i); if (m) return "v" + m[1]
        m = path.match(/OpenFOAM-(\d+)/i); if (m) return m[1]
        m = path.match(/openfoam(\d+)/i); if (m) return "v" + m[1]
        return "—"
    }
    function kind(path) {
        if (/OpenFOAM-v\d+/i.test(path)) return qsTr("OpenCFD (ESI)")
        if (/openfoam\d+/i.test(path) && !/OpenFOAM-/i.test(path)) return qsTr("OpenCFD (ESI), system package")
        if (/OpenFOAM-\d+/i.test(path)) return qsTr("OpenFOAM Foundation")
        return qsTr("Unknown")
    }
    function title(path) { return "OpenFOAM " + version(path) }
    function folder(path) { return path.replace(/\/etc\/bashrc$/, "") }
    // Uses the installation in that folder, unless it is refused (and the refusal shown)
    function useInstallation(path) {
        const before = ConfigManager.openFoamPath
        ConfigManager.openFoamPath = path
        if (ConfigManager.openFoamPath !== before || folder(before) === folder(path))
            ConfigManager.useShippedOpenFoam = false
    }

    PrefsSection {
        prefs: root.prefs
        page: "openfoam"
        title: qsTr("In use")
        chip: root.usingShipped ? ConfigManager.shippedOpenFoamVersion
                                : root.activePath !== "" ? root.version(root.activePath) : ""
        ButtonGroup { id: source }
        PrefsRadio {
            ButtonGroup.group: source
            enabled: ConfigManager.shippedOpenFoamPath !== ""
            checked: root.usingShipped
            text: qsTr("Shipped with STORM")
            detail: ConfigManager.shippedOpenFoamPath !== ""
                    ? qsTr("OpenFOAM %1 (ESI), in STORM's own folder").arg(ConfigManager.shippedOpenFoamVersion)
                    : qsTr("Not in this build: developer builds use an installed OpenFOAM")
            onToggled: ConfigManager.useShippedOpenFoam = true
        }
        PrefsRadio {
            ButtonGroup.group: source
            visible: ConfigManager.installedOpenFoamAllowed
            checked: !root.usingShipped
            text: qsTr("Installed on this computer")
            detail: ConfigManager.openFoamPath !== "" ? root.title(ConfigManager.openFoamPath) + " · " + root.folder(ConfigManager.openFoamPath)
                                                      : qsTr("None chosen yet")
            onToggled: ConfigManager.useShippedOpenFoam = false
        }
        GridLayout {
            Layout.topMargin: 4
            Layout.fillWidth: true
            columns: 2
            columnSpacing: 16
            rowSpacing: 6
            Label { text: qsTr("Version"); color: Style.mutedText; font.pixelSize: 12 }
            Label { text: root.usingShipped ? ConfigManager.shippedOpenFoamVersion : root.activePath !== "" ? root.version(root.activePath) : "—"; color: Style.white; font.pixelSize: 12 }
            Label { text: qsTr("Kind"); color: Style.mutedText; font.pixelSize: 12 }
            Label { text: root.usingShipped ? qsTr("OpenCFD (ESI), shipped") : root.activePath !== "" ? root.kind(root.activePath) : "—"; color: Style.white; font.pixelSize: 12 }
            Label { text: qsTr("Folder"); color: Style.mutedText; font.pixelSize: 12 }
            Label {
                Layout.fillWidth: true
                text: root.activePath !== "" ? root.folder(root.activePath) : "—"
                color: Style.white
                font.pixelSize: 12
                elide: Text.ElideMiddle
                ToolTip.visible: folderHover.hovered && truncated
                ToolTip.text: text
                HoverHandler { id: folderHover }
            }
        }
        AppButton {
            implicitWidth: 180
            enabled: root.activePath !== ""
            text: qsTr("Check This Installation")
            onClicked: {
                const error = ConfigManager.validateOpenFoamPath(root.activePath)
                root.prefs.showMessage(error ? qsTr("Invalid OpenFOAM Installation") : qsTr("OpenFOAM Is Ready"),
                                       error || ConfigManager.describeOpenFoam(root.activePath))
            }
        }
    }

    PrefsSection {
        prefs: root.prefs
        page: "openfoam"
        title: qsTr("Installations found")
        chip: qsTr("%1 found").arg(ConfigManager.openFoamPaths.length)
        visible: ConfigManager.installedOpenFoamAllowed && root.prefs.sectionShown(page, title)
        Repeater {
            model: ConfigManager.openFoamPaths
            PrefsInstallRow {
                required property string modelData
                title: root.title(modelData)
                kind: root.kind(modelData)
                location: root.folder(modelData)
                active: !root.usingShipped && modelData === ConfigManager.openFoamPath
                onChosen: {
                    ConfigManager.openFoamPath = modelData
                    ConfigManager.useShippedOpenFoam = false
                }
            }
        }
        PrefsNote {
            text: ConfigManager.openFoamPaths.length === 0
                  ? qsTr("None in /usr/lib/openfoam or ~/OpenFOAM. Give another one's folder below.")
                  : qsTr("Found in /usr/lib/openfoam and ~/OpenFOAM, newest first. Click one to use it.")
        }
    }

    PrefsSection {
        prefs: root.prefs
        page: "openfoam"
        title: qsTr("Another installation")
        visible: ConfigManager.installedOpenFoamAllowed && root.prefs.sectionShown(page, title)
        PrefsRow {
            label: qsTr("Folder")
            help: qsTr("An installation's folder, or its etc/bashrc. OpenFOAM cannot read paths with spaces or characters outside ASCII.")
            PrefsPathField {
                path: root.folder(ConfigManager.openFoamPath)
                placeholder: "/path/to/OpenFOAM-v2606"
                onEdited: function(text) {
                    if (text.trim() !== "" && text !== root.folder(ConfigManager.openFoamPath))
                        root.useInstallation(text)
                }
                onBrowse: openFoamFolderDialog.open()
            }
        }
        PrefsNote { text: qsTr("Choosing one uses it in place of the shipped OpenFOAM; it is checked first, and refused if it cannot run STORM.") }
    }

    FolderDialog {
        id: openFoamFolderDialog
        title: qsTr("Select OpenFOAM Installation Directory")
        currentFolder: ConfigManager.openFoamPath
            ? Qt.resolvedUrl(root.folder(ConfigManager.openFoamPath))
            : StandardPaths.standardLocations(StandardPaths.HomeLocation)[0]
        onAccepted: root.useInstallation(ConfigManager.localPath(selectedFolder))
    }
}
