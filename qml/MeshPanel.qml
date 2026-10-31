import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import "."

// The steps from an imported STL to a checked blockMesh mesh
ScrollView {
    id: root
    clip: true
    contentWidth: availableWidth

    property var vtkViewport: null
    property var meshInfo: null

    readonly property var domain: MeshWorkflow.domain
    readonly property bool hasDomain: domain.min !== undefined
    readonly property var report: MeshWorkflow.checkReport

    ColumnLayout {
        width: root.availableWidth
        spacing: 6

        Label {
            Layout.fillWidth: true
            Layout.margins: 8
            visible: text !== ""
            text: MeshWorkflow.blockedReason
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: "#e06c75"
        }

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
                    verticalAlignment: Text.AlignVCenter
                }
                onToggled: if (root.vtkViewport) root.vtkViewport.setMeshPatchVisible(modelData.name, checked)
            }
        }
    }
}
