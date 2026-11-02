import QtQuick
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import "."

RowLayout {
    id: root

    property var meshInfo: null
    spacing: 0

    Text { text: "Ryujin"; color: Style.mutedText; font.pixelSize: 9 }
    Text {
        visible: ProjectManager.hasProject
        text: qsTr(" | Case: %1").arg(ProjectManager.projectName)
        color: Style.mutedText
        font.pixelSize: 9
    }
    Item { Layout.fillWidth: true }
    Text {
        text: root.meshInfo ? qsTr("Mesh: %1 cells").arg(root.meshInfo.cells)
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
}
