import QtQuick
import QtQuick.Controls
import AppConfig
import "."

// A previous project and the picture of its view, with a ⋮ menu of what else can be
// done with it
Rectangle {
    id: root

    required property var modelData
    // Exporting needs the project open; the welcome screen opens it first
    signal exportRequested(string file, bool zip)
    signal deleteRequested(string file, string name)

    width: 220
    height: 176
    radius: 6
    color: cardHover.hovered ? Style.hoverColor : Style.panelColor
    border.color: cardHover.hovered ? Style.highlightColor : Style.handleColor

    ToolTip.text: modelData.file
    ToolTip.visible: cardHover.hovered
    ToolTip.delay: 700

    Column {
        anchors.fill: parent
        anchors.margins: 6
        spacing: 4
        Rectangle {
            width: parent.width
            height: 124
            radius: 4
            color: Style.viewBackground
            Image {
                anchors.fill: parent
                visible: root.modelData.preview !== ""
                source: root.modelData.preview
                // Replaced at each save, under the same name
                cache: false
                asynchronous: true
                fillMode: Image.PreserveAspectFit
            }
            Label {
                anchors.centerIn: parent
                visible: root.modelData.preview === ""
                text: qsTr("No picture yet")
                color: "#aab3c0"
                font.pixelSize: 10
            }
        }
        Label { text: root.modelData.name; width: parent.width - moreButton.width; elide: Text.ElideRight; color: Style.white; font.pixelSize: 12; font.bold: true }
        Label { text: root.modelData.modified; color: Style.textColor; font.pixelSize: 9 }
    }
    HoverHandler { id: cardHover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: ProjectManager.openProject(root.modelData.file) }

    ToolButton {
        id: moreButton
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 4
        implicitWidth: 24
        implicitHeight: 24
        ToolTip.text: qsTr("More")
        ToolTip.visible: hovered
        ToolTip.delay: 400
        onClicked: menu.popup(moreButton, 0, moreButton.height)
        contentItem: Text { text: "⋮"; font.pixelSize: 15; color: Style.textColor; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
        background: Rectangle { radius: 4; color: moreButton.hovered ? Style.hoverColor : "transparent" }
    }

    Menu {
        id: menu
        MenuItem { text: qsTr("Open"); onTriggered: ProjectManager.openProject(root.modelData.file) }
        MenuItem { text: qsTr("Open Project Folder"); onTriggered: Qt.openUrlExternally(ProjectManager.folderUrl(root.modelData.file)) }
        MenuItem { text: qsTr("Open Terminal"); onTriggered: ProjectManager.openTerminal(root.modelData.file, ConfigManager.activeOpenFoamPath) }
        MenuSeparator {}
        MenuItem { text: qsTr("Export for HPC Run…"); onTriggered: root.exportRequested(root.modelData.file, false) }
        MenuItem { text: qsTr("Export for HPC Run and Zip…"); onTriggered: root.exportRequested(root.modelData.file, true) }
        MenuSeparator {}
        MenuItem { text: qsTr("Delete…"); onTriggered: root.deleteRequested(root.modelData.file, root.modelData.name) }
    }
}
