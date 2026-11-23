import QtQuick
import QtQuick.Layouts
import "."

// A solver: what it is for, its id, and its physics as chips
Rectangle {
    id: root

    // An entry of PhysicsSetup.solvers or solverInfo
    required property var solver
    property bool current: false
    property bool showsAction: true
    signal useRequested()

    readonly property var chips: {
        const tags = solver.tags || {}
        var list = []
        for (const facet of ["compressibility", "time", "phases", "energy", "gravity", "regions", "turbulence"]) {
            for (const tag of tags[facet] || [])
                list.push(PhysicsText.label(tag))
        }
        // What tells icoFoam, pisoFoam, and pimpleFoam apart besides turbulence
        if (solver.timeStep === "fixed")
            list.push(qsTr("Fixed time step"))
        else if (solver.timeStep === "adjustable")
            list.push(qsTr("Adjustable time step"))
        return list
    }

    Layout.fillWidth: true
    implicitHeight: column.implicitHeight + 20
    radius: 6
    color: current ? Style.accentBackground : Style.panelAltColor
    border.color: current ? Style.highlightColor : Style.handleColor

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 10
        spacing: 5
        Text {
            Layout.fillWidth: true
            text: root.solver.displayName || ""
            color: root.current ? Style.accentText : Style.white
            font.pixelSize: 12
            font.bold: true
            wrapMode: Text.Wrap
        }
        Text {
            text: (root.solver.id || "") + (root.solver.algorithm ? "  ·  " + (PhysicsText.algorithms[root.solver.algorithm] || root.solver.algorithm) : "")
            color: Style.mutedText
            font.pixelSize: 10
            font.family: "monospace"
        }
        ChipFlow { items: root.chips }
        AppButton {
            Layout.fillWidth: true
            visible: root.showsAction
            primary: !root.current
            enabled: !root.current
            text: root.current ? qsTr("Chosen") : qsTr("Use %1").arg(root.solver.id)
            onClicked: root.useRequested()
        }
    }
}
