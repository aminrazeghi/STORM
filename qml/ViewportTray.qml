import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// The bar at the bottom of the 3D view: what a left drag does, where the camera goes,
// and how the scene is drawn. Only its buttons take clicks.
Rectangle {
    id: root

    required property var viewport

    width: row.implicitWidth + 12
    height: 44
    radius: 10
    color: Style.viewTray
    border.color: Style.viewTrayBorder

    function setVisualStyle(style) {
        viewport.setGeometryStyle(style)
        viewport.setMeshStyle(style)
        stylePopup.close()
    }

    component Divider: Rectangle {
        Layout.alignment: Qt.AlignVCenter
        Layout.leftMargin: 3
        Layout.rightMargin: 3
        implicitWidth: 1
        implicitHeight: 22
        color: Style.viewTrayBorder
    }
    component TrayPopup: Popup {
        y: -implicitHeight - 12
        padding: 8
        background: Rectangle {
            radius: 10
            color: Style.viewTray
            border.color: Style.viewTrayBorder
        }
    }
    component Heading: Text {
        Layout.leftMargin: 8
        Layout.topMargin: 2
        font.pixelSize: 10
        font.bold: true
        font.letterSpacing: 1
        color: "#8b93a3"
    }

    RowLayout {
        id: row
        anchors.centerIn: parent
        spacing: 2

        TrayButton {
            icon.source: "../icons/view-rotate.svg"
            tip: qsTr("Left drag rotates")
            active: root.viewport.mouseMode === "rotate"
            onClicked: root.viewport.setMouseMode("rotate")
        }
        TrayButton {
            icon.source: "../icons/view-pan.svg"
            tip: qsTr("Left drag pans")
            active: root.viewport.mouseMode === "pan"
            onClicked: root.viewport.setMouseMode("pan")
        }
        TrayButton {
            icon.source: "../icons/view-zoom.svg"
            tip: qsTr("Left drag zooms")
            active: root.viewport.mouseMode === "zoom"
            onClicked: root.viewport.setMouseMode("zoom")
        }
        Divider {}
        TrayButton {
            icon.source: "../icons/view-fit.svg"
            tip: qsTr("Fit")
            onClicked: root.viewport.fitView()
        }
        TrayButton {
            icon.source: "../icons/view-home.svg"
            tip: qsTr("Home")
            onClicked: root.viewport.setCameraView("home")
        }
        Divider {}
        TrayButton {
            id: styleButton
            icon.source: "../icons/view-style.svg"
            tip: qsTr("Visual style")
            chevron: true
            active: stylePopup.visible
            onClicked: stylePopup.visible ? stylePopup.close() : stylePopup.open()
            TrayPopup {
                id: stylePopup
                x: (parent.width - width) / 2
                contentItem: ColumnLayout {
                    spacing: 2
                    Heading { text: qsTr("VISUAL STYLE") }
                    TrayMenuRow {
                        iconSource: "../icons/view-solid.svg"
                        text: qsTr("Solid")
                        checked: root.viewport.geometryStyle === "solid"
                        onClicked: root.setVisualStyle("solid")
                    }
                    TrayMenuRow {
                        iconSource: "../icons/view-shaded.svg"
                        text: qsTr("Shaded Solid")
                        checked: root.viewport.geometryStyle === "shaded"
                        onClicked: root.setVisualStyle("shaded")
                    }
                    TrayMenuRow {
                        iconSource: "../icons/view-wireframe.svg"
                        text: qsTr("Wireframe")
                        checked: root.viewport.geometryStyle === "wireframe"
                        onClicked: root.setVisualStyle("wireframe")
                    }
                    TrayMenuRow {
                        iconSource: "../icons/view-transparent.svg"
                        text: qsTr("See-through")
                        checked: root.viewport.geometryStyle === "transparent"
                        onClicked: root.setVisualStyle("transparent")
                    }
                }
            }
        }
        TrayButton {
            id: seeThroughButton
            icon.source: "../icons/project-settings.svg"
            // Its popup says what it is
            tip: seeThroughPopup.visible ? "" : qsTr("See-through settings")
            active: seeThroughPopup.visible
            onClicked: seeThroughPopup.visible ? seeThroughPopup.close() : seeThroughPopup.open()
            TrayPopup {
                id: seeThroughPopup
                x: (parent.width - width) / 2
                contentItem: ColumnLayout {
                    spacing: 4
                    Heading { text: qsTr("SEE-THROUGH") }
                    RowLayout {
                        Layout.leftMargin: 8
                        Layout.rightMargin: 8
                        spacing: 8
                        Text { text: qsTr("Transparency"); color: Style.viewIcon; font.pixelSize: 12 }
                        Slider {
                            id: transparencySlider
                            Layout.preferredWidth: 140
                            from: 0
                            to: 0.98
                            value: 1 - root.viewport.seeThroughOpacity
                            onMoved: {
                                root.viewport.setSeeThroughOpacity(1 - value)
                                // Moving it shows what it does
                                if (root.viewport.geometryStyle !== "transparent")
                                    root.setVisualStyle("transparent")
                            }
                        }
                        Text {
                            text: Math.round(transparencySlider.value * 100) + " %"
                            color: Style.viewIcon
                            font.pixelSize: 12
                            Layout.preferredWidth: 34
                        }
                    }
                    Text {
                        Layout.leftMargin: 8
                        Layout.maximumWidth: 260
                        wrapMode: Text.Wrap
                        text: qsTr("How much the See-through style lets show through the geometry, CAD, and mesh. Kept while STORM runs.")
                        color: "#8b93a3"
                        font.pixelSize: 10
                    }
                }
            }
        }
        TrayButton {
            id: xrayButton
            icon.source: "../icons/view-xray.svg"
            tip: xrayPopup.visible ? "" : qsTr("X-ray")
            chevron: true
            active: root.viewport.xray || xrayPopup.visible
            onClicked: xrayPopup.visible ? xrayPopup.close() : xrayPopup.open()
            TrayPopup {
                id: xrayPopup
                x: (parent.width - width) / 2
                contentItem: ColumnLayout {
                    spacing: 2
                    Heading { text: qsTr("X-RAY") }
                    TrayMenuRow {
                        iconSource: "../icons/view-xray.svg"
                        text: qsTr("X-ray")
                        checked: root.viewport.xray
                        onClicked: root.viewport.setXray(!root.viewport.xray)
                    }
                    Rectangle { Layout.fillWidth: true; Layout.topMargin: 4; Layout.bottomMargin: 2; implicitHeight: 1; color: Style.viewTrayBorder }
                    Heading { text: qsTr("GHOST") }
                    TrayMenuRow {
                        text: qsTr("Everything but the selection")
                        checked: root.viewport.xrayScope === "others"
                        onClicked: root.viewport.setXrayScope("others")
                    }
                    TrayMenuRow {
                        text: qsTr("Geometry and CAD only")
                        checked: root.viewport.xrayScope === "geometry"
                        onClicked: root.viewport.setXrayScope("geometry")
                    }
                    TrayMenuRow {
                        text: qsTr("Mesh only")
                        checked: root.viewport.xrayScope === "mesh"
                        onClicked: root.viewport.setXrayScope("mesh")
                    }
                    RowLayout {
                        Layout.leftMargin: 8
                        Layout.rightMargin: 8
                        Layout.topMargin: 4
                        spacing: 8
                        Text { text: qsTr("Opacity"); color: Style.viewIcon; font.pixelSize: 12 }
                        Slider {
                            id: ghostSlider
                            Layout.preferredWidth: 130
                            from: 0.02
                            to: 0.6
                            value: root.viewport.xrayOpacity
                            onMoved: root.viewport.setXrayOpacity(value)
                        }
                        Text {
                            text: Math.round(ghostSlider.value * 100) + " %"
                            color: Style.viewIcon
                            font.pixelSize: 12
                            Layout.preferredWidth: 34
                        }
                    }
                    TrayMenuRow {
                        text: qsTr("Ghosts can be selected")
                        checked: root.viewport.ghostsPickable
                        onClicked: root.viewport.setGhostsPickable(!root.viewport.ghostsPickable)
                    }
                    Text {
                        Layout.leftMargin: 8
                        Layout.maximumWidth: 260
                        wrapMode: Text.Wrap
                        text: qsTr("Ghosts what is not selected, so the selection shows through what hides it. Without \"Ghosts can be selected\", a click goes through a ghost to what is inside. The tree's eyes are kept. Also X, and the selection bar.")
                        color: "#8b93a3"
                        font.pixelSize: 10
                    }
                }
            }
        }
        TrayButton {
            id: displayButton
            icon.source: "../icons/view-display.svg"
            tip: qsTr("Display")
            chevron: true
            active: displayPopup.visible
            onClicked: displayPopup.visible ? displayPopup.close() : displayPopup.open()
            TrayPopup {
                id: displayPopup
                x: parent.width - width
                contentItem: ColumnLayout {
                    spacing: 2
                    Heading { text: qsTr("SHOW") }
                    TrayMenuRow {
                        iconSource: "../icons/view-grid.svg"
                        text: qsTr("Grid")
                        checked: root.viewport.gridVisible
                        onClicked: root.viewport.setGridVisible(!root.viewport.gridVisible)
                    }
                    Rectangle { Layout.fillWidth: true; Layout.topMargin: 4; Layout.bottomMargin: 2; implicitHeight: 1; color: Style.viewTrayBorder }
                    Heading { text: qsTr("PROJECTION") }
                    TrayMenuRow {
                        iconSource: "../icons/view-orthographic.svg"
                        text: qsTr("Orthographic")
                        checked: root.viewport.orthographic
                        onClicked: root.viewport.setOrthographic(!root.viewport.orthographic)
                    }
                }
            }
        }
    }
}
