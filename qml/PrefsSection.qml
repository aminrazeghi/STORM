import QtQuick
import QtQuick.Controls.impl
import QtQuick.Layouts
import "."

// A section of a Preferences page: a title in capitals with a rule to the right, which
// folds it, an optional chip (a count), and its settings below. Shown on its own page, or
// wherever a search finds it (`prefs.sectionShown`), then with its page's name.
ColumnLayout {
    id: root

    required property var prefs
    property string page
    property string title
    property string chip
    property bool folded: false
    default property alias content: body.data

    readonly property bool searching: prefs.query.trim() !== ""
    visible: prefs.sectionShown(page, title)
    spacing: 0

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 18
        spacing: 8
        IconImage {
            sourceSize: Qt.size(14, 14)
            source: "../icons/pref-chevron.svg"
            color: Style.textColor
            rotation: root.folded ? -90 : 0
        }
        Text {
            text: root.title.toUpperCase()
            color: Style.textColor
            font.pixelSize: 11
            font.bold: true
            font.letterSpacing: 1
        }
        Rectangle {
            visible: root.searching
            radius: 9
            implicitHeight: 18
            implicitWidth: pageName.implicitWidth + 14
            color: Style.accentBackground
            Text { id: pageName; anchors.centerIn: parent; text: root.prefs.pageTitle(root.page); color: Style.accentText; font.pixelSize: 10 }
        }
        Rectangle {
            visible: root.chip !== ""
            radius: 9
            implicitHeight: 18
            implicitWidth: chipText.implicitWidth + 14
            color: Style.hoverColor
            Text { id: chipText; anchors.centerIn: parent; text: root.chip; color: Style.textColor; font.pixelSize: 10 }
        }
        Rectangle { Layout.fillWidth: true; Layout.leftMargin: 6; implicitHeight: 1; color: Style.handleColor }
        TapHandler { onTapped: root.folded = !root.folded }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }
    ColumnLayout {
        id: body
        Layout.fillWidth: true
        Layout.topMargin: 14
        visible: !root.folded
        spacing: 10
    }
}
