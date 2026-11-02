import QtQuick

// A window with no frame still resizes by its edges and corners
Item {
    id: root

    required property var window
    readonly property int size: 5

    Repeater {
        model: [
            { edges: Qt.LeftEdge, cursor: Qt.SizeHorCursor },
            { edges: Qt.RightEdge, cursor: Qt.SizeHorCursor },
            { edges: Qt.TopEdge, cursor: Qt.SizeVerCursor },
            { edges: Qt.BottomEdge, cursor: Qt.SizeVerCursor },
            { edges: Qt.LeftEdge | Qt.TopEdge, cursor: Qt.SizeFDiagCursor },
            { edges: Qt.RightEdge | Qt.BottomEdge, cursor: Qt.SizeFDiagCursor },
            { edges: Qt.RightEdge | Qt.TopEdge, cursor: Qt.SizeBDiagCursor },
            { edges: Qt.LeftEdge | Qt.BottomEdge, cursor: Qt.SizeBDiagCursor }
        ]
        MouseArea {
            required property var modelData
            readonly property bool atLeft: modelData.edges & Qt.LeftEdge
            readonly property bool atRight: modelData.edges & Qt.RightEdge
            readonly property bool atTop: modelData.edges & Qt.TopEdge
            readonly property bool atBottom: modelData.edges & Qt.BottomEdge
            x: atRight ? root.width - root.size : 0
            y: atBottom ? root.height - root.size : 0
            width: atLeft || atRight ? root.size : root.width
            height: atTop || atBottom ? root.size : root.height
            cursorShape: modelData.cursor
            onPressed: root.window.startSystemResize(modelData.edges)
        }
    }
}
