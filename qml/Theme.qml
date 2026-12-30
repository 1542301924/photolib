pragma Singleton
import QtQuick

QtObject {
    id: theme
    property bool dark: false
    property real fontScale: 1.15

    function fs(base) {
        return Math.max(8, Math.round(base * fontScale))
    }

    readonly property string fontFamily: "Microsoft YaHei UI, Segoe UI Variable Text, Segoe UI, sans-serif"

    readonly property color windowBg: dark ? "#1e1e20" : "#ffffff"
    readonly property color sidebarBg: dark ? "#28282b" : "#f3f4f7"
    readonly property color sidebarHover: dark ? "#36363a" : "#e7e8ec"
    readonly property color sidebarSelected: dark ? "#3d3d42" : "#dedfe5"
    readonly property color toolbarBg: dark ? "#252528" : "#f8f8fa"
    readonly property color contentBg: dark ? "#1e1e20" : "#ffffff"
    readonly property color cardBg: dark ? "#2c2c30" : "#f2f3f5"
    readonly property color cardBorder: dark ? "#3d3d42" : "#e4e5e9"

    readonly property color textPrimary: dark ? "#f5f5f7" : "#1d1d1f"
    readonly property color textSecondary: dark ? "#a0a0a8" : "#6e6e73"
    readonly property color textTertiary: dark ? "#72727a" : "#98989f"

    readonly property color accent: dark ? "#0a84ff" : "#007aff"
    readonly property color accentHover: dark ? "#3399ff" : "#1a8aff"
    readonly property color accentSoft: dark ? "#0a84ff2b" : "#007aff1c"
    readonly property color accentForeground: "#ffffff"

    readonly property color divider: dark ? "#35353a" : "#e5e5ea"
    readonly property color hairline: dark ? "#38383d" : "#dedfe4"

    readonly property color segmentTrack: dark ? "#38383d" : "#e9e9ee"
    readonly property color segmentThumb: dark ? "#5a5a62" : "#ffffff"

    readonly property color tileGapColor: dark ? "#1e1e20" : "#ffffff"
    readonly property color hoverDim: "#26000000"
    readonly property color scrim: dark ? "#8c000000" : "#59000000"
    readonly property color dialogBg: dark ? "#2d2d31" : "#ffffff"
    readonly property color inputBg: dark ? "#3a3a40" : "#ffffff"
    readonly property color danger: dark ? "#ff453a" : "#ff3b30"
    readonly property color favoriteRed: dark ? "#ff453a" : "#ff3b30"
    readonly property color selectionPill: "#007aff"
}
