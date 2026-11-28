import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import "."

// Suppresses an STL or a CAD item: left out of meshing, and so of the physics, and hidden
ColumnLayout {
    id: root

    property string geometryId: ""
    readonly property bool suppressed: ProjectManager.suppressed.indexOf(geometryId) >= 0

    Layout.fillWidth: true
    spacing: 2
    AppCheckBox {
        text: qsTr("Suppressed")
        checked: root.suppressed
        onToggled: ProjectManager.setSuppressed(root.geometryId, checked)
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.textColor
        text: root.suppressed ? qsTr("Left out of meshing and the physics, and hidden; its eye in the tree still shows it.")
                              : qsTr("Suppress it to leave it out of meshing and the physics.")
    }
}
