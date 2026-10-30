import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Ryujin 1.0
import "."

Rectangle {
    property alias vtkViewport: vtkView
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
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                VtkViewport {
                    id: vtkView
                    anchors.fill: parent
                }

                // Transparent overlay — Item itself passes events through to VTK;
                // only the Button children consume their own click area.
                Item {
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 12
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: overlayRow.width + 16
                    height: 44

                    Rectangle {
                        anchors.fill: parent
                        color: Qt.rgba(0, 0, 0, 0.45)
                        radius: 8
                    }

                    Row {
                        id: overlayRow
                        anchors.centerIn: parent
                        spacing: 2

                        ToolButton {
                            id: wireframeButton
                            icon.source: "../icons/wireframe.png"
                            icon.width: 20
                            icon.height: 20
                            checkable: true
                            checked: false
                            width: 36
                            height: 36
                            ToolTip.text: "Wireframe"
                            ToolTip.visible: hovered
                            ToolTip.delay: 500
                            onToggled: vtkView.setWireframe(checked)
                            background: Rectangle {
                                radius: 6
                                color: parent.checked
                                    ? Qt.rgba(0.51, 0.91, 0.54, 0.35)
                                    : (parent.hovered ? Qt.rgba(1,1,1,0.12) : "transparent")
                            }
                        }

                        Rectangle {
                            width: 1; height: 26
                            anchors.verticalCenter: parent.verticalCenter
                            color: "#666666"
                        }

                        ToolButton {
                            icon.source: "../icons/view-front.svg"
                            icon.width: 20; icon.height: 20
                            width: 36; height: 36
                            ToolTip.text: "Front View"
                            ToolTip.visible: hovered
                            ToolTip.delay: 500
                            onClicked: vtkView.setCameraView("front")
                            background: Rectangle {
                                radius: 6
                                color: parent.hovered ? Qt.rgba(1,1,1,0.12) : "transparent"
                            }
                        }
                        ToolButton {
                            icon.source: "../icons/view-rear.svg"
                            icon.width: 20; icon.height: 20
                            width: 36; height: 36
                            ToolTip.text: "Back View"
                            ToolTip.visible: hovered
                            ToolTip.delay: 500
                            onClicked: vtkView.setCameraView("back")
                            background: Rectangle {
                                radius: 6
                                color: parent.hovered ? Qt.rgba(1,1,1,0.12) : "transparent"
                            }
                        }
                        ToolButton {
                            icon.source: "../icons/view-left.svg"
                            icon.width: 20; icon.height: 20
                            width: 36; height: 36
                            ToolTip.text: "Left View"
                            ToolTip.visible: hovered
                            ToolTip.delay: 500
                            onClicked: vtkView.setCameraView("left")
                            background: Rectangle {
                                radius: 6
                                color: parent.hovered ? Qt.rgba(1,1,1,0.12) : "transparent"
                            }
                        }
                        ToolButton {
                            icon.source: "../icons/view-right.svg"
                            icon.width: 20; icon.height: 20
                            width: 36; height: 36
                            ToolTip.text: "Right View"
                            ToolTip.visible: hovered
                            ToolTip.delay: 500
                            onClicked: vtkView.setCameraView("right")
                            background: Rectangle {
                                radius: 6
                                color: parent.hovered ? Qt.rgba(1,1,1,0.12) : "transparent"
                            }
                        }
                        ToolButton {
                            icon.source: "../icons/view-top.svg"
                            icon.width: 20; icon.height: 20
                            width: 36; height: 36
                            ToolTip.text: "Top View"
                            ToolTip.visible: hovered
                            ToolTip.delay: 500
                            onClicked: vtkView.setCameraView("top")
                            background: Rectangle {
                                radius: 6
                                color: parent.hovered ? Qt.rgba(1,1,1,0.12) : "transparent"
                            }
                        }
                        ToolButton {
                            icon.source: "../icons/view-bottom.svg"
                            icon.width: 20; icon.height: 20
                            width: 36; height: 36
                            ToolTip.text: "Bottom View"
                            ToolTip.visible: hovered
                            ToolTip.delay: 500
                            onClicked: vtkView.setCameraView("bottom")
                            background: Rectangle {
                                radius: 6
                                color: parent.hovered ? Qt.rgba(1,1,1,0.12) : "transparent"
                            }
                        }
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
