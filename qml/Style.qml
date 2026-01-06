pragma Singleton
import AppConfig
import QtQuick

QtObject {
    property bool isDarkMode: ConfigManager.isDarkMode

    property color backgroundColor: isDarkMode ? "#444444" : "white"
    property color panelColor: isDarkMode ? "#444444" : "white"
    property color handleColor: isDarkMode ? '#292929' : "#dcdcdc"
    property color highlightColor: "#81e889"
    property color consoleBackground: isDarkMode ? "#222222" : "#1e1e1e"
    property color consoleText: "#02e236"
    property color headerColor: isDarkMode ? "#555555" : "#2b2b2b"
    property color textColor: isDarkMode ? "#dddddd" : "#a0a0a0"
    property color white: isDarkMode ? "#eeeeee" : "#ffffff"
    property color lightBlue: isDarkMode ? "#5555ff" : "lightblue"
    property color black: isDarkMode ? "#000000" : "black"
}
