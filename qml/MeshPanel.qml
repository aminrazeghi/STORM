import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import "."

// The mesh's source, and the steps from an imported STL to a checked blockMesh mesh
ScrollView {
    id: root
    clip: true
    contentWidth: availableWidth

    property var vtkViewport: null
    property var meshInfo: null

    readonly property var domain: MeshWorkflow.domain
    readonly property bool hasDomain: domain.min !== undefined
    readonly property var report: MeshWorkflow.checkReport
    readonly property var imported: MeshWorkflow.importedMesh
    readonly property bool isImported: imported.file !== undefined
    property double importScale: 1
    property string pendingImport: ""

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
            visible: text !== "" && !root.isImported
            text: MeshWorkflow.blockedReason
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: "#e06c75"
        }

        Label { text: qsTr("Method"); font.pixelSize: 12; font.bold: true; color: Style.textColor; Layout.leftMargin: 8 }
        Repeater {
            model: [
                { title: qsTr("Hex mesh (blockMesh)"), available: !root.isImported, selected: !root.isImported },
                { title: qsTr("snappyHexMesh (later)"), available: false, selected: false },
                { title: qsTr("Imported mesh"), available: root.isImported, selected: root.isImported }
            ]
            RadioButton {
                id: methodOption
                required property var modelData
                Layout.fillWidth: true
                Layout.leftMargin: 4
                implicitHeight: 26
                font.pixelSize: 11
                enabled: modelData.available
                checked: modelData.selected
                text: modelData.title
                contentItem: Text {
                    text: methodOption.text
                    font: methodOption.font
                    color: Style.textColor
                    opacity: methodOption.enabled ? 1 : 0.4
                    elide: Text.ElideRight
                    leftPadding: methodOption.indicator.width + 4
                    verticalAlignment: Text.AlignVCenter
                }
            }
        }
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
        Button {
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            implicitHeight: 30
            font.pixelSize: 11
            visible: root.isImported
            enabled: !MeshWorkflow.busy
            text: qsTr("Remove Imported Mesh")
            onClicked: removeMeshDialog.open()
        }

        // blockMesh's settings, which do not apply to an imported mesh
        ColumnLayout {
            Layout.fillWidth: true
            Layout.topMargin: 6
            spacing: 6
            enabled: !root.isImported
            opacity: enabled ? 1 : 0.65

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

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 8
            Layout.rightMargin: 8
            spacing: 4
            Button {
                Layout.fillWidth: true
                implicitHeight: 30
                font.pixelSize: 11
                text: qsTr("Check")
                enabled: MeshWorkflow.hasMesh && !MeshWorkflow.busy
                onClicked: MeshWorkflow.checkMesh()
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
        id: removeMeshDialog
        title: qsTr("Remove the imported mesh?")
        message: qsTr("This deletes constant/polyMesh from the case. The original Fluent file is not touched.")
        confirmText: qsTr("Remove")
        onAccepted: MeshWorkflow.removeImportedMesh()
    }
}
