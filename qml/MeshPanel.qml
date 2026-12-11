import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import "."

// The Meshing tab's sections, one at a time: importing and checking for every method,
// then the method's own. Background Mesh is snappyHexMesh's block, which blockMesh makes
// alone too.
ColumnLayout {
    id: root
    spacing: 0

    property var vtkViewport: null
    signal renameStlRequested(string id, string newId)
    // Another section, or an action of the ribbon's, asked for from the panel
    signal toolRequested(string tab, string tool)
    signal actionRequested(string action)
    // Whether this panel is the one on display
    property bool active: false
    // Which of the tab's sections shows
    property string tool: ""

    function requestDelete() { deleteMeshDialog.open() }

    readonly property var domain: MeshWorkflow.domain
    readonly property bool hasDomain: domain.min !== undefined
    readonly property var report: MeshWorkflow.checkReport

    readonly property bool showsHex: tool === "background"
    readonly property bool showsCfMesh: tool.indexOf("cf-") === 0
    readonly property bool showsImport: tool === "import"
    readonly property bool showsQuality: tool === "quality"
    readonly property bool showsOverview: tool === "overview"
    readonly property bool showsSnappy: !showsHex && !showsCfMesh && !showsImport && !showsQuality && !showsOverview
    // The section's entry of meshingTools, and the one after it in the method's order
    readonly property var toolEntry: tool === "import"
        ? { group: "", step: 0, summary: qsTr("Uses a mesh made elsewhere instead of generating one: a blockMeshDict, meshed by blockMesh, or a mesh converted by OpenFOAM from Fluent, Gmsh, STAR-CD, ANSYS, and more. It replaces the case's mesh, and the method's sections are off until it is deleted.") }
        : MeshWorkflow.meshingTools.find(function(entry) { return entry.id === root.tool })
    readonly property var sequence: MeshWorkflow.meshingTools.filter(function(entry) { return entry.step > 0 })
    readonly property var nextEntry: toolEntry && toolEntry.step > 0
                                     ? sequence.find(function(entry) { return entry.step === root.toolEntry.step + 1 }) : undefined
    // The method's own Generate: not beside Improve, which acts on the mesh made already
    readonly property bool showsGenerate: showsOverview || (showsCfMesh && tool !== "cf-improve")
                                          || (showsSnappy && !MeshWorkflow.snappy.separateSteps)
    readonly property string generateLabel: MeshWorkflow.busy && MeshWorkflow.stepLabel !== ""
                                            ? MeshWorkflow.stepLabel : qsTr("Generate Mesh")
    // Its markers, and the faded geometry, while the location can be moved
    readonly property bool snappyShowing: active && MeshWorkflow.meshingMethod === "snappyHexMesh"
                                          && !showsHex && !showsCfMesh && !showsImport && !showsOverview
    // Off once a snappy mesh exists, as the point has done its job
    property bool showLocationArrows: true
    onShowLocationArrowsChanged: updateMarkers()
    // The location's sphere, for the session
    property bool showLocationSphere: true
    onShowLocationSphereChanged: updateMarkers()
    function updateMarkers() {
        if (vtkViewport) {
            vtkViewport.setLocationArrowsVisible(showLocationArrows)
            vtkViewport.setLocationSphereVisible(showLocationSphere)
            vtkViewport.setSnappyMarkers(snappyShowing ? MeshWorkflow.snappyMarkers : ({}))
            vtkViewport.setGeometryFaded(snappyShowing)
        }
    }
    onSnappyShowingChanged: updateMarkers()
    onVtkViewportChanged: updateMarkers()
    Connections {
        target: ProjectManager
        function onProjectOpened() {
            root.showLocationArrows = !MeshWorkflow.hasSnappyMesh
        }
    }
    Connections {
        target: MeshWorkflow
        // Only while shown: the Geometry tab's Subset draws its box with these markers
        function onSnappyChanged() { if (root.snappyShowing) root.updateMarkers() }
        function onSnappyFinished() { root.showLocationArrows = false }
        function onMeshCleared() { root.showLocationArrows = true }
    }

    ScrollView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        contentWidth: availableWidth

        ColumnLayout {
            width: parent.width
            spacing: 0

            ColumnLayout {
                Layout.fillWidth: true
                Layout.margins: 10
                spacing: 6

                SectionIntro {
                    Layout.fillWidth: true
                    Layout.bottomMargin: 2
                    tool: root.toolEntry || null
                    setupSteps: root.sequence.filter(function(entry) { return entry.group === "setup" }).length
                }
                MeshOverview {
                    Layout.fillWidth: true
                    visible: root.showsOverview
                    onToolRequested: function(tab, tool) { root.toolRequested(tab, tool) }
                    onActionRequested: function(action) { root.actionRequested(action) }
                }

                Label {
                    Layout.fillWidth: true
                    visible: text !== "" && !root.showsImport && !root.showsQuality && !root.showsOverview
                    text: root.showsHex ? MeshWorkflow.blockedReason : MeshWorkflow.meshingBlockedReason
                    wrapMode: Text.Wrap
                    font.pixelSize: 11
                    color: Style.errorColor
                }

                // ── Importing ──
                MeshImportSection {
                    id: importSection
                    Layout.fillWidth: true
                    visible: root.showsImport
                }

                // ── The block ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.showsHex
                    spacing: 6
                    SectionTitle { title: qsTr("Around geometry") }
                    ComboBox {
                        Layout.fillWidth: true
                        implicitHeight: 28
                        font.pixelSize: 11
                        enabled: MeshWorkflow.stlNames.length > 0
                        model: MeshWorkflow.stlNames
                        currentIndex: model.indexOf(MeshWorkflow.selectedStl)
                        onActivated: MeshWorkflow.selectedStl = currentText
                    }
                    AppButton {
                        Layout.fillWidth: true
                        text: qsTr("Autosize")
                        enabled: MeshWorkflow.selectedStl !== "" && ProjectManager.hasCase
                        onClicked: MeshWorkflow.autosize()
                    }
                    SectionTitle { title: qsTr("Domain bounds") }
                    DomainTable {
                        Layout.fillWidth: true
                        enabled: root.hasDomain
                        domain: root.domain
                        fields: [
                            { title: qsTr("Min"), kind: "min", integer: false },
                            { title: qsTr("Max"), kind: "max", integer: false }
                        ]
                    }
                    SectionTitle { title: qsTr("Cell counts"); Layout.topMargin: 6 }
                    DomainTable {
                        Layout.fillWidth: true
                        enabled: root.hasDomain
                        domain: root.domain
                        fields: [{ title: qsTr("Divisions"), kind: "cells", integer: true }]
                    }
                    AdvancedSection {
                        DomainTable {
                            Layout.fillWidth: true
                            enabled: root.hasDomain
                            domain: root.domain
                            fields: [{ title: qsTr("Grading"), kind: "grading", integer: false }]
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Label { text: qsTr("Autosize margin"); font.pixelSize: 11; color: Style.textColor; Layout.fillWidth: true }
                            ComboBox {
                                id: marginBox
                                Layout.preferredWidth: 72
                                implicitHeight: 28
                                font.pixelSize: 11
                                enabled: ProjectManager.hasCase
                                ToolTip.text: qsTr("Margin on each side of the geometry")
                                ToolTip.visible: hovered
                                ToolTip.delay: 500
                                readonly property var percents: [5, 10]
                                model: percents.map(function(percent) { return percent + "%" })
                                currentIndex: percents.indexOf(MeshWorkflow.autosizePercent)
                                onActivated: function(index) { MeshWorkflow.autosizePercent = percents[index] }
                            }
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.showsHex
                    spacing: 6
                    SectionTitle { title: qsTr("Patch of each side"); Layout.topMargin: 6 }
                    PatchNames {
                        Layout.fillWidth: true
                        enabled: root.hasDomain
                        domain: root.domain
                    }
                }

                // cfMesh's own sections: its sizes, and the surfaces it takes
                CfMeshPanel {
                    Layout.fillWidth: true
                    visible: root.showsCfMesh && !root.showsQuality
                    section: root.tool
                }

                SnappyPanel {
                    Layout.fillWidth: true
                    visible: root.showsSnappy
                    domain: root.domain
                    section: root.tool
                    arrowsShown: root.showLocationArrows
                    sphereShown: root.showLocationSphere
                    onSphereToggled: function(shown) { root.showLocationSphere = shown }
                    onRenameStlRequested: function(id, newId) { root.renameStlRequested(id, newId) }
                    onArrowsToggled: function(shown) {
                        root.showLocationArrows = shown
                        // A solid mesh's outer patches would hide them
                        if (shown && root.vtkViewport && (root.vtkViewport.meshStyle === "solid" || root.vtkViewport.meshStyle === "shaded"))
                            root.vtkViewport.setMeshStyle("transparent")
                    }
                }

                // ── Checking ──
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: root.showsQuality
                    spacing: 6
                    Label {
                        Layout.fillWidth: true
                        visible: root.report.complete !== true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: MeshWorkflow.busy ? qsTr("Working…") : MeshWorkflow.hasMesh ? qsTr("Run Check to see this mesh's quality.") : qsTr("No mesh yet.")
                    }
                    MeshQualityReport {
                        Layout.fillWidth: true
                        visible: root.report.complete === true
                        report: root.report
                    }

                    // A multi-region mesh's regions, as splitMeshRegions split it
                    SectionTitle { Layout.topMargin: 6; title: qsTr("Regions"); visible: MeshWorkflow.meshRegions.length > 0 }
                    MeshRegionReportView {
                        Layout.fillWidth: true
                        visible: MeshWorkflow.meshRegions.length > 0 && MeshWorkflow.regionReport.complete === true
                        report: MeshWorkflow.regionReport
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: MeshWorkflow.meshRegions.length > 0 && MeshWorkflow.regionReport.complete !== true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.textColor
                        text: qsTr("Not split into regions yet: generating the mesh splits it, or Split Regions does with the mesh there is.")
                    }
                    AppButton {
                        Layout.fillWidth: true
                        visible: MeshWorkflow.meshRegions.length > 0
                        enabled: MeshWorkflow.hasMesh && !MeshWorkflow.busy
                        text: MeshWorkflow.regionReport.complete === true ? qsTr("Split Regions Again") : qsTr("Split Regions")
                        onClicked: MeshWorkflow.splitRegions()
                    }
                    MeshPatchMerge {
                        Layout.fillWidth: true
                        visible: MeshWorkflow.meshRegions.length > 0 && MeshWorkflow.patchMerging.split === true
                    }

                    MeshSliceControls {
                        Layout.fillWidth: true
                        viewport: root.vtkViewport
                        active: root.active && root.showsQuality
                    }

                    // renumberMesh, optional for every method
                    SectionTitle { Layout.topMargin: 6; title: qsTr("Cell order") }
                    AppCheckBox {
                        Layout.fillWidth: true
                        text: qsTr("Renumber each new mesh")
                        checked: MeshWorkflow.renumberMesh
                        enabled: ProjectManager.hasCase
                        onToggled: MeshWorkflow.renumberMesh = checked
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 10
                        color: Style.mutedText
                        text: qsTr("renumberMesh orders the cells so neighbours are numbered close together, which the solver's linear solvers run faster with; the cells themselves do not change. When ticked, it runs after every mesh is generated, before the check.")
                    }
                    AppButton {
                        Layout.fillWidth: true
                        text: qsTr("Renumber Mesh Now")
                        enabled: MeshWorkflow.hasMesh && !MeshWorkflow.busy
                        onClicked: MeshWorkflow.renumberCurrentMesh()
                    }
                }

                // What the last snappyHexMesh run's mesh shows, though it exited 0
                Repeater {
                    model: MeshWorkflow.meshWarnings
                    Label {
                        required property string modelData
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: Style.errorColor
                        text: modelData
                    }
                }
            }
        }
    }

    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.handleColor }

    // The panel's main action
    ColumnLayout {
        Layout.fillWidth: true
        Layout.margins: 10
        spacing: 6

        AppButton {
            Layout.fillWidth: true
            primary: true
            visible: root.showsImport
            text: importSection.isDictionary ? qsTr("Import %1…").arg(importSection.format.label || "")
                                             : qsTr("Import %1 Mesh…").arg(importSection.format.label || "")
            enabled: ProjectManager.hasCase && !MeshWorkflow.busy && importSection.available
            onClicked: importSection.start()
        }
        AppButton {
            Layout.fillWidth: true
            primary: true
            visible: root.showsHex
            text: qsTr("Generate Background Only")
            enabled: MeshWorkflow.blockedReason === "" && !MeshWorkflow.busy
            ToolTip.text: qsTr("Runs blockMesh alone, to look at the block. Generate Mesh makes this block itself before snappyHexMesh.")
            ToolTip.visible: hovered
            ToolTip.delay: 500
            onClicked: MeshWorkflow.generateMesh()
        }
        AppButton {
            Layout.fillWidth: true
            primary: true
            visible: root.showsGenerate
            text: root.generateLabel
            enabled: MeshWorkflow.meshingBlockedReason === "" && !MeshWorkflow.busy
            onClicked: MeshWorkflow.generateWithMethod()
        }
        Label {
            Layout.fillWidth: true
            visible: root.showsSnappy && MeshWorkflow.snappy.separateSteps && root.tool !== "run"
            wrapMode: Text.Wrap
            font.pixelSize: 11
            color: Style.textColor
            text: qsTr("Step by step is on: each stage runs from the Step by Step section.")
        }
        // On along the method's order
        Text {
            Layout.fillWidth: true
            visible: root.nextEntry !== undefined
            horizontalAlignment: Text.AlignRight
            text: root.nextEntry ? qsTr("Next: %1. %2%3 ›").arg(root.nextEntry.step).arg(root.nextEntry.label)
                                   .arg(root.nextEntry.group === "optional" ? qsTr(" (optional)") : "") : ""
            color: nextHover.hovered ? Style.accentText : Style.highlightColor
            font.pixelSize: 11
            HoverHandler { id: nextHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: root.toolRequested("mesh", root.nextEntry.id) }
        }
        RowLayout {
            Layout.fillWidth: true
            visible: root.showsQuality
            spacing: 4
            AppButton {
                Layout.fillWidth: true
                primary: true
                text: qsTr("Check Mesh")
                enabled: MeshWorkflow.hasMesh && !MeshWorkflow.busy
                onClicked: MeshWorkflow.checkMesh()
            }
            AppButton {
                Layout.fillWidth: true
                text: qsTr("Delete Mesh")
                enabled: MeshWorkflow.hasMesh && !MeshWorkflow.busy
                onClicked: root.requestDelete()
            }
        }
    }

    ConfirmDialog {
        id: deleteMeshDialog
        title: qsTr("Delete the mesh?")
        message: qsTr("This deletes the mesh from the case: constant/polyMesh, processor directories, and the copies of each step. Settings, geometry, and the file an imported mesh came from stay.")
        confirmText: qsTr("Delete")
        onAccepted: MeshWorkflow.cleanMesh()
    }
}
