import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Vtk 1.0
import "."

Rectangle {
    SplitView.fillWidth: true
    color: Style.backgroundColor

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TabBar {
            id: tabBar
            Layout.fillWidth: true

            background: Rectangle {
                color: Style.panelColor
            }

            TabButton {
                text: qsTr("3D View")
                contentItem: Text {
                    text: parent.text
                    font: parent.font
                    color: Style.textColor
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
                background: Rectangle {
                    color: parent.checked ? Style.highlightColor : Style.panelColor
                    opacity: parent.checked ? 0.3 : 1.0
                }
            }
            TabButton {
                text: qsTr("Mesh")
                contentItem: Text {
                    text: parent.text
                    font: parent.font
                    color: Style.textColor
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
                background: Rectangle {
                    color: parent.checked ? Style.highlightColor : Style.panelColor
                    opacity: parent.checked ? 0.3 : 1.0
                }
            }
            TabButton {
                text: qsTr("Results")
                contentItem: Text {
                    text: parent.text
                    font: parent.font
                    color: Style.textColor
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }
                background: Rectangle {
                    color: parent.checked ? Style.highlightColor : Style.panelColor
                    opacity: parent.checked ? 0.3 : 1.0
                }
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: tabBar.currentIndex

            // 3D View Tab
            Rectangle {
                color: Style.backgroundColor
                Layout.fillWidth: true
                Layout.fillHeight: true

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 0

                    // Toolbar
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 40
                        color: Style.panelColor
                        border.color: Style.headerColor
                        border.width: 1

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 5
                            spacing: 5

                            Button {
                                id: wireframeButton
                                // text: "Wireframe"
                                icon.source: "qrc:/qt/qml/STORM/icons/wireframe.png"
                                checkable: true
                                checked: false
                                Layout.preferredWidth: 40
                                ToolTip.text: "Wireframe"
                                ToolTip.visible: hovered
                                onToggled: {
                                    vtkView.setWireframe(checked);
                                }
                            }
                            Button {
                                id: frontButton
                                icon.source: "qrc:/qt/qml/STORM/icons/view-front.svg"
                                Layout.preferredWidth: 40
                                Layout.preferredHeight: 40
                                ToolTip.text: "Front View"
                                ToolTip.visible: hovered
                                onClicked: {
                                    vtkView.setCameraView("front");
                                }
                            }
                            Button {
                                id: backButton
                                icon.source: "qrc:/qt/qml/STORM/icons/view-rear.svg"
                                Layout.preferredWidth: 40
                                Layout.preferredHeight: 40
                                ToolTip.text: "Back View"
                                ToolTip.visible: hovered
                                onClicked: {
                                    vtkView.setCameraView("back");
                                }
                            }
                            Button {
                                id: leftButton
                                icon.source: "qrc:/qt/qml/STORM/icons/view-left.svg"
                                Layout.preferredWidth: 40
                                Layout.preferredHeight: 40
                                ToolTip.text: "Left View"
                                ToolTip.visible: hovered
                                onClicked: {
                                    vtkView.setCameraView("left");
                                }
                            }
                            Button {
                                id: rightButton
                                icon.source: "qrc:/qt/qml/STORM/icons/view-right.svg"
                                Layout.preferredWidth: 40
                                Layout.preferredHeight: 40
                                ToolTip.text: "Right View"
                                ToolTip.visible: hovered
                                onClicked: {
                                    vtkView.setCameraView("right");
                                }
                            }
                            Button {
                                id: topButton
                                icon.source: "qrc:/qt/qml/STORM/icons/view-top.svg"
                                Layout.preferredWidth: 40
                                Layout.preferredHeight: 40
                                ToolTip.text: "Top View"
                                ToolTip.visible: hovered
                                onClicked: {
                                    vtkView.setCameraView("top");
                                }
                            }
                            Button {
                                id: bottomButton
                                icon.source: "qrc:/qt/qml/STORM/icons/view-bottom.svg"
                                Layout.preferredWidth: 40
                                Layout.preferredHeight: 40
                                ToolTip.text: "Bottom View"
                                ToolTip.visible: hovered
                                onClicked: {
                                    vtkView.setCameraView("bottom");
                                }
                            }
                            Item {
                                Layout.fillWidth: true
                            }
                        }
                    }

                    // VTK View
                    VtkViewport {
                        id: vtkView
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                    }
                }
            }

            // Mesh Tab
            Rectangle {
                color: Style.backgroundColor
                Text {
                    anchors.centerIn: parent
                    text: "Mesh View"
                    font.pixelSize: 24
                    color: Style.textColor
                }
            }

            // Results Tab
            Rectangle {
                color: Style.backgroundColor
                Text {
                    anchors.centerIn: parent
                    text: "Results View"
                    font.pixelSize: 24
                    color: Style.textColor
                }
            }
        }
    }
}
