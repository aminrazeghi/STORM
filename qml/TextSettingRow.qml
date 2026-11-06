import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// A labelled text, reported when the field is left or Enter is pressed
RowLayout {
    id: root

    property string label: ""
    property string hint: ""
    property string value: ""
    property string placeholder: ""
    signal edited(string value)

    spacing: 4

    Label {
        Layout.fillWidth: true
        text: root.label
        font.pixelSize: 11
        color: Style.textColor
        elide: Text.ElideRight
    }
    TextField {
        id: field
        Layout.preferredWidth: 120
        implicitHeight: 26
        leftPadding: 6
        rightPadding: 6
        topPadding: 2
        bottomPadding: 2
        font.pixelSize: 11
        color: Style.white
        selectByMouse: true
        placeholderText: root.placeholder
        ToolTip.text: root.hint
        ToolTip.visible: hovered && root.hint !== ""
        ToolTip.delay: 500
        background: Rectangle { radius: 4; color: Style.fieldColor; border.color: field.activeFocus ? Style.highlightColor : Style.handleColor }

        // Another value replaces the text unless it is being typed
        Binding on text {
            value: root.value
            when: !field.activeFocus
        }
        onEditingFinished: {
            if (text.trim() !== root.value)
                root.edited(text.trim())
        }
    }
}
