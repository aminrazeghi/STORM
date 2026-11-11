import QtQuick
import QtQuick.Controls
import "."

// A menu of the 3D view: a rounded card in the view's colours, its rows ViewMenuItems,
// submenus included
Menu {
    id: root
    padding: 6
    overlap: 4
    delegate: ViewMenuItem {}

    background: Rectangle {
        implicitWidth: 264
        radius: 10
        color: Style.viewTray
        border.color: Style.viewTrayBorder
    }
}
