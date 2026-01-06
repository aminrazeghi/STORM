import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

Rectangle {
    SplitView.preferredWidth: 200
    SplitView.minimumWidth: 150
    SplitView.maximumWidth: 400
    color: Style.backgroundColor

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10

        Text {
            text: "Properties"
            font.bold: true
            font.pixelSize: 12
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            Column {
                width: parent.width
                spacing: 5

                Text {
                    text: "Panel content will be added here"
                    color: Style.textColor
                    font.pixelSize: 11
                }
            }
        }
    }
}
