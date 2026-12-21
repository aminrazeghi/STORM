import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig 1.0
import "."

// Asked before closing over a project with unsaved changes: Save, Don't Save, or Cancel
Dialog {
    id: root
    modal: true
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(440, parent.width - 40)
    title: qsTr("Save changes to %1?").arg(ProjectManager.projectName)
    closePolicy: Popup.CloseOnEscape
    padding: 20
    topPadding: 8

    signal saveChosen()
    signal discardChosen()

    contentItem: Label {
        wrapMode: Text.Wrap
        color: Style.textColor
        text: qsTr("The project has changed since you last saved it. If you don't save, it goes back to how it was then.")
    }

    footer: Item {
        implicitHeight: 64
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 20
            anchors.rightMargin: 20
            anchors.bottomMargin: 8
            spacing: 8
            AppButton {
                text: qsTr("Don't Save")
                leftPadding: 16
                rightPadding: 16
                onClicked: { root.close(); root.discardChosen() }
            }
            Item { Layout.fillWidth: true }
            AppButton {
                text: qsTr("Cancel")
                leftPadding: 16
                rightPadding: 16
                onClicked: root.close()
            }
            AppButton {
                primary: true
                text: qsTr("Save")
                leftPadding: 20
                rightPadding: 20
                onClicked: { root.close(); root.saveChosen() }
            }
        }
    }

    background: Rectangle {
        color: Style.backgroundColor
        border.color: Style.headerColor
        radius: 8
    }
}
