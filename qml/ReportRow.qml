import QtQuick
import QtQuick.Layouts
import "."

// A line of a report table: what, its value, and optionally a limit and whether it passed
Rectangle {
    id: root

    required property string label
    property string value: ""
    property string limit: ""
    // "", "ok", "warning", or "failed"
    property string status: ""
    property bool header: false
    property bool striped: false
    property bool showsLimit: false
    property bool showsStatus: showsLimit
    property int limitWidth: 40
    property int indent: 0

    readonly property color statusColor: status === "failed" ? Style.errorColor
                                       : status === "warning" ? Style.warningColor : Style.successColor

    Layout.fillWidth: true
    implicitHeight: header ? 22 : 24
    color: header ? Style.panelAltColor : striped ? Qt.rgba(Style.panelAltColor.r, Style.panelAltColor.g, Style.panelAltColor.b, 0.55) : "transparent"
    radius: header ? 3 : 0

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8 + root.indent
        anchors.rightMargin: 8
        spacing: 6

        Text {
            Layout.fillWidth: true
            text: root.label
            elide: Text.ElideRight
            font.pixelSize: root.header ? 9 : 11
            font.bold: root.header
            color: root.header ? Style.mutedText : root.indent > 0 ? Style.mutedText : Style.textColor
        }
        Text {
            text: root.value
            horizontalAlignment: Text.AlignRight
            Layout.preferredWidth: 72
            elide: Text.ElideLeft
            font.pixelSize: root.header ? 9 : 11
            font.bold: root.header
            font.family: root.header ? Qt.application.font.family : "monospace"
            color: root.header ? Style.mutedText : root.status === "failed" || root.status === "warning" ? root.statusColor : Style.white
        }
        Text {
            visible: root.showsLimit
            text: root.limit
            horizontalAlignment: Text.AlignRight
            Layout.preferredWidth: root.limitWidth
            elide: Text.ElideLeft
            font.pixelSize: root.header ? 9 : root.limitWidth > 40 ? 11 : 10
            font.bold: root.header
            font.family: root.header || root.limitWidth <= 40 ? Qt.application.font.family : "monospace"
            color: root.header || root.limitWidth <= 40 ? Style.mutedText : Style.white
        }
        Item {
            visible: root.showsStatus
            implicitWidth: 12
            implicitHeight: 12
            Rectangle {
                anchors.centerIn: parent
                visible: root.status !== ""
                width: 8
                height: 8
                radius: 4
                color: root.statusColor
            }
        }
    }
}
