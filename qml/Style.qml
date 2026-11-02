pragma Singleton
import AppConfig
import QtQuick

QtObject {
    property string currentTheme: ConfigManager.theme

    // Each entry: { dark, bg, panel, handle, accent, consoleBg, consoleFg, header, text, fg, blue }
    readonly property var _p: ({
        "catppuccin": {
            dark: true,
            bg:        "#1e1e2e", panel:     "#313244", handle:    "#45475a",
            accent:    "#a6e3a1", consoleBg: "#181825", consoleFg: "#a6e3a1",
            header:    "#181825", text:      "#a6adc8", fg:        "#cdd6f4",
            blue:      "#89b4fa"
        },
        "catppuccin-latte": {
            dark: false,
            bg:        "#eff1f5", panel:     "#e6e9ef", handle:    "#ccd0da",
            accent:    "#40a02b", consoleBg: "#dce0e8", consoleFg: "#40a02b",
            header:    "#bcc0cc", text:      "#6c6f85", fg:        "#4c4f69",
            blue:      "#1e66f5"
        },
        "tokyo-night": {
            dark: true,
            bg:        "#1a1b26", panel:     "#24283b", handle:    "#292e42",
            accent:    "#9ece6a", consoleBg: "#16161e", consoleFg: "#9ece6a",
            header:    "#16161e", text:      "#a9b1d6", fg:        "#c0caf5",
            blue:      "#7aa2f7"
        },
        "tokyo-night-day": {
            dark: false,
            bg:        "#e1e2e7", panel:     "#d5d6db", handle:    "#b4b5b9",
            accent:    "#587539", consoleBg: "#c4c5ce", consoleFg: "#587539",
            header:    "#c4c5ce", text:      "#565f89", fg:        "#3760bf",
            blue:      "#2e7de9"
        },
        "dracula": {
            dark: true,
            bg:        "#282a36", panel:     "#383a4a", handle:    "#44475a",
            accent:    "#50fa7b", consoleBg: "#21222c", consoleFg: "#50fa7b",
            header:    "#21222c", text:      "#6272a4", fg:        "#f8f8f2",
            blue:      "#8be9fd"
        },
        "nord": {
            dark: true,
            bg:        "#2e3440", panel:     "#3b4252", handle:    "#434c5e",
            accent:    "#a3be8c", consoleBg: "#242933", consoleFg: "#a3be8c",
            header:    "#242933", text:      "#d8dee9", fg:        "#eceff4",
            blue:      "#81a1c1"
        },
        "gruvbox": {
            dark: true,
            bg:        "#282828", panel:     "#3c3836", handle:    "#504945",
            accent:    "#8ec07c", consoleBg: "#1d2021", consoleFg: "#b8bb26",
            header:    "#1d2021", text:      "#bdae93", fg:        "#ebdbb2",
            blue:      "#83a598"
        },
        "gruvbox-light": {
            dark: false,
            bg:        "#fbf1c7", panel:     "#ebdbb2", handle:    "#d5c4a1",
            accent:    "#79740e", consoleBg: "#f2e5bc", consoleFg: "#79740e",
            header:    "#bdae93", text:      "#665c54", fg:        "#3c3836",
            blue:      "#076678"
        },
        "solarized": {
            dark: true,
            bg:        "#002b36", panel:     "#073642", handle:    "#0a3d4a",
            accent:    "#859900", consoleBg: "#00212b", consoleFg: "#859900",
            header:    "#00212b", text:      "#839496", fg:        "#93a1a1",
            blue:      "#268bd2"
        },
        "solarized-light": {
            dark: false,
            bg:        "#fdf6e3", panel:     "#eee8d5", handle:    "#d6cfb7",
            accent:    "#859900", consoleBg: "#f5efdc", consoleFg: "#859900",
            header:    "#d6cfb7", text:      "#657b83", fg:        "#586e75",
            blue:      "#268bd2"
        }
    })[currentTheme] || ({
        // fallback (catppuccin) so bindings never get undefined
        dark: true,
        bg:        "#1e1e2e", panel:     "#313244", handle:    "#45475a",
        accent:    "#a6e3a1", consoleBg: "#181825", consoleFg: "#a6e3a1",
        header:    "#181825", text:      "#a6adc8", fg:        "#cdd6f4",
        blue:      "#89b4fa"
    })

    // ── public API (same names as before so all other QML needs no changes) ──
    property bool   isDark:           _p.dark
    property bool   isDarkMode:       _p.dark   // compat alias used in Main.qml

    property color  backgroundColor:  _p.bg
    property color  panelColor:       _p.panel
    property color  handleColor:      _p.handle
    property color  highlightColor:   _p.accent
    property color  consoleBackground: _p.consoleBg
    property color  consoleText:      _p.consoleFg
    property color  headerColor:      _p.header
    property color  textColor:        _p.text
    property color  white:            _p.fg
    property color  lightBlue:        _p.blue
    property color  black:            _p.bg

    // The 3D view is the same dark in every theme, and so is what floats over it
    readonly property color viewTray:         Qt.rgba(0.14, 0.16, 0.21, 0.92)
    readonly property color viewTrayBorder:   Qt.rgba(1, 1, 1, 0.08)
    readonly property color viewIcon:         "#c3c9d4"
    readonly property color viewActive:       "#2b4a7a"
    readonly property color viewActiveIcon:   "#5b9dfa"
    readonly property color viewHover:        Qt.rgba(1, 1, 1, 0.09)
}
