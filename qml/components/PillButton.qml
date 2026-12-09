import QtQuick
import Dex

/// Compact pill button with an optional key hint ("Run  Enter").
/// `filled` uses the primary colour; otherwise it is an outlined ghost.
/// With `glyph` set and no text it renders as a round icon button.
Rectangle {
    id: root

    property string text: ""
    property string hint: ""
    property string glyph: ""
    property bool filled: false

    signal clicked()

    readonly property bool iconOnly: text.length === 0 && glyph.length > 0
    readonly property color ink: filled ? Theme.contentPrimary : Theme.contentSurfaceVariant

    implicitWidth: iconOnly ? 32 : label.implicitWidth + (hint.length > 0 ? hintLabel.implicitWidth + 8 : 0) + 28
    implicitHeight: iconOnly ? 32 : 34
    radius: height / 2
    color: filled ? Theme.primary : "transparent"
    border.width: filled || iconOnly ? 0 : 1
    border.color: Theme.outlineVariant
    scale: mouse.pressed ? 0.94 : 1.0

    Behavior on scale {
        NumberAnimation { duration: Theme.durationFast; easing.type: Easing.OutCubic }
    }

    Rectangle {
        anchors.fill: parent
        radius: parent.radius
        color: root.filled ? Theme.contentPrimary : Theme.contentSurface
        opacity: mouse.pressed ? 0.12 : mouse.containsMouse ? 0.08 : 0.0

        Behavior on opacity {
            NumberAnimation { duration: Theme.durationFast }
        }
    }

    Glyph {
        anchors.centerIn: parent
        visible: root.iconOnly
        width: 18
        height: 18
        shape: root.glyph
        color: root.ink
        stroke: 1.8
    }

    Row {
        anchors.centerIn: parent
        spacing: 8
        visible: !root.iconOnly

        Text {
            id: label
            anchors.verticalCenter: parent.verticalCenter
            text: root.text
            color: root.ink
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontBody
            font.weight: root.filled ? Font.DemiBold : Font.Medium
        }

        Text {
            id: hintLabel
            anchors.verticalCenter: parent.verticalCenter
            visible: root.hint.length > 0
            text: root.hint
            color: root.ink
            opacity: 0.6
            font.family: Theme.fontSans
            font.pixelSize: Theme.fontLabel
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
