import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Window {
    id: aboutWindow
    // The release version: a tag v<version> must match it (.github/workflows/build.yml)
    readonly property string version: "0.1.1"
    title: qsTr("About Ryujin")
    width: 500
    height: 300
    minimumWidth: 400
    minimumHeight: 300
    visible: false
    flags: Qt.Dialog
    modality: Qt.ApplicationModal
    color: Style.backgroundColor

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 15

        Image {
            id: logo
            source: "../icons/icons/ryujin_emblem.svg"
            sourceSize: Qt.size(128, 128)
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: 64
            Layout.preferredHeight: 64
            fillMode: Image.PreserveAspectFit
        }

        Label {
            text: "Ryujin"
            font.pixelSize: 24
            font.bold: true
            color: Style.textColor
            Layout.alignment: Qt.AlignHCenter
        }

        Label {
            text: "A desktop GUI for OpenFOAM simulations\nPreviously known as STORM"
            font.pixelSize: 14
            color: Style.textColor
            Layout.alignment: Qt.AlignHCenter
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        Label {
            text: "Version " + aboutWindow.version
            font.pixelSize: 12
            color: Style.textColor
            opacity: 0.7
            Layout.alignment: Qt.AlignHCenter
        }

        Label {
            text: "Author: Amin Razeghi"
            font.pixelSize: 14
            color: Style.textColor
            Layout.alignment: Qt.AlignHCenter
        }

        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: 5
            Label {
                text: "GitHub:"
                color: Style.textColor
            }
            Text {
                text: "<html><a href='https://github.com/aminrazeghi/STORM'>aminrazeghi/STORM</a></html>"
                // text: "https://github.com/aminrazeghi/STORM"
                onLinkActivated: (link) => Qt.openUrlExternally(link)
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.NoButton
                    cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor
                }
            }
        }


    }
}
