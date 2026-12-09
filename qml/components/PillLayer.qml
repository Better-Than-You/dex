import QtQuick
import Dex

/// One state's content inside the pill. Only the active layer is shown;
/// switching fades the old one out and lifts the new one into place.
Item {
    id: root

    property bool on: false

    anchors.fill: parent
    opacity: on ? 1 : 0
    visible: opacity > 0.01
    enabled: on

    transform: Translate {
        y: root.on ? 0 : 8
        Behavior on y {
            NumberAnimation { duration: Theme.durationSlow; easing.type: Easing.OutCubic }
        }
    }

    Behavior on opacity {
        NumberAnimation {
            duration: root.on ? Theme.durationSlow : Theme.durationFast
            easing.type: Easing.OutCubic
        }
    }
}
