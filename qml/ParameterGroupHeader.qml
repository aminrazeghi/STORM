import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A group of the Parameters window's list, such as Key Parameters, with a note when
// it has nothing to show
ColumnLayout {
    id: root

    property string title: ""
    property string note: ""

    spacing: 2
    Label {
        Layout.leftMargin: 12
        Layout.topMargin: 10
        text: root.title
        color: Style.mutedText
        font.pixelSize: 10
        font.bold: true
        font.letterSpacing: 0.8
        font.capitalization: Font.AllUppercase
    }
    Label {
        Layout.fillWidth: true
        Layout.leftMargin: 12
        Layout.rightMargin: 12
        visible: root.note !== ""
        text: root.note
        color: Style.mutedText
        font.pixelSize: 11
        font.italic: true
        wrapMode: Text.Wrap
    }
}
