import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import FluidDomain
import "."

// What the view shows of the Fluid Domain section, as fluidx's own box: the bodies, how
// opaque they are, their edges, the bodies left out, the plugs, the fluid (the regions kept),
// the other regions, and the gap fillers. Over the view at its top right while the section
// shows; folds to its header. For the session.
Rectangle {
    id: root

    property bool open: true
    readonly property var view: FluidDomain.view

    width: 190
    height: column.implicitHeight + 14
    radius: 10
    color: Style.viewTray
    border.color: Style.viewTrayBorder

    // Clicks here stay off the view
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: function(wheel) { wheel.accepted = true } }

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 7
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Text {
                Layout.fillWidth: true
                Layout.leftMargin: 3
                text: qsTr("VIEW")
                font.pixelSize: 10
                font.bold: true
                font.letterSpacing: 1
                color: "#8b93a3"
            }
            ToolButton {
                implicitWidth: 20
                implicitHeight: 18
                padding: 0
                onClicked: root.open = !root.open
                ToolTip.text: root.open ? qsTr("Fold") : qsTr("Unfold")
                ToolTip.visible: hovered
                ToolTip.delay: 500
                contentItem: Text {
                    text: root.open ? "▴" : "▾"
                    color: Style.viewIcon
                    font.pixelSize: 11
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle { radius: 4; color: parent.hovered ? Style.viewHover : "transparent" }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: root.open
            spacing: 0

            AppCheckBox {
                text: qsTr("Bodies")
                checked: root.view.bodies
                onToggled: FluidDomain.setViewOption("bodies", checked)
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.leftMargin: 22
                spacing: 4
                enabled: root.view.bodies
                opacity: enabled ? 1 : 0.5
                Text { text: qsTr("Opacity"); color: Style.viewIcon; font.pixelSize: 11 }
                Slider {
                    id: opacitySlider
                    Layout.fillWidth: true
                    from: 0.05
                    to: 1
                    value: root.view.bodyOpacity
                    onMoved: FluidDomain.setViewOption("bodyOpacity", value)
                }
                Text {
                    text: Math.round(opacitySlider.value * 100) + "%"
                    color: Style.viewIcon
                    font.pixelSize: 10
                    Layout.preferredWidth: 28
                }
            }
            AppCheckBox {
                text: qsTr("Edges")
                enabled: root.view.bodies
                checked: root.view.edges
                onToggled: FluidDomain.setViewOption("edges", checked)
            }
            AppCheckBox {
                text: qsTr("Excluded bodies")
                enabled: root.view.bodies
                checked: root.view.excluded
                onToggled: FluidDomain.setViewOption("excluded", checked)
            }
            AppCheckBox {
                text: qsTr("Plugs")
                checked: root.view.plugs
                onToggled: FluidDomain.setViewOption("plugs", checked)
            }
            AppCheckBox {
                text: qsTr("Fluid")
                checked: root.view.fluid
                onToggled: FluidDomain.setViewOption("fluid", checked)
            }
            AppCheckBox {
                text: qsTr("Other regions")
                checked: root.view.otherRegions
                onToggled: FluidDomain.setViewOption("otherRegions", checked)
            }
            AppCheckBox {
                text: qsTr("Gap fillers")
                checked: root.view.fillers
                onToggled: FluidDomain.setViewOption("fillers", checked)
            }
            // The options above can leave the view empty: say so, rather than a blank view
            Text {
                Layout.fillWidth: true
                Layout.topMargin: 4
                Layout.leftMargin: 3
                visible: root.view.empty === true
                text: FluidDomain.hasResult
                      ? qsTr("Nothing is drawn: bodies and plugs are hidden, and no fluid region was found.")
                      : qsTr("Nothing is drawn: bodies and plugs are hidden.")
                wrapMode: Text.WordWrap
                color: Style.warningColor
                font.pixelSize: 10
            }
            AppButton {
                Layout.fillWidth: true
                Layout.topMargin: 4
                visible: root.view.empty === true
                text: qsTr("Show Bodies and Plugs")
                onClicked: {
                    FluidDomain.setViewOption("bodies", true)
                    FluidDomain.setViewOption("plugs", true)
                }
            }
        }
    }
}
