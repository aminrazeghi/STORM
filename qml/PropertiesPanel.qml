import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

Rectangle {
    color: Style.backgroundColor

    property string currentTab: ""

    readonly property var tabTitles: ({
        "general":    "General",
        "models":     "Models",
        "materials":  "Materials",
        "boundaries": "Boundary Conditions",
    })

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            height: 32
            color: Style.headerColor

            Text {
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.leftMargin: 12
                text: currentTab !== "" ? (tabTitles[currentTab] ?? currentTab) : "Properties"
                font.bold: true
                font.pixelSize: 12
                color: Style.white
            }
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            Text {
                padding: 12
                text: currentTab !== ""
                    ? (tabTitles[currentTab] ?? currentTab) + " panel coming soon"
                    : "Select a section from the dock"
                color: Style.textColor
                font.pixelSize: 11
                wrapMode: Text.Wrap
            }
        }
    }
}
