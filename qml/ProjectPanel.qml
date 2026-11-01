import QtQuick
import QtQuick.Controls
import "."

Rectangle {
    id: root
    color: Style.headerColor

    property string currentTab: ""
    // Grayed out, as an imported mesh rules out generating one
    property bool hexMeshEnabled: true
    signal tabSelected(string tab)

    readonly property var tabs: [
        { id: "general",    label: "General",    icon: "../icons/gear.png" },
        { id: "geometry",   label: "Geometry",   icon: "../icons/vectors.png" },
        { id: "hexmesh",    label: "HexMesh",    icon: "../icons/view-perspective.svg" },
        { id: "mesh",       label: "Mesh",       icon: "../icons/wireframe.png" },
        { id: "models",     label: "Models",     icon: "../icons/tech.png" },
        { id: "materials",  label: "Materials",  icon: "../icons/material.png" },
        { id: "boundaries", label: "Boundaries", icon: "../icons/setup.png" },
    ]

    Column {
        anchors.top: parent.top
        anchors.topMargin: 8
        width: parent.width
        spacing: 2

        Repeater {
            model: root.tabs

            delegate: Item {
                width: root.width
                height: 60

                property bool isSelected: root.currentTab === modelData.id
                readonly property bool isEnabled: modelData.id !== "hexmesh" || root.hexMeshEnabled

                opacity: isEnabled ? 1.0 : 0.35

                Rectangle {
                    anchors.fill: parent
                    color: isSelected ? Qt.rgba(0.51, 0.91, 0.54, 0.15) : "transparent"

                    Rectangle {
                        width: 3
                        height: parent.height
                        anchors.left: parent.left
                        color: Style.highlightColor
                        visible: isSelected
                    }

                    Column {
                        anchors.centerIn: parent
                        spacing: 4

                        Image {
                            source: modelData.icon
                            width: 22
                            height: 22
                            fillMode: Image.PreserveAspectFit
                            anchors.horizontalCenter: parent.horizontalCenter
                            opacity: isSelected ? 1.0 : 0.6
                        }

                        Text {
                            text: modelData.label
                            color: isSelected ? Style.highlightColor : Style.textColor
                            font.pixelSize: 9
                            anchors.horizontalCenter: parent.horizontalCenter
                        }
                    }

                    TapHandler {
                        enabled: isEnabled
                        onTapped: {
                            root.currentTab = modelData.id
                            root.tabSelected(modelData.id)
                        }
                    }
                }
            }
        }
    }
}
