pragma Singleton
import AppConfig
import QtQuick

QtObject {
    property string currentTheme: ConfigManager.theme

    readonly property var _light: ({
        dark: false,
        bg: "#e9ecf1", titleBar: "#dde1e8", panel: "#f6f7f9", panel2: "#eef0f4", border: "#cdd3dc",
        field: "#ffffff", hover: "#e3e7ee", accent: "#2f7de1", accentBg: "#d6e6fa", accentText: "#1d5fb4",
        text: "#1f2630", textDim: "#4d5766", muted: "#7a8494",
        green: "#2f8f57", orange: "#b7791f", red: "#c94a4a"
    })
    readonly property var _dark: ({
        dark: true,
        bg: "#1f232b", titleBar: "#191d24", panel: "#242a33", panel2: "#20252d", border: "#353d49",
        field: "#191e25", hover: "#303844", accent: "#3988e8", accentBg: "#263f60", accentText: "#a9d0ff",
        text: "#e7ebf1", textDim: "#aab3c0", muted: "#748092",
        green: "#56b77a", orange: "#d9a45c", red: "#df7474"
    })
    // Any other saved name, from an older version, is the dark one
    readonly property var _p: currentTheme === "storm-light" ? _light : _dark

    property bool   isDark:           _p.dark

    property color  backgroundColor:  _p.bg
    property color  titleBarColor:    _p.titleBar
    property color  panelColor:       _p.panel
    property color  panelAltColor:    _p.panel2
    property color  handleColor:      _p.border
    property color  fieldColor:       _p.field
    property color  hoverColor:       _p.hover
    property color  highlightColor:   _p.accent
    property color  accentBackground: _p.accentBg
    property color  accentText:       _p.accentText
    property color  consoleBackground: _p.panel2
    property color  consoleText:      _p.textDim
    property color  headerColor:      _p.panel2
    property color  textColor:        _p.textDim
    property color  white:            _p.text
    property color  mutedText:        _p.muted
    property color  lightBlue:        _p.accentText
    property color  successColor:     _p.green
    property color  warningColor:     _p.orange
    property color  errorColor:       _p.red

    // Each patch type, in every tab and in the view (VtkViewport.cpp has the same), and
    // what is selected in the view, which glows unlike any of them
    readonly property var patchColors: ({
        inlet: "#e2574c", outlet: "#4caf50", wall: "#969ca6",
        symmetry: "#9575cd", patch: "#6c9bd2", empty: "#5a606a"
    })
    readonly property color selectionColor: "#ccff00"
    // What the view's selection is drawn in (an outline and a glaze), and its rows in the
    // tree: apart from the patch Boundary Conditions edits (selectionColor), the regions',
    // and the geometries' colours
    readonly property color objectSelectionColor: "#00e5ff"
    function patchColor(type) { return patchColors[type] || "transparent" }

    // The welcome screen's sidebar
    readonly property color sidebar:         "#1e4c7a"
    readonly property color sidebarSelected: "#2d6399"
    readonly property color sidebarHover:    "#255987"
    readonly property color sidebarLine:     "#3d6a98"
    readonly property color sidebarMuted:    "#6f93ba"

    // The 3D view and what floats over it; VtkViewport.cpp's ViewPalette has the view's own
    readonly property color viewBackground:   isDark ? "#2a303a" : "#e4e7ec"
    readonly property color viewTray:         isDark ? Qt.rgba(0.14, 0.16, 0.21, 0.92) : Qt.rgba(1, 1, 1, 0.94)
    readonly property color viewTrayBorder:   isDark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0.12, 0.15, 0.2, 0.14)
    readonly property color viewIcon:         isDark ? "#c3c9d4" : "#4a5361"
    readonly property color viewText:         isDark ? "#e4e7ec" : "#1f2630"
    readonly property color viewActive:       isDark ? "#2b4a7a" : "#d6e6fa"
    readonly property color viewActiveIcon:   isDark ? "#5b9dfa" : "#2f7de1"
    readonly property color viewHover:        isDark ? Qt.rgba(1, 1, 1, 0.09) : Qt.rgba(0.12, 0.15, 0.2, 0.07)
}
