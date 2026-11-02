import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// Every main solver of the registry, searchable by name, id, or tag, for choosing one
// directly. Internal mappings (icoFoam, pisoFoam) are marked as such.
ColumnLayout {
    id: root

    property string query: ""
    readonly property var shown: PhysicsSetup.solvers.filter(function(solver) {
        if (solver.role !== "main")
            return false
        const words = root.query.toLowerCase().split(/\s+/).filter(function(word) { return word !== "" })
        var text = (solver.id + " " + solver.displayName + " " + solver.family + " " + solver.algorithm).toLowerCase()
        for (const facet in solver.tags) {
            for (const tag of solver.tags[facet])
                text += " " + tag + " " + PhysicsText.label(tag).toLowerCase()
        }
        return words.every(function(word) { return text.indexOf(word) >= 0 })
    })

    spacing: 6

    TextField {
        Layout.fillWidth: true
        implicitHeight: 28
        font.pixelSize: 11
        placeholderText: qsTr("Search solvers: transient, vof, heat…")
        text: root.query
        onTextEdited: root.query = text
        background: Rectangle { radius: 4; color: Style.fieldColor; border.color: parent.activeFocus ? Style.highlightColor : Style.handleColor }
    }
    Text {
        Layout.fillWidth: true
        text: qsTr("%n solver(s)", "", root.shown.length)
        color: Style.mutedText
        font.pixelSize: 10
    }
    Repeater {
        model: root.shown
        Rectangle {
            id: row
            required property var modelData
            readonly property bool current: PhysicsSetup.solver === modelData.id
            Layout.fillWidth: true
            implicitHeight: rowColumn.implicitHeight + 12
            radius: 4
            color: current ? Style.accentBackground : rowHover.hovered ? Style.hoverColor : "transparent"
            border.color: current ? Style.highlightColor : Style.handleColor
            HoverHandler { id: rowHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: PhysicsSetup.setSolver(row.modelData.id) }
            ColumnLayout {
                id: rowColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                spacing: 1
                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        Layout.fillWidth: true
                        text: row.modelData.id
                        color: row.current ? Style.accentText : Style.white
                        font.pixelSize: 11
                        font.bold: true
                        font.family: "monospace"
                        elide: Text.ElideRight
                    }
                    Text {
                        visible: row.modelData.hidden || row.modelData.tier > 1
                        text: row.modelData.hidden ? qsTr("internal") : qsTr("tier %1").arg(row.modelData.tier)
                        color: Style.mutedText
                        font.pixelSize: 9
                    }
                }
                Text {
                    Layout.fillWidth: true
                    text: row.modelData.displayName
                    color: Style.textColor
                    font.pixelSize: 10
                    elide: Text.ElideRight
                }
            }
        }
    }
}
