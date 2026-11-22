import QtQuick
import QtQuick.Controls
import "."

// The Meshing tab's method, and a menu to choose another. Its width does not follow the
// name, so the tools after it stay where they are.
ToolButton {
    id: root

    // The current method's id, and every method as {id, label, available, why}
    property string method: ""
    property var methods: []
    signal chosen(string method)

    readonly property var current: methods.find(function(entry) { return entry.id === root.method })

    implicitWidth: 124
    implicitHeight: 50
    padding: 0
    opacity: enabled ? 1 : 0.4
    ToolTip.text: (current ? current.summary + "\n\n" : "") + qsTr("The sections under Set Up, Optional, and Advanced are this method's.")
    ToolTip.visible: hovered && !menu.visible
    ToolTip.delay: 500
    onClicked: menu.popup(0, height)

    contentItem: Column {
        spacing: 4
        topPadding: 8
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Method")
            color: Style.mutedText
            font.pixelSize: 10
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            width: root.width - 8
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: (root.current ? root.current.label : qsTr("None")) + "  ▾"
            color: Style.accentText
            font.pixelSize: 12
            font.bold: true
        }
    }
    background: Rectangle {
        radius: 4
        color: root.hovered || menu.visible ? Style.hoverColor : Style.accentBackground
        border.color: Style.handleColor
    }

    Menu {
        id: menu
        palette.window: Style.panelColor
        palette.base: Style.panelColor
        palette.button: Style.panelColor
        palette.text: Style.textColor
        palette.windowText: Style.textColor
        palette.buttonText: Style.textColor
        palette.highlight: Style.highlightColor
        palette.highlightedText: "#ffffff"
        palette.mid: Style.headerColor

        Instantiator {
            model: root.methods
            delegate: MenuItem {
                required property var modelData
                text: modelData.label
                checkable: true
                checked: modelData.id === root.method
                enabled: modelData.available
                ToolTip.text: modelData.why !== "" ? modelData.why : modelData.summary
                ToolTip.visible: hovered
                ToolTip.delay: 300
                // Checking is the method's to show: it changes only if the switch happens
                onTriggered: {
                    checked = Qt.binding(function() { return modelData.id === root.method })
                    if (modelData.id !== root.method)
                        root.chosen(modelData.id)
                }
            }
            onObjectAdded: function(index, object) { menu.insertItem(index, object) }
            onObjectRemoved: function(index, object) { menu.removeItem(object) }
        }
    }
}
