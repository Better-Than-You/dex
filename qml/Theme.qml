pragma Singleton

import QtQuick
import Dex

/// Design tokens for Dex. Two palettes share one set of names:
///   "blue"       — Material Design 3 dark tonal palette (default)
///   "terracotta" — warm dark field with a terracotta accent
/// `[ui] theme` in config.toml picks one.
///
/// QML parses `on<Capital>` identifiers as signal handlers, so the M3
/// `onSurface` / `onPrimary` / ... content tokens are exposed with a
/// `content*` prefix (e.g. `onSurfaceVariant` -> `contentSurfaceVariant`).
QtObject {
    readonly property string name: AppController.uiTheme === "terracotta" ? "terracotta" : "blue"
    readonly property bool warm: name === "terracotta"

    // Surfaces
    readonly property color surface: warm ? "#16110D" : "#131419"
    readonly property color surfaceContainerLow: warm ? "#1C1511" : "#191A20"
    readonly property color surfaceContainer: warm ? "#1F1813" : "#1B1C22"
    readonly property color surfaceContainerHigh: warm ? "#231B15" : "#1E1F25"
    readonly property color surfaceContainerHighest: warm ? "#30251D" : "#282A31"

    // Content
    readonly property color contentSurface: warm ? "#F4E9DD" : "#E2E2E9"
    readonly property color contentSurfaceVariant: warm ? "#C9B6A3" : "#C4C6D0"
    readonly property color outline: warm ? "#9A8573" : "#8E9099"
    readonly property color outlineVariant: warm ? "#3D2E23" : "#3A3C44"

    // Primary
    readonly property color primary: warm ? "#E2885A" : "#ADC6FF"
    readonly property color contentPrimary: warm ? "#2A1206" : "#102F60"
    readonly property color primaryContainer: warm ? "#5A2E1A" : "#2B4678"
    readonly property color contentPrimaryContainer: warm ? "#FFDBC8" : "#DBE2F9"

    // Secondary
    readonly property color secondaryContainer: warm ? "#3F2F24" : "#3E4759"
    readonly property color contentSecondaryContainer: warm ? "#F4E0D0" : "#DBE2F9"

    // Tertiary
    readonly property color tertiaryContainer: warm ? "#4C2C1E" : "#573E5C"
    readonly property color contentTertiaryContainer: warm ? "#FFD7C2" : "#FAD8FD"

    // Error
    readonly property color error: "#FFB4AB"
    readonly property color contentError: "#690005"
    readonly property color errorContainer: "#93000A"
    readonly property color contentErrorContainer: "#FFDAD6"

    // Pill
    readonly property color pillSurface: surfaceContainerHigh
    readonly property color pillBorder: outlineVariant
    readonly property color pillHighlight: warm ? Qt.rgba(1, 0.92, 0.85, 0.06) : Qt.rgba(1, 1, 1, 0.05)
    readonly property color pillShadow: warm ? Qt.rgba(0.35, 0.16, 0.06, 0.55) : Qt.rgba(0, 0, 0, 0.45)
    readonly property color barQuiet: warm ? "#4A3A2E" : "#44474E"
    readonly property color barGlow: warm ? "#F0A27A" : "#D4E1FF"

    // Shape tokens
    readonly property int radiusPill: 28
    readonly property int radiusCard: 22
    readonly property int radiusChip: 12
    readonly property int radiusButton: 20

    // Spacing
    readonly property int spacingXs: 4
    readonly property int spacingS: 8
    readonly property int spacingM: 12
    readonly property int spacingL: 16
    readonly property int spacingXl: 24

    // Type scale
    readonly property int fontLarge: 22
    readonly property int fontTitle: 16
    readonly property int fontBody: 14
    readonly property int fontLabel: 12
    readonly property int fontIcon: 18

    // Type families
    readonly property string fontSans: "Rubik"
    readonly property string fontMono: "Cascadia Code Nerd"
    readonly property string fontIconFamily: "Material Symbols Rounded"

    // Motion
    readonly property int durationFast: 120
    readonly property int durationMedium: 220
    readonly property int durationSlow: 320
    readonly property int durationMorph: 420
}
