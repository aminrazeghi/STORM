import QtQuick
import QtQuick.Layouts
import "."

Text {
    required property string title

    Layout.fillWidth: true
    Layout.topMargin: 4
    text: title.toUpperCase()
    color: Style.mutedText
    font.pixelSize: 10
    font.bold: true
    font.letterSpacing: 0.7
    elide: Text.ElideRight
}
