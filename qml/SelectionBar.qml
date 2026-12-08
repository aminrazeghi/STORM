import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import CadGeometry
import "."

// Over the 3D view while something is selected: what it is, whether more lies under the
// spot clicked (click it again for the next), and Focus, Isolate, X-ray, and clear. Also
// says while things are isolated, with the way back.
Rectangle {
    id: root

    required property var viewport

    // The view's selection, and the Geometry tab's parts
    readonly property var keys: {
        const keys = viewport.selectedObjects.slice()
        for (const part of viewport.selectedParts)
            keys.push("part:" + viewport.selectedStl + "/" + part)
        return keys
    }
    readonly property bool isolating: viewport.isolatedObjects.length > 0
    visible: keys.length > 0 || isolating || viewport.xray

    // A key in words: "CPU_1 (component of Combined)"
    function labelOf(key) {
        const colon = key.indexOf(":")
        const kind = key.slice(0, colon)
        const rest = key.slice(colon + 1)
        const slash = rest.indexOf("/")
        if (kind === "body") {
            const id = rest.slice(0, slash)
            const index = Number(rest.slice(slash + 1))
            CadGeometry.modelsRead
            const bodies = CadGeometry.components(id)
            const name = index < bodies.length && bodies[index].name !== "" ? bodies[index].name : qsTr("Body %1").arg(index + 1)
            return qsTr("%1 · component of %2").arg(name).arg(id)
        }
        if (kind === "part")
            return qsTr("%1 · part of %2").arg(rest.slice(slash + 1)).arg(rest.slice(0, slash))
        if (kind === "patch")
            return slash > 0 ? qsTr("%1 · patch of region %2").arg(rest.slice(slash + 1)).arg(rest.slice(0, slash))
                             : qsTr("%1 · mesh patch").arg(rest)
        if (kind === "region")
            return qsTr("%1 · mesh region").arg(rest)
        if (kind === "cad")
            return qsTr("%1 · CAD").arg(rest)
        return qsTr("%1 · STL").arg(rest)
    }

    width: row.implicitWidth + 16
    height: 40
    radius: 10
    color: Style.viewTray
    border.color: Style.objectSelectionColor
    border.width: keys.length > 0 ? 1 : 0

    RowLayout {
        id: row
        anchors.centerIn: parent
        spacing: 4

        Rectangle {
            visible: root.keys.length > 0
            implicitWidth: 10
            implicitHeight: 10
            radius: 5
            color: Style.objectSelectionColor
        }
        ColumnLayout {
            spacing: 0
            Layout.maximumWidth: 380
            Text {
                Layout.maximumWidth: 380
                elide: Text.ElideMiddle
                text: root.keys.length === 0 ? (root.isolating ? qsTr("Isolated: %n object(s)", "", root.viewport.isolatedObjects.length) : qsTr("X-ray on"))
                      : root.keys.length === 1 ? root.labelOf(root.keys[0])
                      : qsTr("%n selected", "", root.keys.length)
                color: Style.viewText
                font.pixelSize: 12
                font.bold: root.keys.length > 0
            }
            Text {
                visible: text !== ""
                Layout.maximumWidth: 380
                elide: Text.ElideRight
                text: root.viewport.pickCount > 1 ? qsTr("%1 of %2 under the pointer · click the same spot for the next")
                                                    .arg(root.viewport.pickIndex + 1).arg(root.viewport.pickCount)
                      : root.keys.length > 0 && root.isolating ? qsTr("Isolated: %n object(s)", "", root.viewport.isolatedObjects.length)
                      : root.keys.length > 1 ? qsTr("Ctrl+click adds or removes")
                      : ""
                color: Style.mutedText
                font.pixelSize: 10
            }
        }
        Item { implicitWidth: 6 }
        TrayButton {
            icon.source: "../icons/view-focus.svg"
            tip: qsTr("Focus the camera on the selection (F)")
            enabled: root.keys.length > 0
            visible: root.keys.length > 0
            onClicked: root.viewport.focusObjects([])
        }
        TrayButton {
            icon.source: "../icons/view-isolate.svg"
            tip: root.isolating ? qsTr("End isolation: show everything its eye shows again (Shift+H)")
                                : qsTr("Isolate the selection: hide everything else for now (H)")
            active: root.isolating
            enabled: root.isolating || root.keys.length > 0
            onClicked: root.isolating ? root.viewport.endIsolation() : root.viewport.isolateObjects([])
        }
        TrayButton {
            icon.source: "../icons/view-xray.svg"
            tip: root.viewport.xray ? qsTr("X-ray off (X)") : qsTr("X-ray: ghost the rest so the selection shows through (X)")
            active: root.viewport.xray
            onClicked: root.viewport.setXray(!root.viewport.xray)
        }
        TrayButton {
            icon.source: "../icons/select-clear.svg"
            tip: qsTr("Clear the selection")
            visible: root.keys.length > 0
            onClicked: {
                root.viewport.clearObjectSelection()
                root.viewport.clearPartSelection()
            }
        }
    }
}
