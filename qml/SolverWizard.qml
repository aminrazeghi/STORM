import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// One question a slide about the physics, each offering only the answers some solver
// still supports, then the solver or solvers they lead to. A question with one
// possible answer is not asked.
ColumnLayout {
    id: root

    // facet → the tag chosen, or null for "not sure"
    property var answers: ({})
    // facet ids, in the order answered
    property var history: []
    signal solverChosen(string id)

    function selection() {
        var chosen = {}
        for (const facet in answers) {
            if (answers[facet] !== null)
                chosen[facet] = answers[facet]
        }
        return chosen
    }
    function answer(facet, tag) {
        var next = Object.assign({}, answers)
        next[facet] = tag
        history = history.concat([facet])
        answers = next
    }
    // Back to before the answer at this point of the history
    function rewind(index) {
        var next = Object.assign({}, answers)
        for (const facet of history.slice(index))
            delete next[facet]
        history = history.slice(0, index)
        answers = next
    }
    function restart() { rewind(0) }
    function solverById(id) {
        return PhysicsSetup.solvers.find(function(solver) { return solver.id === id })
    }

    // The next question: {id, options}, or null once nothing is left to ask
    readonly property var current: {
        const chosen = selection()
        for (const facet of PhysicsSetup.facets) {
            if (answers.hasOwnProperty(facet.id))
                continue
            const options = PhysicsSetup.availableTagValues(facet.id, chosen)
            if (options.length > 1)
                return { id: facet.id, options: options }
        }
        return null
    }
    readonly property var result: current ? null : PhysicsSetup.resolveSolver(selection())
    readonly property var suggested: !result ? [] : result.solver ? [result.solver] : result.candidates

    onCurrentChanged: slideIn.restart()

    spacing: 8

    // What has been answered; a chip goes back to that question
    Flow {
        Layout.fillWidth: true
        visible: root.history.length > 0
        spacing: 4
        Repeater {
            model: root.history
            Rectangle {
                id: crumb
                required property string modelData
                required property int index
                implicitWidth: crumbText.implicitWidth + 14
                implicitHeight: 20
                radius: 10
                color: crumbHover.hovered ? Style.hoverColor : Style.accentBackground
                ToolTip.text: qsTr("Change this answer")
                ToolTip.visible: crumbHover.hovered
                ToolTip.delay: 400
                Text {
                    id: crumbText
                    anchors.centerIn: parent
                    text: root.answers[crumb.modelData] === null || root.answers[crumb.modelData] === undefined
                          ? qsTr("Any %1").arg(crumb.modelData) : PhysicsText.label(root.answers[crumb.modelData])
                    font.pixelSize: 10
                    color: Style.accentText
                }
                HoverHandler { id: crumbHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: root.rewind(crumb.index) }
            }
        }
    }

    Item {
        id: slide
        Layout.fillWidth: true
        implicitHeight: slideColumn.implicitHeight

        ParallelAnimation {
            id: slideIn
            NumberAnimation { target: slide; property: "x"; from: 28; to: 0; duration: 180; easing.type: Easing.OutCubic }
            NumberAnimation { target: slide; property: "opacity"; from: 0; to: 1; duration: 180 }
        }

        ColumnLayout {
            id: slideColumn
            width: parent.width
            spacing: 6

            // ── A question ──
            Text {
                Layout.fillWidth: true
                visible: root.current !== null
                text: qsTr("QUESTION %1").arg(root.history.length + 1)
                color: Style.mutedText
                font.pixelSize: 10
                font.bold: true
                font.letterSpacing: 0.7
            }
            Text {
                Layout.fillWidth: true
                visible: root.current !== null
                text: root.current ? PhysicsText.questions[root.current.id] || root.current.id : ""
                color: Style.white
                font.pixelSize: 14
                font.bold: true
                wrapMode: Text.Wrap
            }
            Repeater {
                model: root.current ? root.current.options : []
                TagOption {
                    required property string modelData
                    tag: modelData
                    onChosen: root.answer(root.current.id, modelData)
                }
            }

            // ── What it leads to ──
            Text {
                Layout.fillWidth: true
                visible: root.current === null
                text: root.suggested.length === 1 ? qsTr("SUGGESTED SOLVER") : qsTr("SUGGESTED SOLVERS")
                color: Style.mutedText
                font.pixelSize: 10
                font.bold: true
                font.letterSpacing: 0.7
            }
            Text {
                Layout.fillWidth: true
                visible: root.current === null && root.suggested.length !== 1
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: Style.textColor
                text: root.suggested.length === 0 ? qsTr("No solver supports all of these. Change an answer above.")
                                                  : qsTr("These all fit your answers. Answer \"Any\" questions to narrow them, or choose one.")
            }
            Repeater {
                model: root.current === null ? root.suggested : []
                SolverCard {
                    required property string modelData
                    solver: root.solverById(modelData) || ({ id: modelData })
                    current: PhysicsSetup.solver === modelData
                    onUseRequested: {
                        PhysicsSetup.setSolver(modelData)
                        root.solverChosen(modelData)
                        // Ready to find another; the chosen one shows above
                        root.restart()
                    }
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        AppButton {
            Layout.fillWidth: true
            text: qsTr("Back")
            enabled: root.history.length > 0
            onClicked: root.rewind(root.history.length - 1)
        }
        AppButton {
            Layout.fillWidth: true
            visible: root.current !== null
            text: qsTr("Not sure")
            onClicked: root.answer(root.current.id, null)
        }
        AppButton {
            Layout.fillWidth: true
            visible: root.current === null
            text: qsTr("Start over")
            onClicked: root.restart()
        }
    }
}
