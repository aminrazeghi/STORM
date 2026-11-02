import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import "."

// The ways to get a mesh, then checking it, one section at a time. The Background Mesh tab
// is blockMesh alone, and the Meshing tab is snappyHexMesh and importing.
ColumnLayout {
    id: root
    spacing: 0

    property var vtkViewport: null
    signal renameStlRequested(string id, string newId)
    // Whether this panel is the one on display
    property bool active: false
    // "hexmesh" or "mesh"
    property string section: "mesh"
    // Which of the tab's sections shows
    property string tool: ""

    function requestDelete() { deleteMeshDialog.open() }

    readonly property var domain: MeshWorkflow.domain
    readonly property bool hasDomain: domain.min !== undefined
    readonly property var report: MeshWorkflow.checkReport
    readonly property var imported: MeshWorkflow.importedMesh
    readonly property bool isImported: imported.file !== undefined
    property double importScale: 1
    property string pendingImport: ""

    readonly property bool showsHex: section === "hexmesh"
    readonly property bool showsImport: !showsHex && tool === "import"
    readonly property bool showsQuality: tool === "quality"
    readonly property bool snappyShowing: active && !showsHex && !showsImport
    // Off once a snappy mesh exists, as the point has done its job
    property bool showLocationArrows: true
    onShowLocationArrowsChanged: updateMarkers()
    function updateMarkers() {
        if (vtkViewport) {
            vtkViewport.setLocationArrowsVisible(showLocationArrows)
            vtkViewport.setSnappyMarkers(snappyShowing ? MeshWorkflow.snappyMarkers : ({}))
            vtkViewport.setGeometryFaded(snappyShowing)
        }
    }
    onSnappyShowingChanged: updateMarkers()
    onVtkViewportChanged: updateMarkers()
    Connections {
        target: ProjectManager
        function onProjectOpened() {
            root.showLocationArrows = !MeshWorkflow.hasSnappyMesh
        }
    }
    Connections {
        target: MeshWorkflow
        function onSnappyChanged() { root.updateMarkers() }
        function onSnappyFinished() { root.showLocationArrows = false }
        function onMeshCleared() { root.showLocationArrows = true }
    }

    function importMesh(path) {
        if (MeshWorkflow.hasMesh) {
            pendingImport = path
            replaceMeshDialog.open()
        } else {
            MeshWorkflow.importFluentMesh(path, importScale)
        }
    }

    ScrollView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: parent.width
            spacing: 0

            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: 10
                spacing: 6

                Label {
                    Layout.fillWidth: true
                    visible: text !== "" && !root.showsImport && !root.showsQuality
                    text: root.showsHex ? MeshWorkflow.blockedReason : MeshWorkflow.snappyBlockedReason
                    wrapMode: Text.Wrap
                    font.pixelSize: 11
                    color: Style.errorColor
                }

                // ── Importing ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.showsImport
                    spacing: 6
                    SectionTitle { title: qsTr("Fluent mesh") }
                    SettingRow {
                        Layout.fillWidth: true
                        label: qsTr("Scale")
                        hint: qsTr("Multiplies the file's coordinates: 0.001 for a mesh in millimetres")
                        value: root.importScale
                        onEdited: function(number) { root.importScale = number }
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: root.isImported
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: visible ? qsTr("Imported from %1, scale %2").arg(root.imported.file).arg(root.imported.scale) : ""
                    }
                }

                // ── The block ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.showsHex && root.tool === "domain"
                    spacing: 6
                    SectionTitle { title: qsTr("Around geometry") }
                    ComboBox {
                        Layout.fillWidth: true
                        implicitHeight: 28
                        font.pixelSize: 11
                        enabled: MeshWorkflow.stlNames.length > 0
                        model: MeshWorkflow.stlNames
                        currentIndex: model.indexOf(MeshWorkflow.selectedStl)
                        onActivated: MeshWorkflow.selectedStl = currentText
                    }
                    AppButton {
                        Layout.fillWidth: true
                        text: qsTr("Autosize")
                        enabled: MeshWorkflow.selectedStl !== "" && ProjectManager.hasCase
                        onClicked: MeshWorkflow.autosize()
                    }
                    SectionTitle { title: qsTr("Domain bounds") }
                    DomainTable {
                        Layout.fillWidth: true
                        enabled: root.hasDomain
                        domain: root.domain
                        fields: [
                            { title: qsTr("Min"), kind: "min", integer: false },
                            { title: qsTr("Max"), kind: "max", integer: false }
                        ]
                    }
                    AdvancedSection {
                        RowLayout {
                            Layout.fillWidth: true
                            Label { text: qsTr("Autosize margin"); font.pixelSize: 11; color: Style.textColor; Layout.fillWidth: true }
                            ComboBox {
                                id: marginBox
                                Layout.preferredWidth: 72
                                implicitHeight: 28
                                font.pixelSize: 11
                                enabled: ProjectManager.hasCase
                                ToolTip.text: qsTr("Margin on each side of the geometry")
                                ToolTip.visible: hovered
                                ToolTip.delay: 500
                                readonly property var percents: [5, 10]
                                model: percents.map(function(percent) { return percent + "%" })
                                currentIndex: percents.indexOf(MeshWorkflow.autosizePercent)
                                onActivated: function(index) { MeshWorkflow.autosizePercent = percents[index] }
                            }
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.showsHex && root.tool === "cells"
                    spacing: 6
                    SectionTitle { title: qsTr("Cell counts") }
                    DomainTable {
                        Layout.fillWidth: true
                        enabled: root.hasDomain
                        domain: root.domain
                        fields: [{ title: qsTr("Divisions"), kind: "cells", integer: true }]
                    }
                    AdvancedSection {
                        DomainTable {
                            Layout.fillWidth: true
                            enabled: root.hasDomain
                            domain: root.domain
                            fields: [{ title: qsTr("Grading"), kind: "grading", integer: false }]
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.showsHex && root.tool === "sides"
                    spacing: 6
                    SectionTitle { title: qsTr("Patch of each side") }
                    PatchNames {
                        Layout.fillWidth: true
                        enabled: root.hasDomain
                        domain: root.domain
                    }
                }

                SnappyPanel {
                    Layout.fillWidth: true
                    visible: !root.showsHex && !root.showsImport && !root.showsQuality
                    domain: root.domain
                    section: root.tool
                    arrowsShown: root.showLocationArrows
                    onRenameStlRequested: function(id, newId) { root.renameStlRequested(id, newId) }
                    onArrowsToggled: function(shown) {
                        root.showLocationArrows = shown
                        // A solid mesh's outer patches would hide them
                        if (shown && root.vtkViewport && (root.vtkViewport.meshStyle === "solid" || root.vtkViewport.meshStyle === "shaded"))
                            root.vtkViewport.setMeshStyle("transparent")
                    }
                }

                // ── Checking ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.showsQuality
                    spacing: 6
                    SectionTitle { title: qsTr("Mesh quality") }
                    Label {
                        Layout.fillWidth: true
                        visible: root.report.complete !== true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: MeshWorkflow.hasMesh ? qsTr("Run Check to see this mesh's quality.") : qsTr("No mesh yet.")
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: root.report.complete === true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        font.bold: true
                        color: root.report.ok ? Style.successColor : Style.errorColor
                        text: root.report.ok ? qsTr("checkMesh: mesh OK")
                                             : qsTr("checkMesh: %1 failed check(s)").arg(root.report.failedChecks)
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: root.report.complete === true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: visible ? qsTr("Cells: %1\nFaces: %2\nPoints: %3\nBounds: %4\nMax aspect ratio: %5\nNon-orthogonality: max %6, average %7\nMax skewness: %8")
                                        .arg(root.report.cells).arg(root.report.faces).arg(root.report.points)
                                        .arg(root.report.boundingBox).arg(root.report.maxAspectRatio)
                                        .arg(root.report.maxNonOrthogonality).arg(root.report.averageNonOrthogonality)
                                        .arg(root.report.maxSkewness)
                                      : ""
                    }
                }

                // What the last snappyHexMesh run's mesh shows, though it exited 0
                Repeater {
                    model: MeshWorkflow.meshWarnings
                    Label {
                        required property string modelData
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.errorColor
                        text: modelData
                    }
                }
            }
        }
    }

    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.handleColor }

    // The panel's main action
    ColumnLayout {
        Layout.fillWidth: true
        Layout.margins: 10
        spacing: 6

        AppButton {
            Layout.fillWidth: true
            primary: true
            visible: root.showsImport
            text: qsTr("Import Fluent Mesh…")
            enabled: ProjectManager.hasCase && !MeshWorkflow.busy
            onClicked: meshFileDialog.open()
        }
        AppButton {
            Layout.fillWidth: true
            primary: true
            visible: root.showsHex && !root.showsQuality
            text: qsTr("Generate")
            enabled: MeshWorkflow.blockedReason === "" && !MeshWorkflow.busy
            onClicked: MeshWorkflow.generateMesh()
        }
        AppButton {
            Layout.fillWidth: true
            primary: true
            visible: !root.showsHex && !root.showsImport && !root.showsQuality && !MeshWorkflow.snappy.separateSteps
            text: qsTr("Generate")
            enabled: MeshWorkflow.snappyBlockedReason === "" && !MeshWorkflow.busy
            onClicked: MeshWorkflow.generateSnappyMesh()
        }
        Label {
            Layout.fillWidth: true
            visible: !root.showsHex && !root.showsImport && !root.showsQuality && MeshWorkflow.snappy.separateSteps
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.textColor
            text: qsTr("Each step runs from the Processes section.")
        }
        RowLayout {
            Layout.fillWidth: true
            visible: root.showsQuality
            spacing: 4
            AppButton {
                Layout.fillWidth: true
                primary: true
                text: qsTr("Check")
                enabled: MeshWorkflow.hasMesh && !MeshWorkflow.busy
                onClicked: MeshWorkflow.checkMesh()
            }
            AppButton {
                Layout.fillWidth: true
                text: qsTr("Delete Mesh")
                enabled: MeshWorkflow.hasMesh && !MeshWorkflow.busy
                onClicked: root.requestDelete()
            }
        }
    }

    FileDialog {
        id: meshFileDialog
        title: qsTr("Choose a Fluent mesh file")
        nameFilters: ["Fluent mesh files (*.msh)", "All files (*)"]
        onAccepted: root.importMesh(ConfigManager.localPath(selectedFile))
    }

    ConfirmDialog {
        id: replaceMeshDialog
        title: qsTr("Replace the mesh?")
        message: qsTr("Importing replaces the mesh in this case. If the import fails, the current mesh is kept.")
        confirmText: qsTr("Import")
        onAccepted: MeshWorkflow.importFluentMesh(root.pendingImport, root.importScale)
    }

    ConfirmDialog {
        id: deleteMeshDialog
        title: qsTr("Delete the mesh?")
        message: qsTr("This deletes the mesh from the case: constant/polyMesh, processor directories, and the copies of each step. Settings, geometry, and any original Fluent file stay.")
        confirmText: qsTr("Delete")
        onAccepted: MeshWorkflow.cleanMesh()
    }
}
