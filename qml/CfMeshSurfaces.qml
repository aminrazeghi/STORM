import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MeshWorkflow
import "."

// The surfaces cfMesh would take from the project's STLs, each with whether it is
// closed, and their feature edges, shown for checking the geometry
ColumnLayout {
    id: root

    readonly property var settings: MeshWorkflow.cfMesh

    spacing: 6

    SectionTitle { title: qsTr("Surfaces") }
    Label {
        visible: MeshWorkflow.cfMeshSurfaces.length === 0
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("No STL in the project yet. Import one in the Geometry tab.")
    }
    Repeater {
        model: MeshWorkflow.cfMeshSurfaces
        delegate: ColumnLayout {
            required property var modelData
            Layout.fillWidth: true
            spacing: 2

            Label {
                Layout.fillWidth: true
                text: modelData.id
                font.pixelSize: 12
                font.bold: true
                color: Style.textColor
                elide: Text.ElideRight
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: modelData.closed || modelData.checking ? Style.textColor : Style.errorColor
                text: modelData.message
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: Style.mutedText
                text: qsTr("Patches: %1").arg(modelData.patches.join(", "))
            }
        }
    }
    Label {
        visible: MeshWorkflow.cfMeshSurfaces.length > 0
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("A closed STL with several solids uses each solid as a patch. To group parts differently, make patches with Create Patch in the Geometry tab.")
    }

    SectionTitle { title: qsTr("Feature edges") }
    CfMeshField {
        Layout.fillWidth: true
        label: qsTr("Feature angle")
        hint: qsTr("Degrees between two faces above which their shared edge is a feature (surfaceFeatureEdges -angle)")
        kind: "number"
        value: root.settings.featureAngle
        path: "featureAngle"
        onEdited: function(number) { MeshWorkflow.setCfMeshField("featureAngle", number) }
    }
    AppButton {
        Layout.fillWidth: true
        text: qsTr("Extract Feature Edges")
        enabled: MeshWorkflow.cfMeshSurfaces.length > 0 && !MeshWorkflow.busy
        onClicked: MeshWorkflow.extractFeatureEdges()
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 11
        color: Style.textColor
        text: qsTr("Runs surfaceFeatureEdges, checkSurfaceMesh and FMSToVTK on each STL, and shows its feature edges in orange. The files are in featureEdges/ in the case, and the report is in the Console.")
    }
}
