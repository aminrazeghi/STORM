import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import "."

// The three ways to get a mesh, one tab each, then checking and showing it
ScrollView {
    id: root
    clip: true
    contentWidth: availableWidth

    property var vtkViewport: null
    property var meshInfo: null
    // Whether this panel is the one on display
    property bool active: false

    readonly property var domain: MeshWorkflow.domain
    readonly property bool hasDomain: domain.min !== undefined
    readonly property var report: MeshWorkflow.checkReport
    readonly property var imported: MeshWorkflow.importedMesh
    readonly property bool isImported: imported.file !== undefined
    property double importScale: 1
    property string pendingImport: ""

    readonly property int hexTab: 0
    readonly property int snappyTab: 1
    readonly property int importTab: 2
    // The tab the project's mesh came from, until another is chosen
    function showMeshTab() {
        tabs.currentIndex = isImported ? importTab : (MeshWorkflow.meshMethod === "snappyHexMesh" || MeshWorkflow.canMergeSteps || MeshWorkflow.snappy.separateSteps ? snappyTab : hexTab)
    }
    readonly property bool snappyShowing: active && tabs.currentIndex === snappyTab
    function updateMarkers() {
        if (vtkViewport) {
            vtkViewport.setSnappyMarkers(snappyShowing ? MeshWorkflow.snappyMarkers : ({}))
            vtkViewport.setGeometryFaded(snappyShowing)
        }
    }
    onSnappyShowingChanged: updateMarkers()
    onVtkViewportChanged: updateMarkers()
    onIsImportedChanged: showMeshTab()
    Connections {
        target: ProjectManager
        function onProjectOpened() { root.showMeshTab() }
    }
    Connections {
        target: MeshWorkflow
        function onSnappyChanged() { root.updateMarkers() }
    }

    function importMesh(path) {
        if (MeshWorkflow.hasMesh) {
            pendingImport = path
            replaceMeshDialog.open()
        } else {
            MeshWorkflow.importFluentMesh(path, importScale)
        }
    }

    ColumnLayout {
        width: root.availableWidth
        spacing: 6

        Label {
            Layout.fillWidth: true
            Layout.margins: 8
            visible: text !== "" && tabs.currentIndex !== root.importTab
            text: tabs.currentIndex === root.snappyTab ? MeshWorkflow.snappyBlockedReason : MeshWorkflow.blockedReason
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: "#e06c75"
        }

        TabBar {
            id: tabs
            Layout.fillWidth: true
            font.pixelSize: 11
            onCurrentIndexChanged: root.updateMarkers()
            // An imported mesh rules out generating one
            TabButton { text: qsTr("Hex"); enabled: !root.isImported }
            TabButton { text: qsTr("Snappy"); enabled: !root.isImported }
            TabButton { text: qsTr("Import") }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: tabs.currentIndex === root.importTab
            spacing: 6

            Button {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                implicitHeight: 30
                font.pixelSize: 11
                text: qsTr("Import Fluent Mesh…")
                enabled: ProjectManager.hasCase && !MeshWorkflow.busy
                onClicked: meshFileDialog.open()
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                spacing: 4
                Label { text: qsTr("Scale"); font.pixelSize: 11; color: Style.textColor }
                NumberField {
                    Layout.fillWidth: true
                    value: root.importScale
                    ToolTip.text: qsTr("Multiplies the file's coordinates: 0.001 for a mesh in millimetres")
                    ToolTip.visible: hovered
                    ToolTip.delay: 500
                    onEdited: function(number) { root.importScale = number }
                }
            }
            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                visible: root.isImported
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: Style.textColor
                text: visible ? qsTr("Imported from %1, scale %2").arg(root.imported.file).arg(root.imported.scale) : ""
            }
        }

        // blockMesh's settings, which do not apply to an imported mesh
        ColumnLayout {
            Layout.fillWidth: true
            visible: tabs.currentIndex === root.hexTab
            spacing: 6

            Label { text: qsTr("Geometry"); font.pixelSize: 12; font.bold: true; color: Style.textColor; Layout.leftMargin: 8 }
            ComboBox {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                implicitHeight: 30
                font.pixelSize: 11
                enabled: MeshWorkflow.stlNames.length > 0
                model: MeshWorkflow.stlNames
                currentIndex: model.indexOf(MeshWorkflow.selectedStl)
                onActivated: MeshWorkflow.selectedStl = currentText
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                spacing: 4
                Button {
                    Layout.fillWidth: true
                    implicitHeight: 30
                    font.pixelSize: 11
                    text: qsTr("Autosize")
                    enabled: MeshWorkflow.selectedStl !== "" && ProjectManager.hasCase
                    onClicked: MeshWorkflow.autosize()
                }
                ComboBox {
                    id: marginBox
                    Layout.preferredWidth: 72
                    implicitHeight: 30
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

            DomainTable {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                enabled: root.hasDomain
                domain: root.domain
                fields: [
                    { title: qsTr("Min"), kind: "min", integer: false },
                    { title: qsTr("Max"), kind: "max", integer: false }
                ]
            }
            Label { text: qsTr("Mesh"); font.pixelSize: 12; font.bold: true; color: Style.textColor; Layout.leftMargin: 8; Layout.topMargin: 6 }
            DomainTable {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                enabled: root.hasDomain
                domain: root.domain
                fields: [
                    { title: qsTr("Divisions"), kind: "cells", integer: true },
                    { title: qsTr("Grading"), kind: "grading", integer: false }
                ]
            }
            Label { text: qsTr("Patches"); font.pixelSize: 11; color: Style.textColor; Layout.leftMargin: 8; Layout.topMargin: 2 }
            PatchNames {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                enabled: root.hasDomain
                domain: root.domain
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                spacing: 4
                Button {
                    Layout.fillWidth: true
                    implicitHeight: 30
                    font.pixelSize: 11
                    text: qsTr("Generate")
                    enabled: MeshWorkflow.blockedReason === "" && !MeshWorkflow.busy
                    onClicked: MeshWorkflow.generateMesh()
                }
            }
        }

        SnappyPanel {
            Layout.fillWidth: true
            visible: tabs.currentIndex === root.snappyTab
            domain: root.domain
        }

        // What the last snappyHexMesh run's mesh shows, though it exited 0
        Repeater {
            model: MeshWorkflow.meshWarnings
            Label {
                required property string modelData
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: "#e06c75"
                text: modelData
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            Layout.topMargin: 6
            spacing: 4
            Button {
                Layout.fillWidth: true
                implicitHeight: 30
                font.pixelSize: 11
                text: qsTr("Check")
                enabled: MeshWorkflow.hasMesh && !MeshWorkflow.busy
                onClicked: MeshWorkflow.checkMesh()
            }
            Button {
                Layout.fillWidth: true
                implicitHeight: 30
                font.pixelSize: 11
                text: qsTr("Delete Mesh")
                enabled: MeshWorkflow.hasMesh && !MeshWorkflow.busy
                onClicked: deleteMeshDialog.open()
            }
        }

        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            visible: root.report.complete === true
            wrapMode: Text.Wrap
            font.pixelSize: 11
            font.bold: true
            color: root.report.ok ? Style.highlightColor : "#e06c75"
            text: root.report.ok ? qsTr("checkMesh: mesh OK")
                                 : qsTr("checkMesh: %1 failed check(s)").arg(root.report.failedChecks)
        }
        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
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

        Label {
            visible: root.meshInfo !== null
            Layout.leftMargin: 8
            text: root.meshInfo ? qsTr("Mesh: %1 cells").arg(root.meshInfo.cells) : ""
            font.pixelSize: 11
            font.bold: true
            color: Style.textColor
        }
        Repeater {
            model: root.meshInfo ? root.meshInfo.patches : []
            CheckBox {
                id: patchBox
                Layout.fillWidth: true
                Layout.leftMargin: 4
                implicitHeight: 26
                font.pixelSize: 11
                checked: true
                text: qsTr("%1 (%2 faces)").arg(modelData.name).arg(modelData.faces)
                contentItem: Text {
                    text: patchBox.text
                    font: patchBox.font
                    color: Style.textColor
                    leftPadding: patchBox.indicator.width + 4
                    elide: Text.ElideRight
                    verticalAlignment: Text.AlignVCenter
                }
                onToggled: if (root.vtkViewport) root.vtkViewport.setMeshPatchVisible(modelData.name, checked)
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
