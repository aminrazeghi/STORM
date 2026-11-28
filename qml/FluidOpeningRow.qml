import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FluidDomain
import "."

// One opening of the part: plugged or left open, what it is, and where; clicking it
// shows it in the view
Rectangle {
    id: root

    required property var opening
    readonly property bool highlighted: FluidDomain.highlightedOpening === opening.id

    implicitHeight: column.implicitHeight + 4
    radius: 4
    color: highlighted ? Style.hoverColor : "transparent"

    TapHandler {
        onTapped: {
            if (root.opening.user)
                FluidDomain.selectedPlug = root.opening.userIndex
            FluidDomain.highlightedOpening = root.highlighted ? -1 : root.opening.id
        }
    }

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            AppCheckBox {
                checked: root.opening.enabled
                enabled: !FluidDomain.busy
                ToolTip.text: root.opening.user ? qsTr("Unticking removes your plug") : qsTr("Plugged: part of the flow")
                ToolTip.visible: hovered
                ToolTip.delay: 500
                onToggled: FluidDomain.setOpeningEnabled(root.opening.id, checked)
            }
            Label {
                text: "#" + root.opening.id
                color: Style.white
                font.pixelSize: 11
                font.bold: true
                Layout.preferredWidth: 30
            }
            Label {
                Layout.fillWidth: true
                text: root.opening.shape === "box"
                      ? qsTr("box %1 × %2 mm").arg(Number(root.opening.width.toFixed(2))).arg(Number(root.opening.height.toFixed(2)))
                      : qsTr("r %1 mm").arg(Number(root.opening.radius.toFixed(2)))
                color: Style.textColor
                font.pixelSize: 11
                elide: Text.ElideRight
            }
            FluidTag { visible: root.opening.user; text: qsTr("your plug"); tint: "#d050d0" }
            FluidTag { visible: root.opening.through === true; text: qsTr("through"); tint: Style.warningColor }
            FluidTag { visible: root.opening.leaking === true; text: qsTr("leak"); tint: Style.errorColor }
        }
        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 22
            visible: !root.opening.user || root.opening.regions.length > 0
            text: (root.opening.user ? "" : root.opening.body) + (root.opening.regions.length > 0 ? qsTr("  · region %1").arg(root.opening.regions.join(", ")) : "")
            color: Style.mutedText
            font.pixelSize: 10
            elide: Text.ElideRight
        }
    }
}
