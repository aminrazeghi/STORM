import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import "."

// Import Mesh: the format, whether this OpenFOAM can convert it, its scale and options,
// and then the file. start() asks for the file; a mesh in the case is replaced only
// after confirming.
ColumnLayout {
    id: root

    readonly property var formats: MeshWorkflow.meshImportFormats
    readonly property var imported: MeshWorkflow.importedMesh
    readonly property bool isImported: imported.file !== undefined
    // The format chosen, for the session: the imported mesh's, else Fluent
    property string formatId: isImported ? imported.format : "fluent"
    readonly property var format: formats.find(function(entry) { return entry.id === root.formatId }) || ({})
    readonly property bool available: format.available === true
    // A dictionary copied into the case for its program (blockMeshDict), not a file converted
    readonly property bool isDictionary: format.input === "caseFile"
    property double scale: format.defaultScale !== undefined ? format.defaultScale : 1
    // Option values the user set, by key; the rest keep their defaults
    property var values: ({})
    property string pendingFile: ""

    function choose(id) {
        formatId = id
        values = {}
        scale = format.defaultScale !== undefined ? format.defaultScale : 1
    }
    function optionValue(option) {
        return values[option.key] !== undefined ? values[option.key] : option.defaultValue
    }
    function setOption(key, value) {
        const copy = Object.assign({}, values)
        copy[key] = value
        values = copy
    }
    function start() { fileDialog.open() }
    function run(path) {
        MeshWorkflow.importMesh(formatId, path, scale, JSON.stringify(values))
    }
    function importFile(path) {
        if (MeshWorkflow.hasMesh) {
            pendingFile = path
            replaceDialog.open()
        } else {
            run(path)
        }
    }

    spacing: 6

    SectionTitle { title: qsTr("Format") }
    ComboBox {
        id: formatBox
        Layout.fillWidth: true
        implicitHeight: 28
        font.pixelSize: 11
        model: root.formats
        textRole: "label"
        currentIndex: root.formats.findIndex(function(entry) { return entry.id === root.formatId })
        onActivated: function(index) { root.choose(root.formats[index].id) }
        delegate: ItemDelegate {
            required property var modelData
            required property int index
            width: formatBox.width
            highlighted: formatBox.highlightedIndex === index
            contentItem: RowLayout {
                spacing: 6
                Text {
                    Layout.fillWidth: true
                    text: modelData.label
                    font.pixelSize: 11
                    color: modelData.available || highlighted ? Style.white : Style.mutedText
                    elide: Text.ElideRight
                }
                Text {
                    text: modelData.available ? modelData.program : qsTr("not available")
                    font.pixelSize: 10
                    font.family: "monospace"
                    color: highlighted ? Style.white : Style.mutedText
                }
            }
        }
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: root.format.summary || ""
    }
    Label {
        Layout.fillWidth: true
        visible: root.available
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: root.isDictionary
              ? qsTr("Copied into the case as %1 and meshed with %2, which can be run on it again outside STORM.")
                    .arg(root.format.caseFile || "").arg(root.format.program || "")
              : qsTr("Converted with %1.").arg(root.format.program || "")
    }
    Label {
        Layout.fillWidth: true
        visible: !root.available && (root.format.reason || "") !== ""
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.warningColor
        text: root.format.reason || ""
    }

    SectionTitle {
        Layout.topMargin: 4
        visible: root.available && (root.format.scales || (root.format.options || []).length > 0)
        title: qsTr("Settings")
    }
    SettingRow {
        Layout.fillWidth: true
        visible: root.available && root.format.scales === true
        label: qsTr("Scale")
        hint: qsTr("Multiplies the file's coordinates: 0.001 for a mesh in millimetres")
        value: root.scale
        onEdited: function(number) { root.scale = number }
    }
    Label {
        Layout.fillWidth: true
        visible: root.available && root.format.scales === false && !root.isDictionary
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: qsTr("This converter keeps the file's coordinates as they are, in metres.")
    }
    Repeater {
        model: root.available ? (root.format.options || []) : []
        MeshImportOption {
            required property var modelData
            Layout.fillWidth: true
            option: modelData
            value: root.optionValue(modelData)
            onChanged: function(value) { root.setOption(modelData.key, value) }
        }
    }

    Label {
        Layout.fillWidth: true
        Layout.topMargin: 4
        visible: root.isImported
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: !visible ? ""
              : root.imported.format === "blockMesh"
                ? qsTr("Meshed by blockMesh from the imported %1, now system/blockMeshDict in the case").arg(root.imported.file)
                : qsTr("Imported from %1 (%2), scale %3").arg(root.imported.file)
                      .arg(root.imported.formatLabel).arg(root.imported.scale)
    }

    FileDialog {
        id: fileDialog
        title: root.isDictionary ? qsTr("Choose a %1").arg(root.format.label || "")
                                 : qsTr("Choose a %1 mesh").arg(root.format.label || "")
        nameFilters: {
            const extensions = root.format.extensions || []
            const all = qsTr("All files (*)")
            if (root.isDictionary)
                return [qsTr("%1 files (%1*)").arg(root.format.label), all]
            if (extensions.length === 0)
                return [all]
            // A set's files may be gzipped, as OpenFOAM reads them so
            const gzipped = root.format.input === "prefix"
            const patterns = extensions.map(function(extension) {
                return gzipped ? "*." + extension + " *." + extension + ".gz" : "*." + extension
            }).join(" ")
            return [qsTr("%1 files (%2)").arg(root.format.label).arg(patterns), all]
        }
        onAccepted: root.importFile(ConfigManager.localPath(selectedFile))
    }

    ConfirmDialog {
        id: replaceDialog
        title: qsTr("Replace the mesh?")
        message: qsTr("Importing replaces the mesh in this case. If the import fails, the current mesh is kept.")
        confirmText: qsTr("Import")
        onAccepted: root.run(root.pendingFile)
    }
}
