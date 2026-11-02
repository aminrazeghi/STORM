import QtQuick
import QtQuick.Controls
import QtQuick.Shapes
import "."

// The x, y and z axes as the viewport's camera sees them. Clicking an axis end looks at the model
// from that side; the home button goes back to the default view.
Item {
    id: root
    property vector3d viewDirection: Qt.vector3d(0, 0, -1)  // camera to focal point (VtkViewport.viewDirection)
    property vector3d viewUp: Qt.vector3d(0, 1, 0)
    signal axisClicked(vector3d axis)
    signal homeClicked()

    implicitWidth: 144; implicitHeight: 144
    readonly property real ballRadius: 11
    readonly property real armLength: Math.min(width, height) / 2 - ballRadius - 2
    readonly property vector3d screenRight: viewDirection.crossProduct(viewUp).normalized()
    readonly property vector3d screenUp: screenRight.crossProduct(viewDirection).normalized() // viewUp, made perpendicular
    readonly property point centre: Qt.point(width / 2, height / 2)
    // Where an axis end is drawn.
    function project(axis) {
        return Qt.point(centre.x + armLength * axis.dotProduct(screenRight), centre.y - armLength * axis.dotProduct(screenUp))
    }
    readonly property var ends: [
        { label: "X", axis: Qt.vector3d(1, 0, 0), color: "#e53e3e" },
        { label: "Y", axis: Qt.vector3d(0, 1, 0), color: "#38a845" },
        { label: "Z", axis: Qt.vector3d(0, 0, 1), color: "#3b62d9" },
        { label: "-X", axis: Qt.vector3d(-1, 0, 0), color: "#e53e3e" },
        { label: "-Y", axis: Qt.vector3d(0, -1, 0), color: "#38a845" },
        { label: "-Z", axis: Qt.vector3d(0, 0, -1), color: "#3b62d9" }
    ]

    Rectangle {
        anchors.centerIn: parent
        z: -20
        width: 2 * (root.armLength + root.ballRadius) + 6; height: width; radius: width / 2
        color: Style.viewTray
        border.color: Style.viewTrayBorder
    }

    // Arms to every end, under every ball.
    Shape {
        anchors.fill: parent
        z: -10
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: root.ends[0].color; strokeWidth: 2; capStyle: ShapePath.RoundCap
            startX: root.centre.x; startY: root.centre.y
            PathLine { x: root.project(root.ends[0].axis).x; y: root.project(root.ends[0].axis).y }
        }
        ShapePath {
            strokeColor: root.ends[1].color; strokeWidth: 2; capStyle: ShapePath.RoundCap
            startX: root.centre.x; startY: root.centre.y
            PathLine { x: root.project(root.ends[1].axis).x; y: root.project(root.ends[1].axis).y }
        }
        ShapePath {
            strokeColor: root.ends[2].color; strokeWidth: 2; capStyle: ShapePath.RoundCap
            startX: root.centre.x; startY: root.centre.y
            PathLine { x: root.project(root.ends[2].axis).x; y: root.project(root.ends[2].axis).y }
        }
        ShapePath {
            strokeColor: root.ends[3].color; strokeWidth: 2; capStyle: ShapePath.RoundCap
            startX: root.centre.x; startY: root.centre.y
            PathLine { x: root.project(root.ends[3].axis).x; y: root.project(root.ends[3].axis).y }
        }
        ShapePath {
            strokeColor: root.ends[4].color; strokeWidth: 2; capStyle: ShapePath.RoundCap
            startX: root.centre.x; startY: root.centre.y
            PathLine { x: root.project(root.ends[4].axis).x; y: root.project(root.ends[4].axis).y }
        }
        ShapePath {
            strokeColor: root.ends[5].color; strokeWidth: 2; capStyle: ShapePath.RoundCap
            startX: root.centre.x; startY: root.centre.y
            PathLine { x: root.project(root.ends[5].axis).x; y: root.project(root.ends[5].axis).y }
        }
    }

    Repeater {
        model: root.ends
        delegate: Rectangle {
            id: ball
            required property var modelData
            readonly property bool negative: modelData.label.startsWith("-")
            readonly property color axisColor: modelData.color
            readonly property point at: root.project(modelData.axis)
            readonly property bool active: hover.hovered
            x: at.x - width / 2; y: at.y - height / 2
            // Ends pointing at the viewer are drawn on top.
            z: -modelData.axis.dotProduct(root.viewDirection)
            width: 2 * root.ballRadius; height: width; radius: width / 2
            // The positive ends are solid and named; the negative ones are rings until hovered
            scale: negative && !active ? 0.7 : 1
            color: negative && !active ? Style.viewTray : axisColor
            border.width: negative && !active ? 3 : 0
            border.color: axisColor
            Label {
                anchors.centerIn: parent
                visible: !ball.negative || ball.active
                text: ball.modelData.label
                color: "#ffffff"
                font.pixelSize: ball.negative ? 10 : 12; font.bold: true
            }
            HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: root.axisClicked(ball.modelData.axis) }
            ToolTip.visible: hover.hovered; ToolTip.delay: 500
            ToolTip.text: "View from " + (ball.negative ? "" : "+") + ball.modelData.label
        }
    }

    ToolButton {
        id: home
        anchors { left: parent.left; top: parent.top }
        ToolTip.visible: hovered; ToolTip.text: qsTr("Home"); ToolTip.delay: 500
        onClicked: root.homeClicked()
        implicitWidth: 30; implicitHeight: 30
        icon.source: "../icons/view-home.svg"
        icon.width: 18; icon.height: 18
        icon.color: Style.viewIcon
        background: Rectangle {
            radius: width / 2
            color: parent.hovered ? Style.viewActive : Style.viewTray
            border.color: Style.viewTrayBorder
        }
    }
}
