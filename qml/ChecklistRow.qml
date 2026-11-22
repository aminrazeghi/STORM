import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// One line of a checklist: a marker (✓, a step's number, ...), a title, and a sentence
// under it. Clickable, it shows an arrow and reports the click.
Rectangle {
    id: root

    property string marker: ""
    property color markerColor: Style.highlightColor
    property bool markerFilled: false
    property string title: ""
    property string detail: ""
    property color detailColor: Style.textColor
    property bool clickable: false
    signal clicked()

    implicitHeight: row.implicitHeight + 10
    radius: 4
    color: clickable && hover.hovered ? Style.hoverColor : "transparent"

    RowLayout {
        id: row
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        anchors.leftMargin: 4
        anchors.rightMargin: 4
        spacing: 8

        Rectangle {
            Layout.alignment: Qt.AlignTop
            Layout.topMargin: 1
            implicitWidth: 18
            implicitHeight: 18
            radius: 9
            color: root.markerFilled ? root.markerColor : "transparent"
            border.color: root.markerColor
            Text {
                anchors.centerIn: parent
                text: root.marker
                color: root.markerFilled ? Style.backgroundColor : root.markerColor
                font.pixelSize: 10
                font.bold: true
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 1
            Text {
                Layout.fillWidth: true
                text: root.title
                color: Style.white
                font.pixelSize: 11
                font.bold: true
                elide: Text.ElideRight
            }
            Text {
                Layout.fillWidth: true
                visible: text !== ""
                text: root.detail
                color: root.detailColor
                font.pixelSize: 10
                wrapMode: Text.Wrap
            }
        }
        Text {
            visible: root.clickable
            Layout.alignment: Qt.AlignVCenter
            text: "›"
            color: Style.mutedText
            font.pixelSize: 16
        }
    }
    HoverHandler { id: hover; enabled: root.clickable; cursorShape: Qt.PointingHandCursor }
    TapHandler { enabled: root.clickable; onTapped: root.clicked() }
}
