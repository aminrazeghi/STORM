import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// A setting given by an expression, in the Parameters window's Expressions tab: where it
// is, its expression (edited in place), its value, and a link to its section
Rectangle {
    id: root

    // PhysicsSetup.expressionSettings' {key, path, pointer, label, expression, value, error, dormant}
    property var setting: ({})
    property var columns: []
    property string problem: ""
    signal goTo(string key)

    implicitHeight: 30
    radius: 3
    color: hover.hovered ? Style.hoverColor : "transparent"
    opacity: setting.dormant ? 0.55 : 1
    HoverHandler { id: hover }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 4
        spacing: 6

        Label {
            Layout.preferredWidth: root.columns[0]
            text: root.setting.label + (root.setting.dormant ? qsTr("  (not used by this solver)") : "")
            color: Style.white
            font.pixelSize: 11
            elide: Text.ElideMiddle
            ToolTip.text: root.setting.key || ""
            ToolTip.visible: labelHover.hovered
            ToolTip.delay: 500
            HoverHandler { id: labelHover }
        }
        ParameterCell {
            Layout.preferredWidth: root.columns[1]
            value: root.setting.expression || ""
            monospace: true
            completes: true
            invalid: !!root.setting.error || root.problem !== ""
            ToolTip.text: root.problem || root.setting.error || qsTr("A number alone gives the setting back its number")
            ToolTip.visible: hovered
            ToolTip.delay: 500
            onCommitted: function(text) {
                root.problem = PhysicsSetup.setValueExpression(root.setting.path, root.setting.pointer, text, "")
            }
        }
        Label {
            Layout.preferredWidth: root.columns[2]
            text: root.setting.error ? "⚠" : (root.setting.value === undefined || root.setting.value === null ? "—"
                                                : String(Number(Number(root.setting.value).toPrecision(7))))
            color: root.setting.error ? Style.errorColor : Style.white
            font.pixelSize: 11
            font.family: "monospace"
            horizontalAlignment: Text.AlignRight
        }
        Item { Layout.fillWidth: true }
        Label {
            text: qsTr("Show")
            color: Style.lightBlue
            font.pixelSize: 11
            font.underline: showHover.hovered
            HoverHandler { id: showHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: root.goTo(root.setting.key) }
        }
    }
}
