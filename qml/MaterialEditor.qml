import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import PhysicsSetup
import "."

// The material of a region or a phase: its properties, which the database (STORM's
// starter materials, such as air and water) fills in; changing a starter material's
// property makes a copy of the user's
ColumnLayout {
    id: root

    // regions/<r>, or a phase's item path
    property string ownerPath: ""
    property string kind: ""
    property string name: ""
    property var properties: []

    readonly property var materials: kind !== "" ? PhysicsSetup.materials(kind) : []
    // The database's materials of the kind (fluids.json, solids.json)
    readonly property var database: materials.filter(function(material) { return !material.user })
    readonly property var current: database.find(function(material) { return material.name === root.name })
    // The database's rows for the menu: each category's heading, then its materials
    readonly property var menuRows: {
        var order = ["gas", "liquid", "nonNewtonianLiquid", "polymerMelt", "metal", "polymer", "other", ""]
        var rows = []
        order.forEach(function(category) {
            var inCategory = root.database.filter(function(material) {
                return (material.category || "") === category || (category === "" && order.indexOf(material.category || "") < 0)
            })
            if (inCategory.length === 0)
                return
            rows.push({ heading: root.categoryLabel(category) })
            inCategory.forEach(function(material) { rows.push({ material: material }) })
        })
        return rows
    }

    function categoryLabel(category) {
        switch (category) {
        case "gas": return qsTr("Gases")
        case "liquid": return qsTr("Liquids")
        case "nonNewtonianLiquid": return qsTr("Non-Newtonian liquids")
        case "polymerMelt": return qsTr("Polymer melts")
        case "metal": return qsTr("Metals")
        case "polymer": return qsTr("Polymers")
        case "other": return qsTr("Other solids")
        default: return qsTr("Other")
        }
    }
    // "190 °C" for a melt's values
    function temperature(material) {
        return material && material.T !== undefined ? qsTr("%1 °C").arg(Math.round((material.T - 273.15) * 10) / 10) : ""
    }

    spacing: 4

    // The values in use, and where they came from; the database fills them in at once
    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        Label {
            Layout.fillWidth: true
            text: qsTr("Values of %1").arg(root.name || qsTr("the material"))
            font.pixelSize: 11
            color: Style.textColor
            elide: Text.ElideRight
        }
        AppButton {
            id: databaseButton
            text: qsTr("From Database ▾")
            implicitHeight: 26
            enabled: root.database.length > 0
            onClicked: databaseMenu.popup(databaseButton, 0, databaseButton.height)
        }
        Menu {
            id: databaseMenu
            Repeater {
                model: root.menuRows
                MenuItem {
                    required property var modelData
                    readonly property var material: modelData.material
                    text: material ? (root.temperature(material) ? material.name + "  ·  " + root.temperature(material) : material.name)
                                   : modelData.heading
                    font.bold: !material
                    enabled: !!material
                    checkable: !!material
                    checked: !!material && material.name === root.name
                    ToolTip.text: material ? (material.note || material.source || "") : ""
                    ToolTip.visible: hovered && ToolTip.text !== ""
                    ToolTip.delay: 500
                    onTriggered: PhysicsSetup.setValueJson(root.ownerPath + "/material", JSON.stringify(material.name))
                }
            }
        }
    }
    // What the database says of the material in use: its temperature and its source
    Label {
        Layout.fillWidth: true
        visible: !!root.current && text !== ""
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: root.current ? [root.temperature(root.current) ? qsTr("At %1").arg(root.temperature(root.current)) : "",
                              root.current.source || ""].filter(function(part) { return part !== "" }).join(" · ") : ""
    }
    Repeater {
        model: root.properties
        ParameterField {
            required property var modelData
            Layout.fillWidth: true
            spec: modelData
            writes: false
            ofMaterial: true
            onEdited: function(value) { PhysicsSetup.setMaterialProperty(root.ownerPath, modelData.key, value) }
        }
    }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        font.pixelSize: 10
        color: Style.mutedText
        text: qsTr("Changing a value makes the material this project's own; the database's stays as it is.")
    }
}
