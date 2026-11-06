import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Modal error popup shared by the main window
Dialog {
    id: errorDialog
    property alias text: errorLabel.text
    title: qsTr("Error")
    // The same popup shows a notice under its own heading; errors go back to Error
    function notify(heading, message) {
        title = heading
        text = message
        open()
    }
    onClosed: title = qsTr("Error")
    modal: true
    anchors.centerIn: parent

    contentItem: ColumnLayout {
        spacing: 10
        Label {
            id: errorLabel
            color: Style.textColor
            wrapMode: Text.WordWrap
            Layout.preferredWidth: 300
        }
        Button {
            text: qsTr("OK")
            Layout.alignment: Qt.AlignRight
            contentItem: Text {
                text: parent.text
                font: parent.font
                color: Style.textColor
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            background: Rectangle {
                color: parent.down ? Style.highlightColor : Style.panelColor
                radius: 4
            }
            onClicked: errorDialog.close()
        }
    }

    background: Rectangle {
        color: Style.backgroundColor
        border.color: Style.headerColor
        radius: 8
    }
}
