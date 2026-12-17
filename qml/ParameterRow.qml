import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// One parameter in the Parameters window: its star (a key parameter), name, expression,
// value, unit, comment, and what uses it. Each field reports its edit as it is left.
Rectangle {
    id: root

    // {name, expression, unit, comment, key}, and what the window worked out of it:
    // {value, error, unitWarning}
    property var row: ({})
    property var result: ({})
    property var users: []
    // The columns' widths, shared with the header
    property var columns: []
    property bool chosen: false
    signal changed(string field, var value)
    signal removeRequested()
    signal chooseRequested()
    signal userChosen(var user)

    function formatted(number) {
        if (number === undefined || number === null)
            return "—"
        const magnitude = Math.abs(number)
        if (magnitude !== 0 && (magnitude < 1e-3 || magnitude >= 1e7))
            return Number(number.toPrecision(6)).toExponential().replace("e+", "e")
        return String(Number(number.toPrecision(7)))
    }

    implicitHeight: 30
    color: chosen ? Style.accentBackground : (hover.hovered ? Style.hoverColor : "transparent")
    radius: 3
    HoverHandler { id: hover }
    TapHandler { onTapped: root.chooseRequested() }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 4
        anchors.rightMargin: 4
        spacing: 6

        // ★: a key parameter, listed first and in the project tree
        Text {
            Layout.preferredWidth: root.columns[0]
            horizontalAlignment: Text.AlignHCenter
            text: root.row.key ? "★" : "☆"
            font.pixelSize: 14
            color: root.row.key ? Style.warningColor : Style.mutedText
            TapHandler { onTapped: root.changed("key", !root.row.key) }
            HoverHandler { cursorShape: Qt.PointingHandCursor }
        }
        ParameterCell {
            Layout.preferredWidth: root.columns[1]
            value: root.row.name || ""
            monospace: true
            placeholder: qsTr("name")
            invalid: root.result.nameError === true
            onCommitted: function(text) { root.changed("name", text) }
        }
        ParameterCell {
            Layout.preferredWidth: root.columns[2]
            value: root.row.expression || ""
            monospace: true
            completes: true
            placeholder: qsTr("number or expression")
            invalid: !!root.result.error
            onCommitted: function(text) { root.changed("expression", text) }
        }
        Label {
            Layout.preferredWidth: root.columns[3]
            text: root.result.error ? "⚠" : root.formatted(root.result.value)
            color: root.result.error ? Style.errorColor : (root.result.unitWarning ? Style.warningColor : Style.white)
            font.pixelSize: 11
            font.family: "monospace"
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignRight
            ToolTip.text: root.result.error || root.result.unitWarning || ""
            ToolTip.visible: valueHover.hovered && ToolTip.text !== ""
            ToolTip.delay: 300
            HoverHandler { id: valueHover }
        }
        ParameterCell {
            Layout.preferredWidth: root.columns[4]
            value: root.row.unit || ""
            placeholder: "—"
            onCommitted: function(text) { root.changed("unit", text) }
        }
        ParameterCell {
            Layout.fillWidth: true
            Layout.preferredWidth: root.columns[5]
            value: root.row.comment || ""
            placeholder: ""
            onCommitted: function(text) { root.changed("comment", text) }
        }
        // What uses it: the count, the list on a click
        Label {
            Layout.preferredWidth: root.columns[6]
            text: root.users.length === 0 ? qsTr("unused") : (root.users.length === 1 ? qsTr("1 use") : qsTr("%1 uses").arg(root.users.length))
            color: root.users.length === 0 ? Style.mutedText : Style.lightBlue
            font.pixelSize: 11
            font.underline: root.users.length > 0 && usesHover.hovered
            HoverHandler { id: usesHover; cursorShape: root.users.length > 0 ? Qt.PointingHandCursor : Qt.ArrowCursor }
            TapHandler { enabled: root.users.length > 0; onTapped: usesMenu.popup() }
            Menu {
                id: usesMenu
                Repeater {
                    model: root.users
                    MenuItem {
                        required property var modelData
                        text: modelData.label
                        onTriggered: root.userChosen(modelData)
                    }
                }
            }
        }
        ToolButton {
            Layout.preferredWidth: root.columns[7]
            implicitHeight: 24
            text: "✕"
            font.pixelSize: 11
            opacity: hover.hovered ? 1 : 0.35
            onClicked: root.removeRequested()
            ToolTip.text: root.users.length > 0 ? qsTr("Remove (what uses it then has an error until it is given another)") : qsTr("Remove")
            ToolTip.visible: hovered
            ToolTip.delay: 400
        }
    }
}
