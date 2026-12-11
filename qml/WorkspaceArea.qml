import QtQuick
import QtQuick.Controls
import STORM 1.0
import FluidDomain
import AppConfig
import "."

Rectangle {
    id: root
    property alias vtkViewport: vtkView
    property bool locationKeysEnabled: false
    // The saved times' controls at the top of the view, for the Postprocessing tab
    property bool timeControlsShown: false
    // How much of the view's right side a panel covers at its top, which the gizmo moves
    // clear of
    property real rightInset: 0
    signal undoRequested()
    color: Style.viewBackground

    VtkViewport {
        id: vtkView
        anchors.fill: parent
        readonly property bool lightTheme: !Style.isDark
        onLightThemeChanged: setLightTheme(lightTheme)
        Component.onCompleted: {
            setLightTheme(lightTheme)
            setStatsVisible(showStats)
        }
        readonly property bool showStats: ConfigManager.showFrameRate
        onShowStatsChanged: setStatsVisible(showStats)

        // Passive, so VTK still gets a right drag, which zooms
        TapHandler {
            acceptedButtons: Qt.RightButton
            gesturePolicy: TapHandler.DragThreshold
            onTapped: function(eventPoint) {
                viewportMenu.popup(vtkView, eventPoint.position.x, eventPoint.position.y)
            }
        }

        // Takes focus from a number field, whose arrow keys move its cursor
        TapHandler {
            acceptedButtons: Qt.LeftButton
            gesturePolicy: TapHandler.DragThreshold
            onPressedChanged: if (pressed) focusHolder.forceActiveFocus()
        }

        ViewportMenu {
            id: viewportMenu
            viewport: vtkView
            onCreatePatchRequested: patchDialog.start()
            onUndoRequested: root.undoRequested()
        }

        LocationKeys {
            viewport: vtkView
            enabled: root.locationKeysEnabled && !viewportMenu.visible
        }
    }

    StlPatchDialog {
        id: patchDialog
        viewport: vtkView
    }

    Shortcut {
        sequence: "Ctrl+P"
        enabled: vtkView.selectedParts.length > 0 && !patchDialog.visible
        onActivated: patchDialog.start()
    }

    function createPatch() { patchDialog.start() }
    function renamePatch(patch) { patchDialog.startRename(patch) }

    // Beside the viewport, not in it: it takes every key that reaches it, shortcuts
    // included
    Item { id: focusHolder }

    TimeControls {
        id: timeControls
        anchors.top: parent.top
        anchors.topMargin: 14
        anchors.horizontalCenter: parent.horizontalCenter
        visible: root.timeControlsShown
        viewport: vtkView
        onExportRequested: {
            animationDialog.name = ResultsSettings.field || "animation"
            animationDialog.open()
        }
    }
    AnimationExportDialog {
        id: animationDialog
        viewport: vtkView
    }

    // What is selected, isolated, or X-rayed, and what to do with it
    SelectionBar {
        anchors.top: root.timeControlsShown ? timeControls.bottom : parent.top
        anchors.topMargin: root.timeControlsShown ? 8 : 14
        anchors.horizontalCenter: parent.horizontalCenter
        viewport: vtkView
    }

    // Single keys, which a text field takes for itself while it has focus
    Shortcut {
        sequence: "F"
        enabled: vtkView.selectedObjects.length > 0 || vtkView.selectedParts.length > 0
        onActivated: vtkView.focusObjects([])
    }
    Shortcut {
        sequence: "H"
        enabled: vtkView.selectedObjects.length > 0 || vtkView.selectedParts.length > 0
        onActivated: vtkView.isolateObjects([])
    }
    Shortcut {
        sequence: "Shift+H"
        enabled: vtkView.isolatedObjects.length > 0
        onActivated: vtkView.endIsolation()
    }
    Shortcut {
        sequence: "X"
        onActivated: vtkView.setXray(!vtkView.xray)
    }

    ViewGizmo {
        id: gizmo
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: 14
        anchors.rightMargin: 14 + root.rightInset
        viewDirection: vtkView.viewDirection
        viewUp: vtkView.viewUp
        onAxisClicked: function(axis) { vtkView.viewFrom(axis) }
        onHomeClicked: vtkView.setCameraView("home")
    }

    // The Fluid Domain section's view options, below the gizmo while it shows
    FluidViewOptions {
        anchors.top: gizmo.bottom
        anchors.topMargin: 10
        anchors.right: parent.right
        anchors.rightMargin: 14 + root.rightInset
        visible: FluidDomain.active && FluidDomain.hasModel
    }

    // Debugging: frames per second and what the scene holds (Preferences → Theme → Show the frame rate)
    Text {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.rightMargin: 14 + root.rightInset
        anchors.bottomMargin: 10
        visible: vtkView.statsVisible
        horizontalAlignment: Text.AlignRight
        text: vtkView.statsText
        color: Style.viewText
        opacity: 0.8
        font.family: "monospace"
        font.pixelSize: 11
    }

    LoadProgress {
        anchors.bottom: tray.top
        anchors.bottomMargin: 10
        anchors.horizontalCenter: parent.horizontalCenter
        viewport: vtkView
    }

    ViewportTray {
        id: tray
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 14
        anchors.horizontalCenter: parent.horizontalCenter
        viewport: vtkView
    }
}
