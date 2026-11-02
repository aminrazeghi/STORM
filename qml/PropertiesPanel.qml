import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import AppConfig
import MeshWorkflow
import "."

Rectangle {
    id: root
    color: Style.backgroundColor

    property string currentTab: ""
    property var vtkViewport: null
    signal importGeometryRequested()
    signal createPatchRequested()
    signal renamePatchRequested(var patch)
    property alias meshInfo: meshPanel.meshInfo
    readonly property alias snappyShowing: meshPanel.snappyShowing
    readonly property alias showLocationArrows: meshPanel.showLocationArrows

    // Both share one panel, as the mesh they make is the same one
    readonly property bool showsMesh: currentTab === "mesh" || currentTab === "hexmesh"

    readonly property var tabTitles: ({
        "general":    "General",
        "geometry":    "Geometry",
        "hexmesh":    "HexMesh",
        "mesh":       "Mesh",
        "models":     "Models",
        "materials":  "Materials",
        "boundaries": "Boundary Conditions",
    })

    ListModel { id: actorModel }

    StlMenu {
        id: stlMenu
        actorModel: actorModel
        viewport: root.vtkViewport
    }

    StlPatchMenu {
        id: patchMenu
        viewport: root.vtkViewport
        onRenameRequested: function(patch) { root.renamePatchRequested(patch) }
    }

    function renameStl(id, newId) {
        if (!MeshWorkflow.renameStl(id, newId))
            return
        // Before the viewport's list arrives, so the row keeps its state
        for (var i = 0; i < actorModel.count; i++) {
            if (actorModel.get(i).actorId === id)
                actorModel.setProperty(i, "actorId", newId)
        }
        if (root.vtkViewport)
            root.vtkViewport.renameActor(id, newId)
    }

    function updateActorList(ids) {
        console.log("[DBG] PropertiesPanel.updateActorList called, ids=", JSON.stringify(ids))
        var vis = {}
        var opacities = {}
        for (var i = 0; i < actorModel.count; i++) {
            vis[actorModel.get(i).actorId] = actorModel.get(i).visible
            opacities[actorModel.get(i).actorId] = actorModel.get(i).actorOpacity
        }
        actorModel.clear()
        for (var j = 0; j < ids.length; j++)
            actorModel.append({
                actorId: ids[j],
                visible: vis.hasOwnProperty(ids[j]) ? vis[ids[j]] : true,
                actorOpacity: opacities.hasOwnProperty(ids[j]) ? opacities[ids[j]] : 1
            })
        console.log("[DBG] PropertiesPanel.updateActorList done, actorModel.count=", actorModel.count)
    }

    // Not in onCurrentTabChanged, which runs before this has followed the tab
    onShowsMeshChanged: {
        if (root.vtkViewport)
            root.vtkViewport.setBlockPreviewVisible(showsMesh)
    }

    readonly property bool showsGeometry: currentTab === "geometry"
    function updatePartSelection() {
        if (!root.vtkViewport)
            return
        root.vtkViewport.setPartSelectionEnabled(showsGeometry)
        // Its surfaces are what this tab selects, and a snappy mesh hides them
        if (showsGeometry) {
            root.vtkViewport.setGeometryVisible(true)
            // A solid mesh's outer patches would cover them
            if (root.vtkViewport.meshStyle === "solid" || root.vtkViewport.meshStyle === "shaded")
                root.vtkViewport.setMeshStyle("transparent")
        }
    }
    onShowsGeometryChanged: updatePartSelection()
    onVtkViewportChanged: updatePartSelection()

    onCurrentTabChanged: {
        console.log("[DBG] PropertiesPanel.onCurrentTabChanged:", currentTab, "vtkViewport=", root.vtkViewport)
        if (currentTab === "geometry" && root.vtkViewport)
            root.vtkViewport.requestActorList()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Rectangle {
            Layout.fillWidth: true
            height: 32
            color: Style.headerColor

            Text {
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.leftMargin: 12
                text: currentTab !== "" ? (tabTitles[currentTab] ?? currentTab) : "Properties"
                font.bold: true
                font.pixelSize: 12
                color: Style.white
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: currentTab === "geometry" ? 0 : (root.showsMesh ? 1 : 2)

            // ── General tab: geometry actor list ──────────────────────────
            ColumnLayout {
                spacing: 0

                Rectangle {
                    Layout.fillWidth: true
                    height: 28
                    color: Style.panelColor

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 4

                        Text {
                            text: "Geometry"
                            font.pixelSize: 11
                            font.bold: true
                            color: Style.textColor
                            Layout.fillWidth: true
                        }

                        ToolButton {
                            implicitWidth: 28
                            implicitHeight: 28
                            ToolTip.text: "Refresh list"
                            ToolTip.visible: hovered
                            ToolTip.delay: 400
                            onClicked: if (root.vtkViewport) root.vtkViewport.requestActorList()
                            contentItem: Text {
                                text: "↺"
                                font.pixelSize: 14
                                color: Style.textColor
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                radius: 4
                                color: parent.hovered ? Qt.rgba(1, 1, 1, 0.1) : "transparent"
                            }
                        }
                    }
                }

                Button {
                    Layout.fillWidth: true
                    Layout.margins: 8
                    implicitHeight: 30
                    font.pixelSize: 11
                    text: qsTr("Import Geometry… (Ctrl+I)")
                    onClicked: root.importGeometryRequested()
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    ListView {
                        id: actorListView
                        anchors.fill: parent
                        clip: true
                        model: actorModel
                        visible: actorModel.count > 0

                        delegate: Column {
                            width: actorListView.width

                        Rectangle {
                            width: parent.width
                            height: 34
                            color: Qt.rgba(1, 1, 1, 0.03)

                            Rectangle {
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 1
                                color: Style.handleColor
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 6
                                anchors.rightMargin: 4
                                spacing: 4

                                CheckBox {
                                    checked: model.visible
                                    implicitWidth: 28
                                    implicitHeight: 28
                                    ToolTip.text: model.visible ? "Hide" : "Show"
                                    ToolTip.visible: hovered
                                    ToolTip.delay: 400
                                    onToggled: {
                                        actorModel.setProperty(index, "visible", checked)
                                        if (root.vtkViewport)
                                            root.vtkViewport.setActorVisible(model.actorId, checked)
                                    }
                                }

                                PatchNameCell {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 24
                                    name: model.actorId
                                    color: model.visible ? Style.white : Style.textColor
                                    onRenamed: function(newName) { root.renameStl(model.actorId, newName) }
                                }

                                ToolButton {
                                    id: moreButton
                                    implicitWidth: 28
                                    implicitHeight: 28
                                    enabled: !MeshWorkflow.busy
                                    ToolTip.text: qsTr("More")
                                    ToolTip.visible: hovered
                                    ToolTip.delay: 400
                                    onClicked: stlMenu.openFor(index, moreButton)
                                    contentItem: Text {
                                        text: "⋮"
                                        font.pixelSize: 16
                                        color: Style.textColor
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    background: Rectangle {
                                        radius: 4
                                        color: parent.hovered ? Qt.rgba(1, 1, 1, 0.1) : "transparent"
                                    }
                                }

                                ToolButton {
                                    implicitWidth: 28
                                    implicitHeight: 28
                                    ToolTip.text: "Remove"
                                    ToolTip.visible: hovered
                                    ToolTip.delay: 400
                                    onClicked: {
                                        ProjectManager.removeGeometry(model.actorId)
                                        if (root.vtkViewport)
                                            root.vtkViewport.removeActor(model.actorId)
                                    }
                                    contentItem: Text {
                                        text: "✕"
                                        font.pixelSize: 12
                                        color: "#e06c75"
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    background: Rectangle {
                                        radius: 4
                                        color: parent.hovered
                                            ? Qt.rgba(0.88, 0.42, 0.46, 0.15)
                                            : "transparent"
                                    }
                                }
                            }
                        }

                        StlPatchRows {
                            width: parent.width
                            stlId: model.actorId
                            viewport: root.vtkViewport
                            onMenuRequested: function(patch, button) { patchMenu.openFor(patch, button) }
                        }
                        }
                    }

                    Text {
                        anchors.centerIn: parent
                        visible: actorModel.count === 0
                        text: "No geometry loaded.\nImport an STL to begin."
                        horizontalAlignment: Text.AlignHCenter
                        color: Style.textColor
                        font.pixelSize: 11
                    }
                }

                StlPatchList {
                    Layout.fillWidth: true
                    viewport: root.vtkViewport
                    onCreateRequested: root.createPatchRequested()
                }
            }

            MeshPanel {
                id: meshPanel
                onRenameStlRequested: function(id, newId) { root.renameStl(id, newId) }
                vtkViewport: root.vtkViewport
                active: root.showsMesh
                section: root.currentTab === "hexmesh" ? "hexmesh" : "mesh"
            }

            // ── Placeholder for all other tabs ────────────────────────────
            ScrollView {
                clip: true

                Text {
                    padding: 12
                    text: currentTab !== "" && currentTab !== "general"
                        ? (tabTitles[currentTab] ?? currentTab) + " panel coming soon"
                        : "Select a section from the dock"
                    color: Style.textColor
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }
            }
        }
    }
}
