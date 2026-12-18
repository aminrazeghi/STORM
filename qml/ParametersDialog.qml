import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import AppConfig
import PhysicsSetup
import "."

// The project's parameters: named values and expressions of them (Uin 10, Re Uin*D/nu),
// which any number of the Meshing, Physics, Boundary Conditions, Numerics, and Run tabs can use.
// The case's files refer to them (system/caseParameters, $Uin, #eval or #calc), so they
// can be changed there by hand too. Named lists the parameters, key ones first (★, also
// in the project tree); Expressions the settings given by one. Edits apply as each field
// is left, or on OK; Cancel puts back the parameters and expressions as they were.
Dialog {
    id: root
    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(960, Overlay.overlay ? Overlay.overlay.width - 40 : 960)
    height: Math.min(600, Overlay.overlay ? Overlay.overlay.height - 40 : 600)
    padding: 0
    closePolicy: Popup.CloseOnEscape

    // A section to show for a setting: tab, tool, and the patch or region it is of
    signal sectionRequested(string tab, string tool, string region, string patch)

    // [{name, was, expression, unit, comment, key}]: was is the name the project has
    property var rows: []
    // PhysicsSetup.evaluateParameters of rows: [{name, nameError, value, error, unitWarning}]
    property var results: []
    property bool live: true
    property string message: ""
    property string filter: ""
    property int tab: 0
    property int chosen: -1
    property bool finished: false
    readonly property var columns: [22, 130, 210, 84, 76, 150, 64, 26]
    readonly property var settingColumns: [330, 220, 90]

    function load() {
        rows = PhysicsSetup.parameterList.map(function(p) {
            return { name: p.name, was: p.name, expression: p.expression, unit: p.unit || "", comment: p.comment || "", key: p.key === true }
        })
        evaluate()
    }
    function evaluate() { results = PhysicsSetup.evaluateParameters(JSON.stringify(rows)) }
    function apply() {
        message = PhysicsSetup.setParametersJson(JSON.stringify(rows))
        if (message !== "")
            return false
        rows = rows.map(function(row) { return Object.assign({}, row, { was: row.name }) })
        return true
    }
    function edit(index, field, value) {
        const next = rows.slice()
        next[index] = Object.assign({}, next[index])
        next[index][field] = value
        rows = next
        evaluate()
        if (live)
            apply()
    }
    function freeName() {
        for (let i = 1; ; ++i) {
            const name = "p" + i
            if (!rows.some(function(row) { return row.name === name }))
                return name
        }
    }
    function add() {
        rows = rows.concat([{ name: freeName(), was: "", expression: "0", unit: "", comment: "", key: false }])
        evaluate()
        if (live)
            apply()
        chosen = rows.length - 1
        tab = 0
    }
    function remove(index) {
        rows = rows.filter(function(row, i) { return i !== index })
        chosen = -1
        evaluate()
        if (live)
            apply()
    }
    function matches(index) {
        if (filter === "")
            return true
        const row = rows[index]
        const wanted = filter.toLowerCase()
        return [row.name, row.expression, row.unit, row.comment].some(function(text) { return (text || "").toLowerCase().indexOf(wanted) >= 0 })
    }
    function countIn(key) {
        let count = 0
        for (let i = 0; i < rows.length; ++i)
            count += (rows[i].key === key && matches(i)) ? 1 : 0
        return count
    }
    // Rows read from a file: replacing those of the same name, the rest added
    function merge(read) {
        const next = rows.slice()
        for (const row of read) {
            const at = next.findIndex(function(existing) { return existing.name === row.name })
            const merged = { name: row.name, expression: row.expression, unit: row.unit || "", comment: row.comment || "", key: row.key === true }
            if (at >= 0)
                next[at] = Object.assign({}, next[at], merged, { key: next[at].key || merged.key })
            else
                next.push(Object.assign({ was: "" }, merged))
        }
        rows = next
        evaluate()
        if (live)
            apply()
    }
    // Where a setting is edited: its tab and section, and its region and patch
    // The Meshing tab's section with a setting
    function meshSection(group, pointer) {
        const first = pointer.split("/")[0]
        if (group === "blockMesh")
            return "background"
        if (group === "snappyHexMesh")
            return first === "location" || first === "regions" ? "location" : first.startsWith("region") ? "box"
                   : first.startsWith("feature") ? "features" : "patches"
        return first === "boundaryLayers" ? "cf-layers" : first === "anisotropicSources" ? "cf-anisotropic"
               : first === "improve" || first === "qualityLimits" ? "cf-improve" : first === "featureAngle" ? "cf-surfaces"
               : ["localRefinement", "patchCellSize", "subsetCellSize", "objectRefinements", "surfaceRefinements", "edgeRefinements"].indexOf(first) >= 0
                 ? "cf-refine" : "cf-mesh"
    }
    function show(key) {
        const path = key.split("#")[0], pointer = key.split("#")[1] || ""
        const parts = path.split("/")
        let region = "", patch = "", tab = "physics", tool = "transport"
        if (parts[0] === "case") {
            tab = "run"; tool = "controls"
        } else if (parts[0] === "mesh") {
            tab = "mesh"; tool = meshSection(parts[1], pointer)
        } else if (parts[0] === "materials") {
            if ((PhysicsSetup.solverInfo.modules || []).indexOf("vof") >= 0)
                tool = "phases"
        } else if (parts[0] === "interfaces") {
            tab = "boundaries"; tool = "patches"
        } else if (parts[0] === "regions") {
            region = parts[1] || ""
            const what = parts[2] || ""
            if (what === "patches") { tab = "boundaries"; tool = "patches"; patch = parts[3] || "" }
            else if (what === "initialFields" || what === "initialization") { tab = "boundaries"; tool = "initial" }
            else if (what === "numerics") { tab = "numerics"; tool = "advanced" }
            else if (what === "addons.heatSource") { tool = "heat-sources" }
            else if (what.indexOf("addons.") === 0) { tab = "run"; tool = "monitors" }
            else if (what === "operating") { tool = "operating" }
            else if (what === "phases" || what === "pairs") { tool = "phases" }
            else if (what === "modules") {
                const module = parts[3] || ""
                tool = module === "turbulence" ? "turbulence" : module === "gravity" ? "gravity" : module === "vof" ? "phases" : "transport"
            }
        }
        finish(true)
        sectionRequested(tab, tool, region, patch)
    }
    // OK applies; Cancel puts back what the window opened with
    function finish(keep) {
        if (finished)
            return
        if (keep && !apply())
            return
        finished = true
        if (!keep)
            PhysicsSetup.cancelParameterEdit()
        close()
    }

    onAboutToShow: {
        finished = false
        message = ""
        filter = ""
        chosen = -1
        PhysicsSetup.beginParameterEdit()
        load()
    }
    // Esc, or closed some other way: as Cancel
    onClosed: if (!finished) { finished = true; PhysicsSetup.cancelParameterEdit() }

    background: Rectangle { color: Style.backgroundColor; border.color: Style.handleColor; radius: 6 }

    header: ColumnLayout {
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 12
            Layout.bottomMargin: 6
            spacing: 8
            Label { text: "ƒ(x)"; color: Style.lightBlue; font.italic: true; font.pixelSize: 15; font.family: "serif" }
            Label { text: qsTr("Parameters"); color: Style.white; font.pixelSize: 14; font.bold: true }
            Item { Layout.fillWidth: true }
            ToolButton { text: "✕"; onClicked: root.finish(false); ToolTip.text: qsTr("Cancel"); ToolTip.visible: hovered }
        }
        // The two lists
        RowLayout {
            Layout.leftMargin: 12
            spacing: 18
            Repeater {
                model: [qsTr("Named  %1").arg(root.rows.length), qsTr("Expressions  %1").arg(PhysicsSetup.expressionSettings.length)]
                ColumnLayout {
                    required property string modelData
                    required property int index
                    spacing: 4
                    Label {
                        id: tabLabel
                        text: modelData
                        color: root.tab === index ? Style.white : Style.mutedText
                        font.pixelSize: 12
                        font.bold: root.tab === index
                        TapHandler { onTapped: root.tab = index }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                    }
                    Rectangle { Layout.preferredWidth: tabLabel.implicitWidth; implicitHeight: 2; color: root.tab === index ? Style.highlightColor : "transparent" }
                }
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.handleColor }
    }

    contentItem: ColumnLayout {
        spacing: 0

        // Files and the filter
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 10
            Layout.bottomMargin: 6
            spacing: 6
            visible: root.tab === 0
            AppButton { text: qsTr("+ Add"); onClicked: root.add() }
            ToolButton {
                text: "…"
                onClicked: moreMenu.popup()
                Menu {
                    id: moreMenu
                    MenuItem { text: qsTr("Export OpenFOAM Dictionary…"); onTriggered: root.exportAs("dictionary") }
                    MenuItem {
                        text: qsTr("Sort by Name")
                        onTriggered: {
                            root.rows = root.rows.slice().sort(function(a, b) { return a.name.localeCompare(b.name) })
                            root.evaluate()
                            if (root.live)
                                root.apply()
                        }
                    }
                }
            }
            AppButton { text: qsTr("Import…"); onClicked: importDialog.open() }
            AppButton { text: qsTr("Export CSV"); onClicked: root.exportAs("csv") }
            AppButton { text: qsTr("Export JSON"); onClicked: root.exportAs("json") }
            Item { Layout.fillWidth: true }
            TextField {
                Layout.preferredWidth: 200
                placeholderText: qsTr("Filter")
                placeholderTextColor: Style.mutedText
                color: Style.white
                font.pixelSize: 11
                implicitHeight: 26
                onTextChanged: root.filter = text.trim()
                background: Rectangle { radius: 4; color: Style.fieldColor; border.color: parent.activeFocus ? Style.highlightColor : Style.handleColor }
            }
        }

        // ── Named ──
        ParameterTableHeader {
            Layout.fillWidth: true
            visible: root.tab === 0 && root.rows.length > 0
            columns: root.columns
            titles: ["", qsTr("Name"), qsTr("Expression"), qsTr("Value"), qsTr("Unit"), qsTr("Comment"), qsTr("Used by"), ""]
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.tab === 0 && root.rows.length > 0
            clip: true
            contentWidth: availableWidth
            ColumnLayout {
                width: parent.width
                spacing: 1
                ParameterGroupHeader {
                    Layout.fillWidth: true
                    title: qsTr("Key parameters")
                    note: root.countIn(true) === 0 ? qsTr("Pin the parameters you change most with the star, and they collect here, and in the project tree.") : ""
                }
                Repeater {
                    model: root.rows.length
                    ParameterRow {
                        required property int index
                        Layout.fillWidth: true
                        Layout.leftMargin: 6
                        Layout.rightMargin: 6
                        visible: root.rows[index] !== undefined && root.rows[index].key === true && root.matches(index)
                        row: root.rows[index] || ({})
                        result: root.results[index] || ({})
                        users: root.rows[index] && root.rows[index].was ? PhysicsSetup.parameterUsers(root.rows[index].was) : []
                        columns: root.columns
                        chosen: root.chosen === index
                        onChanged: function(field, value) { root.edit(index, field, value) }
                        onRemoveRequested: root.remove(index)
                        onChooseRequested: root.chosen = index
                        onUserChosen: function(user) { root.goToUser(user) }
                    }
                }
                ParameterGroupHeader {
                    Layout.fillWidth: true
                    title: qsTr("Named")
                    note: root.countIn(false) === 0 ? (root.filter !== "" ? qsTr("No matching rows.") : qsTr("Every parameter is a key one.")) : ""
                }
                Repeater {
                    model: root.rows.length
                    ParameterRow {
                        required property int index
                        Layout.fillWidth: true
                        Layout.leftMargin: 6
                        Layout.rightMargin: 6
                        visible: root.rows[index] !== undefined && root.rows[index].key !== true && root.matches(index)
                        row: root.rows[index] || ({})
                        result: root.results[index] || ({})
                        users: root.rows[index] && root.rows[index].was ? PhysicsSetup.parameterUsers(root.rows[index].was) : []
                        columns: root.columns
                        chosen: root.chosen === index
                        onChanged: function(field, value) { root.edit(index, field, value) }
                        onRemoveRequested: root.remove(index)
                        onChooseRequested: root.chosen = index
                        onUserChosen: function(user) { root.goToUser(user) }
                    }
                }
                Label {
                    Layout.leftMargin: 12
                    Layout.topMargin: 6
                    Layout.bottomMargin: 10
                    text: qsTr("+ Add parameter")
                    color: Style.lightBlue
                    font.pixelSize: 11
                    font.underline: addHover.hovered
                    HoverHandler { id: addHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: root.add() }
                }
            }
        }
        // Nothing named yet
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.tab === 0 && root.rows.length === 0
            spacing: 12
            Item { Layout.fillHeight: true }
            Label {
                Layout.alignment: Qt.AlignHCenter
                Layout.maximumWidth: 460
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                color: Style.textColor
                font.pixelSize: 12
                text: qsTr("Nothing is named yet. Name the values you will want to change, such as an inlet's speed, then use them in any setting: type an expression such as 2*Uin in its field, or right-click a number and make a parameter of it.")
            }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: 8
                AppButton { text: qsTr("Add a Parameter"); primary: true; onClicked: root.add() }
                AppButton { text: qsTr("Import…"); onClicked: importDialog.open() }
            }
            Item { Layout.fillHeight: true }
        }

        // ── Expressions ──
        ParameterTableHeader {
            Layout.fillWidth: true
            Layout.topMargin: 8
            visible: root.tab === 1 && PhysicsSetup.expressionSettings.length > 0
            columns: root.settingColumns
            titles: [qsTr("Setting"), qsTr("Expression"), qsTr("Value")]
        }
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.tab === 1 && PhysicsSetup.expressionSettings.length > 0
            clip: true
            contentWidth: availableWidth
            ColumnLayout {
                width: parent.width
                spacing: 1
                Repeater {
                    model: PhysicsSetup.expressionSettings
                    ExpressionSettingRow {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.leftMargin: 6
                        Layout.rightMargin: 6
                        setting: modelData
                        columns: root.settingColumns
                        onGoTo: function(key) { root.show(key) }
                    }
                }
            }
        }
        Label {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 40
            visible: root.tab === 1 && PhysicsSetup.expressionSettings.length === 0
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
            color: Style.textColor
            font.pixelSize: 12
            text: qsTr("No setting is given by an expression yet. Type one, such as 2*Uin, in a number field of the Meshing, Physics, Boundary Conditions, Numerics, or Run tabs, or choose a parameter from the ▾ beside it; it is blue there and listed here.")
        }

        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Style.handleColor }
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 10
            spacing: 10
            Label {
                Layout.fillWidth: true
                text: root.message !== "" ? root.message
                      : qsTr("The case's files refer to these: system/caseParameters, which can be edited by hand too.")
                color: root.message !== "" ? Style.errorColor : Style.mutedText
                font.pixelSize: 11
                elide: Text.ElideRight
                ToolTip.text: text
                ToolTip.visible: messageHover.hovered
                HoverHandler { id: messageHover }
            }
            AppCheckBox {
                text: qsTr("Apply each change as you leave its field")
                checked: root.live
                onToggled: {
                    root.live = checked
                    if (checked)
                        root.apply()
                }
            }
            AppButton { text: qsTr("Cancel"); implicitWidth: 80; onClicked: root.finish(false) }
            AppButton { text: qsTr("OK"); primary: true; implicitWidth: 80; onClicked: root.finish(true) }
        }
    }

    // A parameter's user: another parameter is chosen, a setting shown
    function goToUser(user) {
        if (user.key.indexOf("parameter:") === 0) {
            const name = user.key.slice(10)
            chosen = rows.findIndex(function(row) { return row.was === name })
        } else {
            show(user.key)
        }
    }

    property string exportKind: ""
    function exportAs(kind) {
        if (!apply())
            return
        exportKind = kind
        exportDialog.nameFilters = kind === "csv" ? [qsTr("CSV (*.csv)")] : kind === "json" ? [qsTr("JSON (*.json)")]
                                                                     : [qsTr("OpenFOAM dictionary (*)")]
        exportDialog.defaultSuffix = kind === "csv" ? "csv" : kind === "json" ? "json" : ""
        exportDialog.currentFile = kind === "dictionary" ? "caseParameters" : "parameters." + kind
        exportDialog.open()
    }
    FileDialog {
        id: exportDialog
        title: qsTr("Export Parameters")
        fileMode: FileDialog.SaveFile
        onAccepted: root.message = PhysicsSetup.exportParameters(selectedFile)
    }
    FileDialog {
        id: importDialog
        title: qsTr("Import Parameters")
        nameFilters: [qsTr("Parameters (*.csv *.json caseParameters *)"), qsTr("CSV (*.csv)"), qsTr("JSON (*.json)"), qsTr("All files (*)")]
        onAccepted: {
            const read = PhysicsSetup.readParametersFile(selectedFile)
            if (read.rows && read.rows.length > 0)
                root.merge(read.rows)
            root.message = read.error || (read.rows && read.rows.length === 0 ? qsTr("No parameters were found in that file.") : "")
        }
    }
}
