import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Results
import "."

// The saved times of a run, at the top of the 3D view while Postprocessing shows: the
// first, previous, next, and last time, play and pause, and any time from a list. The
// time is ResultsSettings.time, which the Postprocessing panel draws, so both follow it.
// Playing moves on once the view has shown a time, at most a few times a second, and
// with Loop on goes back to the first time after the last, until paused.
Rectangle {
    id: root

    required property var viewport

    readonly property var times: Results.times
    // The time shown: the latest while none is chosen
    readonly property int index: {
        if (times.length === 0)
            return -1
        const at = times.indexOf(ResultsSettings.time)
        return at >= 0 ? at : times.length - 1
    }
    property bool playing: false
    // Export Animation was asked for
    signal exportRequested()
    // Waiting for the view to show the time asked for before moving on
    property bool waiting: false

    function show(at) {
        if (times.length === 0)
            return
        ResultsSettings.time = times[Math.max(0, Math.min(times.length - 1, at))]
    }
    function step() {
        if (index >= times.length - 1 && !ResultsSettings.loop) {
            playing = false
            return
        }
        waiting = true
        show(index >= times.length - 1 ? 0 : index + 1)
    }
    function togglePlay() {
        if (playing) {
            playing = false
            return
        }
        // From the start again when at the end; waiting for it only if it is a new time
        waiting = index >= times.length - 1
        if (waiting)
            show(0)
        playing = true
    }
    onVisibleChanged: if (!visible) playing = false
    onTimesChanged: if (times.length < 2) playing = false

    width: row.implicitWidth + 12
    height: 40
    radius: 10
    color: Style.viewTray
    border.color: Style.viewTrayBorder

    Timer {
        interval: 400
        repeat: true
        running: root.playing
        onTriggered: if (!root.waiting) root.step()
    }
    Connections {
        target: root.viewport
        function onResultsShown() { root.waiting = false }
        // A time it cannot draw (no such field then) is passed, as the panel says why
        function onResultsFailed() { root.waiting = false }
    }

    RowLayout {
        id: row
        anchors.centerIn: parent
        spacing: 2

        TrayButton {
            icon.source: "../icons/time-first.svg"
            tip: qsTr("First time")
            enabled: root.index > 0
            onClicked: { root.playing = false; root.show(0) }
        }
        TrayButton {
            icon.source: "../icons/time-previous.svg"
            tip: qsTr("Previous time")
            enabled: root.index > 0
            onClicked: { root.playing = false; root.show(root.index - 1) }
        }
        TrayButton {
            icon.source: root.playing ? "../icons/time-pause.svg" : "../icons/time-play.svg"
            tip: root.playing ? qsTr("Pause") : qsTr("Play through the saved times")
            active: root.playing
            enabled: root.times.length > 1
            onClicked: root.togglePlay()
        }
        TrayButton {
            icon.source: "../icons/time-next.svg"
            tip: qsTr("Next time")
            enabled: root.index >= 0 && root.index < root.times.length - 1
            onClicked: { root.playing = false; root.show(root.index + 1) }
        }
        TrayButton {
            icon.source: "../icons/time-last.svg"
            tip: qsTr("Latest time")
            enabled: root.index >= 0 && root.index < root.times.length - 1
            onClicked: { root.playing = false; root.show(root.times.length - 1) }
        }
        TrayButton {
            icon.source: "../icons/time-loop.svg"
            tip: ResultsSettings.loop ? qsTr("Loop: on, playing goes back to the first time after the last")
                                      : qsTr("Loop: off, playing stops at the last time")
            active: ResultsSettings.loop
            onClicked: ResultsSettings.loop = !ResultsSettings.loop
        }
        TrayButton {
            icon.source: "../icons/time-record.svg"
            tip: qsTr("Export an animation of the saved times")
            enabled: root.times.length > 1
            onClicked: { root.playing = false; root.exportRequested() }
        }
        Rectangle {
            Layout.alignment: Qt.AlignVCenter
            Layout.leftMargin: 4
            Layout.rightMargin: 4
            implicitWidth: 1
            implicitHeight: 22
            color: Style.viewTrayBorder
        }
        Text {
            text: qsTr("Time")
            color: Style.viewIcon
            font.pixelSize: 11
        }
        ComboBox {
            id: choice
            Layout.preferredWidth: 110
            implicitHeight: 28
            model: root.times
            currentIndex: root.index
            font.pixelSize: 11
            onActivated: function(at) { root.playing = false; root.show(at) }
            ToolTip.text: qsTr("Choose a saved time")
            ToolTip.visible: hovered && !popup.visible
            ToolTip.delay: 500
        }
        Text {
            Layout.leftMargin: 4
            Layout.rightMargin: 4
            text: root.times.length > 0 ? qsTr("%1 / %2").arg(root.index + 1).arg(root.times.length) : qsTr("No saved times")
            color: Style.viewIcon
            font.pixelSize: 11
        }
    }
}
