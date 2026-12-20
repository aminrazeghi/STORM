import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl
import QtQuick.Layouts
import AppConfig
import "."

// Preferences, as a window of its own: pages in a sidebar (General; Look: Appearance,
// Graphics; Tools: OpenFOAM, ParaView), each a list of sections that fold, and a search
// over every section. Changes show at once; Cancel (or ✕, or Esc) puts back what was
// there when the window opened or at the last Apply, and OK keeps them.
Window {
    id: root
    title: qsTr("Preferences")
    width: 960
    height: 680
    minimumWidth: 760
    minimumHeight: 480
    visible: false
    flags: Qt.Dialog | Qt.FramelessWindowHint
    modality: Qt.ApplicationModal
    color: "transparent"

    property string page: "general"
    property string query: ""

    readonly property var pages: [
        { id: "general", title: qsTr("General"), group: "", icon: "../icons/app-settings.svg",
          subtitle: qsTr("Where projects go, how .storm files open, and updates.") },
        { id: "appearance", title: qsTr("Appearance"), group: qsTr("Look"), icon: "../icons/pref-appearance.svg",
          subtitle: qsTr("The theme of the window and the 3D view.") },
        { id: "graphics", title: qsTr("Graphics"), group: qsTr("Look"), icon: "../icons/pref-graphics.svg",
          subtitle: qsTr("How the 3D view draws.") },
        { id: "openfoam", title: qsTr("OpenFOAM"), group: qsTr("Tools"), icon: "../icons/pref-openfoam.svg",
          subtitle: qsTr("The OpenFOAM STORM meshes and solves with.") },
        { id: "paraview", title: qsTr("ParaView"), group: qsTr("Tools"), icon: "../icons/pref-paraview.svg",
          subtitle: qsTr("The program Open in ParaView starts.") }
    ]
    // Every section, with the words a search finds it by
    readonly property var sections: [
        { page: "general", title: qsTr("Projects"), words: "folder directory location new projects examples default" },
        { page: "general", title: qsTr("Project files"), words: ".storm file association double click open system mime launcher" },
        { page: "general", title: qsTr("Updates"), words: "update check github release version appimage installer" },
        { page: "appearance", title: qsTr("Theme"), words: "theme dark light colour color palette look" },
        { page: "graphics", title: qsTr("3D view"), words: "frame rate fps render debug view triangles performance" },
        { page: "openfoam", title: qsTr("In use"), words: "openfoam shipped installed version esi opencfd foundation validate check" },
        { page: "openfoam", title: qsTr("Installations found"), words: "openfoam detected installed versions list" },
        { page: "openfoam", title: qsTr("Another installation"), words: "openfoam path bashrc browse custom folder directory" },
        { page: "paraview", title: qsTr("Program"), words: "paraview executable path results postprocessing program" }
    ]

    function pageTitle(id) {
        for (const p of pages)
            if (p.id === id) return p.title
        return ""
    }
    function matches(section) {
        const text = (section.title + " " + section.words + " " + pageTitle(section.page)).toLowerCase()
        return query.toLowerCase().split(/\s+/).every(function(word) { return word === "" || text.indexOf(word) >= 0 })
    }
    function sectionShown(page, title) {
        if (query.trim() === "")
            return page === root.page
        for (const s of sections)
            if (s.page === page && s.title === title) return matches(s)
        return false
    }
    function pageShown(id) {
        return query.trim() === "" ? id === page : pageMatches(id)
    }
    function pageMatches(id) {
        return sections.some(function(s) { return s.page === id && matches(s) })
    }
    readonly property int found: query.trim() === "" ? 0 : sections.filter(matches).length
    readonly property var current: pages.find(function(p) { return p.id === root.page }) || pages[0]

    function showMessage(title, text) {
        messageDialog.title = title
        messageLabel.text = text
        messageDialog.open()
    }

    // ── What Cancel goes back to ──────────────────────────────────────────
    property var saved: ({})
    function settings() {
        return {
            theme: ConfigManager.theme,
            useShippedOpenFoam: ConfigManager.useShippedOpenFoam,
            openFoamPath: ConfigManager.openFoamPath,
            paraviewPath: ConfigManager.paraviewPath,
            projectsDirectory: ConfigManager.projectsDirectory,
            showFrameRate: ConfigManager.showFrameRate,
            checkForUpdates: ConfigManager.checkForUpdates
        }
    }
    readonly property bool changed: {
        const now = settings()
        for (const key in saved)
            if (saved[key] !== now[key]) return true
        return false
    }
    function keep() { saved = settings() }
    function putBack() {
        for (const key in saved)
            if (ConfigManager[key] !== saved[key]) ConfigManager[key] = saved[key]
    }
    function cancel() { putBack(); close() }

    function restorePageDefaults() {
        switch (page) {
        case "general":
            ConfigManager.projectsDirectory = ConfigManager.defaultProjectsDirectory
            ConfigManager.checkForUpdates = true
            break
        case "appearance":
            ConfigManager.theme = "storm-dark"
            break
        case "graphics":
            ConfigManager.showFrameRate = ConfigManager.frameRateByDefault
            break
        case "openfoam":
            if (ConfigManager.shippedOpenFoamPath !== "")
                ConfigManager.useShippedOpenFoam = true
            else if (ConfigManager.openFoamPaths.length > 0)
                ConfigManager.openFoamPath = ConfigManager.openFoamPaths[0]
            break
        case "paraview":
            ConfigManager.paraviewPath = ""
            break
        }
    }

    onVisibleChanged: {
        if (!visible)
            return
        keep()
        query = ""
        search.text = ""
        // A frameless window is placed by us: centred on the one it belongs to
        if (transientParent) {
            x = transientParent.x + (transientParent.width - width) / 2
            y = transientParent.y + Math.max(0, (transientParent.height - height) / 2)
        }
        requestActivate()
    }

    Shortcut { sequence: "Ctrl+F"; onActivated: search.forceActiveFocus() }
    Shortcut { sequence: "Esc"; onActivated: search.activeFocus && search.text !== "" ? search.clear() : root.cancel() }

    Rectangle {
        anchors.fill: parent
        radius: 10
        color: Style.backgroundColor
        border.color: Style.handleColor
        clip: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 1
            spacing: 0

            // ── Header: the title, which moves the window, the search, and ✕ ──
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 54
                color: Style.titleBarColor
                radius: 10
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 10; color: parent.color }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Style.handleColor }
                DragHandler { target: null; onActiveChanged: if (active) root.startSystemMove() }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 18
                    anchors.rightMargin: 12
                    spacing: 10
                    IconImage { sourceSize: Qt.size(20, 20); source: "../icons/app-settings.svg"; color: Style.highlightColor }
                    Text { text: qsTr("Preferences"); color: Style.white; font.pixelSize: 16; font.bold: true }
                    Item { Layout.fillWidth: true }
                    TextField {
                        id: search
                        Layout.preferredWidth: 300
                        implicitHeight: 34
                        leftPadding: 34
                        rightPadding: 62
                        placeholderText: qsTr("Search preferences")
                        placeholderTextColor: Style.mutedText
                        color: Style.white
                        font.pixelSize: 13
                        selectByMouse: true
                        onTextChanged: root.query = text
                        background: Rectangle {
                            radius: 6
                            color: Style.fieldColor
                            border.color: search.activeFocus ? Style.highlightColor : Style.handleColor
                            IconImage {
                                x: 11
                                anchors.verticalCenter: parent.verticalCenter
                                sourceSize: Qt.size(16, 16)
                                source: "../icons/pref-search.svg"
                                color: Style.mutedText
                            }
                            Rectangle {
                                anchors.right: parent.right
                                anchors.rightMargin: 7
                                anchors.verticalCenter: parent.verticalCenter
                                width: keyText.implicitWidth + 12
                                height: 20
                                radius: 4
                                color: Style.hoverColor
                                border.color: Style.handleColor
                                Text {
                                    id: keyText
                                    anchors.centerIn: parent
                                    text: search.text !== "" ? "Esc" : "Ctrl F"
                                    color: Style.textColor
                                    font.family: "monospace"
                                    font.pixelSize: 11
                                }
                            }
                        }
                    }
                    ToolButton {
                        implicitWidth: 34
                        implicitHeight: 34
                        icon.source: "../icons/app-close.svg"
                        icon.color: Style.textColor
                        icon.width: 16
                        icon.height: 16
                        onClicked: root.cancel()
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Close without keeping the changes")
                        ToolTip.delay: 400
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                // ── Sidebar: the pages, grouped, and where settings are saved ──
                Rectangle {
                    Layout.preferredWidth: 236
                    Layout.fillHeight: true
                    color: Style.panelColor

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 2

                        Repeater {
                            model: root.pages
                            ColumnLayout {
                                id: entry
                                required property var modelData
                                required property int index
                                readonly property bool groupStarts: modelData.group !== ""
                                    && (index === 0 || root.pages[index - 1].group !== modelData.group)
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    visible: entry.groupStarts
                                    Layout.topMargin: 16
                                    Layout.bottomMargin: 4
                                    Layout.leftMargin: 12
                                    text: entry.modelData.group.toUpperCase()
                                    color: Style.mutedText
                                    font.pixelSize: 11
                                    font.bold: true
                                    font.letterSpacing: 1
                                }
                                PrefsNavItem {
                                    Layout.fillWidth: true
                                    label: entry.modelData.title
                                    iconSource: entry.modelData.icon
                                    selected: root.query.trim() === "" && root.page === entry.modelData.id
                                    matches: root.query.trim() === "" || root.pageMatches(entry.modelData.id)
                                    onClicked: {
                                        search.clear()
                                        root.page = entry.modelData.id
                                        pageView.contentY = 0
                                    }
                                }
                            }
                        }
                        Item { Layout.fillHeight: true }

                        // Where these settings live
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: savedIn.implicitHeight + 20
                            radius: 6
                            color: savedHover.hovered ? Style.hoverColor : Style.backgroundColor
                            border.color: Style.handleColor
                            ColumnLayout {
                                id: savedIn
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 2
                                Text { text: qsTr("SAVED IN"); color: Style.mutedText; font.pixelSize: 10; font.bold: true; font.letterSpacing: 1 }
                                Text {
                                    Layout.fillWidth: true
                                    text: ConfigManager.configFilePath.replace(/^\/home\/[^\/]+/, "~")
                                    color: Style.white
                                    font.pixelSize: 11
                                    elide: Text.ElideMiddle
                                }
                            }
                            HoverHandler { id: savedHover; cursorShape: Qt.PointingHandCursor }
                            TapHandler {
                                onTapped: Qt.openUrlExternally("file://" + ConfigManager.configFilePath.replace(/\/[^\/]*$/, ""))
                            }
                            ToolTip.visible: savedHover.hovered
                            ToolTip.text: qsTr("%1\nSaved as each setting changes. Click to open its folder.").arg(ConfigManager.configFilePath)
                            ToolTip.delay: 400
                        }
                    }
                    Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Style.handleColor }
                }

                // ── The page, or what a search found ──
                Flickable {
                    id: pageView
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: width
                    contentHeight: pageColumn.implicitHeight + 48
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: pageView.contentHeight > pageView.height ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded }

                    ColumnLayout {
                        id: pageColumn
                        x: 30
                        y: 24
                        width: pageView.width - 60
                        spacing: 0

                        Text {
                            text: root.query.trim() === "" ? root.current.title : qsTr("Search")
                            color: Style.white
                            font.pixelSize: 22
                            font.bold: true
                        }
                        Text {
                            Layout.topMargin: 4
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            text: root.query.trim() === "" ? root.current.subtitle
                                  : root.found === 0 ? qsTr("Nothing matches “%1”.").arg(root.query.trim())
                                  : root.found === 1 ? qsTr("1 section matches “%1”.").arg(root.query.trim())
                                  : qsTr("%1 sections match “%2”.").arg(root.found).arg(root.query.trim())
                            color: Style.textColor
                            font.pixelSize: 13
                        }
                        Item { implicitHeight: 6 }

                        PrefsGeneralPage { prefs: root }
                        PrefsAppearancePage { prefs: root }
                        PrefsGraphicsPage { prefs: root }
                        PrefsOpenFoamPage { prefs: root }
                        PrefsParaViewPage { prefs: root }
                    }
                }
            }

            // ── Footer ──
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 60
                color: Style.titleBarColor
                radius: 10
                Rectangle { anchors.top: parent.top; width: parent.width; height: 10; color: parent.color }
                Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Style.handleColor }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 10
                    AppButton {
                        implicitWidth: 170
                        implicitHeight: 34
                        font.pixelSize: 12
                        enabled: root.query.trim() === ""
                        text: qsTr("Restore Page Defaults")
                        onClicked: root.restorePageDefaults()
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: root.changed
                        text: qsTr("Changes show at once; Cancel puts them back.")
                        color: Style.mutedText
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }
                    Item { Layout.fillWidth: !root.changed }
                    AppButton {
                        implicitWidth: 84
                        implicitHeight: 34
                        font.pixelSize: 12
                        text: qsTr("Cancel")
                        onClicked: root.cancel()
                    }
                    AppButton {
                        implicitWidth: 84
                        implicitHeight: 34
                        font.pixelSize: 12
                        enabled: root.changed
                        text: qsTr("Apply")
                        onClicked: root.keep()
                    }
                    AppButton {
                        implicitWidth: 96
                        implicitHeight: 34
                        font.pixelSize: 12
                        primary: true
                        text: qsTr("OK")
                        onClicked: { root.keep(); root.close() }
                    }
                }
            }
        }
        WindowEdges { anchors.fill: parent; window: root }
    }

    // ── A refused installation, or a check's result ──
    Connections {
        target: ConfigManager
        function onOpenFoamPathValidationFailed(error) { root.showMessage(qsTr("Invalid OpenFOAM Installation"), error) }
    }
    Dialog {
        id: messageDialog
        modal: true
        anchors.centerIn: parent
        padding: 18
        header: Text {
            padding: 18
            bottomPadding: 0
            text: messageDialog.title
            color: Style.white
            font.pixelSize: 14
            font.bold: true
        }
        contentItem: ColumnLayout {
            spacing: 14
            Label {
                id: messageLabel
                Layout.preferredWidth: 440
                color: Style.textColor
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
            AppButton {
                Layout.alignment: Qt.AlignRight
                implicitWidth: 80
                primary: true
                text: qsTr("OK")
                onClicked: messageDialog.close()
            }
        }
        background: Rectangle { color: Style.panelColor; border.color: Style.handleColor; radius: 8 }
    }
}
