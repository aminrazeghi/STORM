import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

// How finely a STEP file's surfaces become triangles, asked before it is converted: how far
// a triangle may stray from the surface, and the angle between neighbouring ones on a curve.
// Asked for a STEP file imported as STL (a build that keeps no CAD), and for the project's
// CAD items that meshing needs as STLs (startConversion). The values last for the session.
Dialog {
    id: root
    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(560, Overlay.overlay ? Overlay.overlay.width - 40 : 560)
    padding: 0

    property string file: ""
    // The CAD items to convert, for meshing; empty for an import
    property var convertIds: []
    readonly property bool converting: convertIds.length > 0
    property double deviation: 0.05
    // "%" of the model's diagonal, or "mm"
    property string deviationUnit: "%"
    property double angle: 15
    signal importRequested(string file, var options)
    signal convertRequested(var ids, var options)

    readonly property var presets: [
        { id: "Coarse", deviation: 0.2, angle: 30 },
        { id: "Medium", deviation: 0.05, angle: 15 },
        { id: "Fine", deviation: 0.01, angle: 6 }
    ]
    readonly property string preset: {
        if (deviationUnit !== "%")
            return ""
        const found = presets.find(function(entry) { return entry.deviation === deviation && entry.angle === angle })
        return found ? found.id : ""
    }
    readonly property bool acceptable: deviation > 0 && angle > 0 && angle <= 90

    function start(path) {
        file = path
        convertIds = []
        open()
    }
    function startConversion(ids, why) {
        file = ""
        convertIds = ids
        reason = why || ""
        open()
    }
    // Why it is asked now, such as a tool that works on STL; empty on entering Meshing
    property string reason: ""

    background: Rectangle { color: Style.backgroundColor; border.color: Style.handleColor; radius: 6 }

    header: ColumnLayout {
        spacing: 0
        Label {
            Layout.fillWidth: true
            Layout.margins: 14
            Layout.bottomMargin: 10
            text: root.converting ? (root.reason !== "" ? qsTr("Convert to STL?") : qsTr("Convert to STL for Meshing"))
                                  : qsTr("Import STEP: %1").arg(decodeURIComponent(root.file.substring(root.file.lastIndexOf("/") + 1)))
            color: Style.white
            font.pixelSize: 14
            font.bold: true
            elide: Text.ElideMiddle
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.handleColor }
    }

    contentItem: ColumnLayout {
        spacing: 0

        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.rightMargin: 18
            Layout.topMargin: 14
            visible: root.converting
            wrapMode: Text.Wrap
            color: Style.textColor
            font.pixelSize: 12
            text: (root.reason !== "" ? root.reason + "\n\n" : "")
                  + qsTr("%1 will be converted to STL: a part's bodies become its parts, and a fluid domain's walls and ports its patches. The CAD stays in the project, to extract its fluid again.")
                  .arg(root.convertIds.length <= 6 ? root.convertIds.join(", ")
                       : qsTr("%1, and %2 more").arg(root.convertIds.slice(0, 5).join(", ")).arg(root.convertIds.length - 5))
        }

        GridLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.rightMargin: 18
            Layout.topMargin: 14
            columns: 2
            columnSpacing: 16
            rowSpacing: 12

            Label { text: qsTr("Tessellation"); color: Style.textColor; font.pixelSize: 12 }
            UnitButtonRow {
                Layout.fillWidth: true
                units: root.presets
                current: root.preset
                onChosen: function(id) {
                    const chosen = root.presets.find(function(entry) { return entry.id === id })
                    root.deviationUnit = "%"
                    root.deviation = chosen.deviation
                    root.angle = chosen.angle
                }
            }

            Label { text: qsTr("Deviation"); color: Style.textColor; font.pixelSize: 12 }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                NumberField {
                    Layout.fillWidth: true
                    value: root.deviation
                    evaluates: false
                    onEdited: function(number) { root.deviation = number }
                }
                UnitButtonRow {
                    implicitWidth: 120
                    units: [{ id: "%" }, { id: "mm" }]
                    current: root.deviationUnit
                    onChosen: function(id) { root.deviationUnit = id }
                }
            }

            Label { text: qsTr("Angle (°)"); color: Style.textColor; font.pixelSize: 12 }
            NumberField {
                Layout.fillWidth: true
                value: root.angle
                evaluates: false
                onEdited: function(number) { root.angle = number }
            }
        }

        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.rightMargin: 18
            Layout.topMargin: 12
            wrapMode: Text.Wrap
            color: Style.mutedText
            font.pixelSize: 11
            text: qsTr("Deviation is how far a triangle may lie from the surface, in % of the model's diagonal or in mm. Angle is the most two neighbouring triangles on a curved face may turn. Smaller values follow curves more closely, with more triangles and a slower import.")
        }
        Label {
            Layout.fillWidth: true
            Layout.leftMargin: 18
            Layout.topMargin: 6
            visible: !root.acceptable
            color: Style.errorColor
            font.pixelSize: 11
            text: qsTr("The deviation must be above 0, and the angle between 0 and 90°.")
        }

        Item { Layout.preferredHeight: 22 }

        RowLayout {
            Layout.alignment: Qt.AlignRight
            Layout.rightMargin: 14
            Layout.bottomMargin: 14
            spacing: 6
            AppButton { text: root.converting ? qsTr("Not Now") : qsTr("Cancel"); implicitWidth: 80; onClicked: root.close() }
            AppButton {
                text: root.converting ? qsTr("Convert Now") : qsTr("Import")
                implicitWidth: 80
                primary: true
                enabled: root.acceptable
                onClicked: {
                    // Asked before closing, so onClosed sees the conversion under way
                    const options = { deviation: root.deviation, deviationUnit: root.deviationUnit, angle: root.angle }
                    if (root.converting)
                        root.convertRequested(root.convertIds, options)
                    else
                        root.importRequested(root.file, options)
                    root.close()
                }
            }
        }
    }
}
