import QtQuick
import QtQuick.Controls
import "."

// Finds a ribbon command by name, in any tab
TextField {
    id: root

    required property var commands
    signal chosen(var command)

    readonly property var matches: {
        const wanted = text.trim().toLowerCase()
        return wanted === "" ? [] : commands.filter(function(command) {
            return command.enabled !== false && (command.tabLabel + " " + command.label).toLowerCase().indexOf(wanted) >= 0
        })
    }
    function choose(command) {
        text = ""
        chosen(command)
    }

    implicitHeight: 25
    font.pixelSize: 11
    color: Style.white
    selectByMouse: true
    leftPadding: 8
    rightPadding: 8
    topPadding: 2
    bottomPadding: 2
    placeholderText: qsTr("Search commands…")
    placeholderTextColor: Style.mutedText
    background: Rectangle {
        radius: 4
        color: Style.fieldColor
        border.color: root.activeFocus ? Style.highlightColor : Style.handleColor
    }
    onAccepted: if (matches.length > 0) choose(matches[0])
    Keys.onEscapePressed: text = ""

    Popup {
        y: root.height + 2
        width: Math.max(root.width, 240)
        padding: 4
        visible: root.activeFocus && root.matches.length > 0
        closePolicy: Popup.NoAutoClose
        background: Rectangle { color: Style.panelColor; border.color: Style.handleColor; radius: 4 }
        contentItem: Column {
            Repeater {
                model: root.matches
                ItemDelegate {
                    required property var modelData
                    width: parent.width
                    height: 26
                    padding: 4
                    hoverEnabled: true
                    contentItem: Text {
                        text: parent.modelData.tabLabel + "  /  " + parent.modelData.label
                        color: Style.white
                        font.pixelSize: 11
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle { radius: 3; color: parent.hovered ? Style.hoverColor : "transparent" }
                    onClicked: root.choose(modelData)
                }
            }
        }
    }
}
