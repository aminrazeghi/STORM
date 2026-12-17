import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Animation
import AppConfig
import Results
import "."

// Postprocessing's Export Animation: shows each saved time in turn as the view draws it,
// grabs the view once drawn (the legend with it, not the panels), and saves the frames
// with their time in a corner (Animation.saveFrame); then a video of them where ffmpeg is
// found (Animation.encode). The project's animations/<field>-<n>/ keeps both.
Dialog {
    id: root
    modal: false
    parent: Overlay.overlay
    x: parent.width - width - 24
    y: 96
    width: 380
    title: qsTr("Export Animation")
    closePolicy: Popup.NoAutoClose

    required property var viewport
    // What the frames show, for the folder's name
    property string name: "animation"

    property int every: 1
    property real fps: 10
    property bool labelTime: true

    // While exporting: the times to draw, the one being drawn, and where they go
    property var frames: []
    property int frame: -1
    property string folder: ""
    readonly property bool exporting: frame >= 0
    property string outcome: ""
    property string videoPath: ""

    function start() {
        const all = Results.times
        const chosen = []
        for (let i = 0; i < all.length; i += Math.max(1, every))
            chosen.push(all[i])
        // The last time always ends it
        if (all.length > 0 && chosen[chosen.length - 1] !== all[all.length - 1])
            chosen.push(all[all.length - 1])
        frames = chosen
        folder = Animation.newFolder(name)
        outcome = ""
        videoPath = ""
        frame = 0
        showFrame()
    }
    function showFrame() {
        if (frame >= frames.length) {
            finish()
            return
        }
        // Already shown: the view draws nothing new, so grab it now
        if (ResultsSettings.time === frames[frame])
            settle.restart()
        else
            ResultsSettings.time = frames[frame]
    }
    function grab() {
        if (!exporting)
            return
        viewport.grabToImage(function(grabbed) {
            if (!exporting)
                return
            const label = labelTime ? qsTr("t = %1 s").arg(frames[frame]) : ""
            if (!Animation.saveFrame(grabbed.image, folder, frame, label)) {
                outcome = qsTr("Could not write the frames to %1").arg(folder)
                frame = -1
                return
            }
            frame += 1
            showFrame()
        })
    }
    function finish() {
        const count = frames.length
        frame = -1
        outcome = qsTr("%1 frames written to %2").arg(count).arg(folder)
        if (count > 1)
            Animation.encode(folder, name, fps)
    }
    function stop() {
        frame = -1
        Animation.cancel()
        outcome = qsTr("Stopped; the frames so far are in %1").arg(folder)
    }

    // Once the view has drawn a time, a moment for its frame to reach the screen
    Timer { id: settle; interval: 250; onTriggered: root.grab() }
    Connections {
        target: root.viewport
        function onResultsShown() { if (root.exporting) settle.restart() }
        // A time it cannot draw is passed by, as the panel says why
        function onResultsFailed() { if (root.exporting) { root.frame += 1; root.showFrame() } }
    }
    Connections {
        target: Animation
        function onEncoded(ok, path, message) {
            root.videoPath = ok ? path : ""
            root.outcome = ok ? qsTr("Video written: %1").arg(path) : message
        }
    }
    onClosed: if (exporting) stop()

    contentItem: ColumnLayout {
        spacing: 8

        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Style.textColor
            font.pixelSize: 11
            text: qsTr("Shows each saved time in the view as it is set up now and saves it as a frame, then makes a video of them%1. Size the window and the view first: the frames are the view's size.")
                  .arg(Animation.ffmpegFound ? qsTr(" with ffmpeg") : qsTr(" where ffmpeg is installed (it is not found here, so the frames are the result)"))
        }
        SettingRow {
            Layout.fillWidth: true
            enabled: !root.exporting
            label: qsTr("Every")
            hint: qsTr("Every saved time (1), every second one (2), ...; the last is always in")
            integer: true
            minimum: 1
            evaluates: false
            value: root.every
            onEdited: function(n) { root.every = Math.max(1, Math.round(n)) }
        }
        SettingRow {
            Layout.fillWidth: true
            enabled: !root.exporting && Animation.ffmpegFound
            label: qsTr("Frames per second")
            evaluates: false
            minimum: 1
            value: root.fps
            onEdited: function(n) { root.fps = Math.max(1, Math.min(60, n)) }
        }
        AppCheckBox {
            enabled: !root.exporting
            text: qsTr("Write the time on each frame")
            checked: root.labelTime
            onToggled: root.labelTime = checked
        }
        ProgressBar {
            Layout.fillWidth: true
            visible: root.exporting || Animation.encoding
            indeterminate: Animation.encoding
            from: 0
            to: Math.max(1, root.frames.length)
            value: Math.max(0, root.frame)
        }
        Label {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            color: Style.textColor
            font.pixelSize: 11
            visible: text !== ""
            text: root.exporting ? qsTr("Frame %1 of %2: t = %3 s").arg(root.frame + 1).arg(root.frames.length).arg(root.frames[root.frame])
                                 : Animation.encoding ? qsTr("Making the video…") : root.outcome
        }
    }

    footer: DialogButtonBox {
        Button {
            text: root.exporting ? qsTr("Stop") : qsTr("Export")
            enabled: root.exporting || (!Animation.encoding && Results.times.length > 0)
            DialogButtonBox.buttonRole: DialogButtonBox.ApplyRole
            onClicked: root.exporting ? root.stop() : root.start()
        }
        Button {
            text: qsTr("Open Folder")
            visible: root.folder !== "" && !root.exporting
            DialogButtonBox.buttonRole: DialogButtonBox.ActionRole
            onClicked: Qt.openUrlExternally(ProjectManager.folderUrl(root.folder + "/frames"))
        }
        Button { text: qsTr("Close"); DialogButtonBox.buttonRole: DialogButtonBox.RejectRole }
    }

    background: Rectangle {
        color: Style.backgroundColor
        border.color: Style.headerColor
        radius: 8
    }
}
