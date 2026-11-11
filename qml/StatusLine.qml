import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import ReadSTL
import SystemMemory
import "."

// The window's bottom line: the project and its case on the left; the mesh, the
// solver, and the memory in use on the right
RowLayout {
    id: root

    property var meshInfo: null
    spacing: 0

    function gigabytes(bytes) { return (bytes / 1073741824).toFixed(1) }
    readonly property real memoryUsed: SystemMemory.usedFraction
    // Near full, a run or a mesh may fail, or the system swap
    readonly property color memoryColor: memoryUsed >= 0.95 ? Style.errorColor
                                       : memoryUsed >= 0.85 ? Style.warningColor : Style.mutedText

    Text { text: "Ryujin"; color: Style.mutedText; font.pixelSize: 9 }
    Text {
        visible: ProjectManager.hasProject
        text: qsTr(" | Case: %1").arg(ProjectManager.projectName)
        color: Style.mutedText
        font.pixelSize: 9
    }
    Text {
        visible: ReadSTL.converting
        text: qsTr(" | Converting geometry to STL…")
        color: Style.highlightColor
        font.pixelSize: 9
    }
    Text {
        Layout.fillWidth: true
        Layout.rightMargin: 16
        visible: ProjectManager.hasCase
        text: qsTr(" | Case Directory: %1").arg(ProjectManager.caseDirectory)
        color: Style.mutedText
        font.pixelSize: 9
        elide: Text.ElideMiddle
        HoverHandler { id: pathHover }
        ToolTip.text: ProjectManager.caseDirectory
        ToolTip.visible: pathHover.hovered && truncated
        ToolTip.delay: 500
    }
    Item { Layout.fillWidth: true; visible: !ProjectManager.hasCase }
    Text {
        text: root.meshInfo ? qsTr("Mesh: %1 cells").arg(Number(root.meshInfo.cells).toLocaleString(Qt.locale(), "f", 0))
                            : MeshWorkflow.hasMesh ? qsTr("Mesh: not shown") : qsTr("Mesh: not generated")
        color: MeshWorkflow.hasMesh ? Style.mutedText : Style.warningColor
        font.pixelSize: 9
    }
    Text { text: " | "; color: Style.mutedText; font.pixelSize: 9 }
    Text {
        text: qsTr("Solver: %1").arg(ProjectManager.hasProject && ProjectManager.solver !== "" ? ProjectManager.solver : "-")
        color: Style.mutedText
        font.pixelSize: 9
    }
    Text { visible: SystemMemory.totalBytes > 0; text: " | "; color: Style.mutedText; font.pixelSize: 9 }
    Text {
        visible: SystemMemory.totalBytes > 0
        text: qsTr("Memory: %1 / %2 GB (Ryujin %3 GB)").arg(root.gigabytes(SystemMemory.usedBytes))
                  .arg(root.gigabytes(SystemMemory.totalBytes)).arg(root.gigabytes(SystemMemory.processBytes))
        color: root.memoryColor
        font.pixelSize: 9
        font.bold: root.memoryUsed >= 0.85
        HoverHandler { id: memoryHover }
        ToolTip.text: qsTr("The system's memory in use, of all there is, and Ryujin's own share. "
                           + "Amber from 85% in use, red from 95%: a mesh or a run may then fail or slow the system.")
        ToolTip.visible: memoryHover.hovered
        ToolTip.delay: 500
    }
}
