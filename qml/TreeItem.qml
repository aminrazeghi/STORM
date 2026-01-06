import QtQuick

Item {
    property string text: ""
    property int indent: 5
    property bool isCategory: false
    property bool isOpen: false
    property int pageIndex: -1

    width: parent.width
    height: 28

    Rectangle {
        anchors.fill: parent
        //color: mainStack.currentIndex === pageIndex && !isCategory ? "#cce8ff" : "transparent"
    }

    Row {
        anchors.fill: parent
        leftPadding: indent
        spacing: 5

        Text {
            text: isCategory ? (isOpen ? "▼" : "►") : "•"
            font.pixelSize: 10
            anchors.verticalCenter: parent.verticalCenter
            color: Style.textColor
        }

        Text {
            text: parent.parent.text
            font.bold: isCategory
            font.pixelSize: 12
            anchors.verticalCenter: parent.verticalCenter
            color: Style.textColor
            //color: (mainStack.currentIndex === pageIndex && !isCategory) ? "#005a9e" : "black"
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: {
            if (isCategory) {
                isOpen = !isOpen; // Toggle the open state
            } else if (pageIndex !== -1) {
                //mainStack.currentIndex = pageIndex;
            }
        }
    }
}
