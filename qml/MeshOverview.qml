import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import "."

// The Meshing tab's first section: what the method does and needs, what is ready, and
// its sections in the order to go through them
ColumnLayout {
    id: root

    signal toolRequested(string tab, string tool)
    signal actionRequested(string action)

    readonly property var method: MeshWorkflow.meshingMethods.find(function(entry) {
        return entry.id === MeshWorkflow.meshingMethod
    })
    readonly property var sequence: MeshWorkflow.meshingTools.filter(function(tool) {
        return tool.group === "setup" || tool.group === "optional"
    })

    function open(entry) {
        if (entry.action)
            actionRequested(entry.tool)
        else if (entry.tool !== "")
            toolRequested(entry.tab, entry.tool)
    }
    function stateColor(state) {
        switch (state) {
        case "ok": return Style.successColor
        case "warning": return Style.warningColor
        case "blocked": return Style.errorColor
        }
        return Style.mutedText
    }
    function stateMarker(state) {
        switch (state) {
        case "ok": return "✓"
        case "warning": return "!"
        case "blocked": return "✕"
        }
        return "…"
    }

    spacing: 6

    // The method's card
    Rectangle {
        Layout.fillWidth: true
        visible: root.method !== undefined
        implicitHeight: card.implicitHeight + 20
        radius: 6
        color: Style.accentBackground
        border.color: Style.handleColor

        ColumnLayout {
            id: card
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 10
            spacing: 5
            Text {
                text: root.method ? root.method.label : ""
                color: Style.accentText
                font.pixelSize: 14
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                text: root.method ? root.method.summary : ""
                color: Style.white
                font.pixelSize: 11
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                text: root.method ? qsTr("<b>Needs:</b> %1").arg(root.method.needs) : ""
                textFormat: Text.StyledText
                color: Style.textColor
                font.pixelSize: 10
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                text: root.method ? qsTr("<b>Makes:</b> %1").arg(root.method.makes) : ""
                textFormat: Text.StyledText
                color: Style.textColor
                font.pixelSize: 10
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                text: qsTr("Another method: the Method button at the left of the ribbon.")
                color: Style.mutedText
                font.pixelSize: 10
                wrapMode: Text.Wrap
            }
        }
    }

    SectionTitle { title: qsTr("Ready to mesh?"); Layout.topMargin: 8 }
    Repeater {
        model: MeshWorkflow.meshingReadiness
        ChecklistRow {
            required property var modelData
            Layout.fillWidth: true
            marker: root.stateMarker(modelData.state)
            markerColor: root.stateColor(modelData.state)
            markerFilled: modelData.state === "ok"
            title: modelData.label
            detail: modelData.detail
            detailColor: modelData.state === "blocked" ? Style.errorColor
                         : modelData.state === "warning" ? Style.warningColor : Style.textColor
            clickable: modelData.tool !== ""
            onClicked: root.open(modelData)
        }
    }

    SectionTitle { title: qsTr("Sections, in order"); Layout.topMargin: 8; visible: root.sequence.length > 0 }
    Repeater {
        model: root.sequence
        ChecklistRow {
            required property var modelData
            Layout.fillWidth: true
            enabled: modelData.enabled
            opacity: enabled ? 1 : 0.5
            marker: String(modelData.step)
            markerColor: modelData.group === "setup" ? Style.highlightColor : Style.mutedText
            markerFilled: modelData.group === "setup"
            title: modelData.group === "setup" ? modelData.label : qsTr("%1 (optional)").arg(modelData.label)
            detail: modelData.summary
            clickable: true
            onClicked: root.toolRequested("mesh", modelData.id)
        }
    }
    Text {
        Layout.fillWidth: true
        Layout.topMargin: 4
        text: qsTr("Then Generate Mesh, and Check Mesh to see its quality. Every setting has a default, so the needed steps are often only a look.")
        color: Style.mutedText
        font.pixelSize: 10
        wrapMode: Text.Wrap
    }
}
