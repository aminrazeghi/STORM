import QtQuick
import QtQuick.Controls
import "."

// The line between groups of a ViewMenu
MenuSeparator {
    topPadding: 4
    bottomPadding: 4
    leftPadding: 6
    rightPadding: 6
    contentItem: Rectangle { implicitHeight: 1; color: Style.viewTrayBorder }
}
