import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Monitors
import "."

// The Run tab's monitor graphs, on the right of the view: the residuals, then a graph per
// monitor, each folding on its own. Its header moves it (the grip, or anywhere on the
// title), its left and bottom edges and corner resize it, and ✕ hides it; Main keeps
// where it is and its size for the session. Until resized it is as tall as its graphs.
FloatingPanel {
    id: root

    // Monitor name ("" for the residuals) → folded, and "<monitor>/<curve>" → shown
    property var collapsed: ({})
    property var curveChoices: ({})
    signal collapseChanged(string name, bool folded)
    signal curveChoiceChanged(string key, bool shown)
    signal allCollapsed(bool folded)
    signal moved(real dx, real dy)
    signal resizedLeft(real delta)
    signal resizedBottom(real delta)
    signal closeRequested()

    readonly property var names: Monitors.names
    // As tall as its graphs, so it floats over the view rather than reaching the console;
    // Main caps it there, and a size the user dragged replaces it
    readonly property real fittedHeight: 2 + 32 + graphsColumn.implicitHeight
    readonly property bool allFolded: collapsed[""] === true && names.every(function(name) { return root.collapsed[name] === true })
    function choicesOf(name) {
        const choices = {}
        const prefix = name + "/"
        for (const key in curveChoices) {
            if (key.startsWith(prefix))
                choices[key.slice(prefix.length)] = curveChoices[key]
        }
        return choices
    }

    clip: true

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 1
        spacing: 0

        // The header: it moves the panel
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 32
            color: Style.headerColor
            radius: 6
            MouseArea {
                id: drag
                anchors.fill: parent
                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                preventStealing: true
                property point last
                onPressed: function(mouse) { last = mapToItem(null, mouse.x, mouse.y) }
                onPositionChanged: function(mouse) {
                    const now = mapToItem(null, mouse.x, mouse.y)
                    root.moved(now.x - last.x, now.y - last.y)
                    last = now
                }
            }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 4
                spacing: 6
                Text {
                    text: "⠿"
                    color: Style.mutedText
                    font.pixelSize: 14
                    ToolTip.text: qsTr("Drag to move")
                }
                Text {
                    text: qsTr("Monitor Graphs")
                    color: Style.white
                    font.pixelSize: 12
                    font.bold: true
                }
                Text {
                    Layout.fillWidth: true
                    text: qsTr("%n monitor(s)", "", root.names.length)
                    color: Style.mutedText
                    font.pixelSize: 10
                    elide: Text.ElideRight
                }
                ToolButton {
                    implicitHeight: 24
                    text: root.allFolded ? qsTr("Expand All") : qsTr("Collapse All")
                    font.pixelSize: 10
                    onClicked: root.allCollapsed(!root.allFolded)
                    background: Rectangle { radius: 4; color: parent.hovered ? Style.hoverColor : "transparent" }
                }
                ToolButton {
                    implicitWidth: 24
                    implicitHeight: 24
                    ToolTip.text: qsTr("Hide the graphs (Graphs in the ribbon shows them)")
                    ToolTip.visible: hovered
                    ToolTip.delay: 400
                    onClicked: root.closeRequested()
                    contentItem: Text { text: "✕"; font.pixelSize: 11; color: Style.textColor; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                    background: Rectangle { radius: 4; color: parent.hovered ? Style.hoverColor : "transparent" }
                }
            }
        }

        ScrollView {
            id: scroll
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: availableWidth

            ColumnLayout {
                id: graphsColumn
                width: scroll.availableWidth
                spacing: 8

                Item { implicitHeight: 2 }
                MonitorGraph {
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    Layout.rightMargin: 8
                    residuals: true
                    collapsed: root.collapsed[""] === true
                    curveChoices: root.choicesOf("")
                    onToggled: root.collapseChanged("", !collapsed)
                    onCurveToggled: function(curve, shown) { root.curveChoiceChanged("/" + curve, shown) }
                }
                Repeater {
                    model: root.names
                    MonitorGraph {
                        required property string modelData
                        Layout.fillWidth: true
                        Layout.leftMargin: 8
                        Layout.rightMargin: 8
                        name: modelData
                        collapsed: root.collapsed[modelData] === true
                        curveChoices: root.choicesOf(modelData)
                        onToggled: root.collapseChanged(modelData, !collapsed)
                        onCurveToggled: function(curve, shown) { root.curveChoiceChanged(modelData + "/" + curve, shown) }
                    }
                }
                Label {
                    Layout.fillWidth: true
                    Layout.margins: 8
                    visible: root.names.length === 0
                    wrapMode: Text.Wrap
                    font.pixelSize: 11
                    color: Style.mutedText
                    text: qsTr("Monitors you add in the Monitors section get a graph here, drawn as the solver runs.")
                }
                Item { implicitHeight: 4 }
            }
        }
    }

    // Resizing: the left edge, the bottom edge, and the corner between them
    PanelResizeHandle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.leftMargin: -3
        anchors.topMargin: 32
        width: 6
        onDragged: function(delta) { root.resizedLeft(delta) }
    }
    PanelResizeHandle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: -3
        height: 6
        vertical: true
        onDragged: function(delta) { root.resizedBottom(delta) }
    }
    MouseArea {
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.leftMargin: -3
        anchors.bottomMargin: -3
        width: 12
        height: 12
        cursorShape: Qt.SizeBDiagCursor
        preventStealing: true
        property point last
        onPressed: function(mouse) { last = mapToItem(null, mouse.x, mouse.y) }
        onPositionChanged: function(mouse) {
            const now = mapToItem(null, mouse.x, mouse.y)
            root.resizedLeft(now.x - last.x)
            root.resizedBottom(now.y - last.y)
            last = now
        }
    }
}
