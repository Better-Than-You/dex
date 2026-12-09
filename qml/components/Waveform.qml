import QtQuick
import Dex

/// Scrolling voiceprint. Every tick the live audio level is pushed onto the
/// right-hand end and older samples flow left, so the bars read as a short
/// history of what was said rather than a bouncing equaliser.
///
/// - Speaking: bars rise, tallest in the middle (sin^0.8 weight), with a
///   little per-sample jitter so a syllable has texture.
/// - Silence: bars clamp to small dots in a neutral colour.
/// - `busy`: the bars collapse to dots and a soft ripple runs across them
///   while the command is being worked out.
Item {
    id: root

    property real level: 0.0
    property bool active: true
    property bool busy: false
    property int barCount: 34
    property real gap: 3
    property real dotSize: 4
    property real silenceFloor: 0.06

    implicitHeight: 34

    // Newest sample is last. Each entry: { level, jitter }.
    property var samples: []
    property real collapse: busy ? 0.0 : 1.0
    property real ripple: 0.0

    readonly property real barWidth: Math.max(2, (width - gap * (barCount - 1)) / barCount)

    Behavior on collapse {
        NumberAnimation { duration: 360; easing.type: Easing.InCubic }
    }

    function reset() {
        const blank = []
        for (let i = 0; i < barCount; ++i)
            blank.push({ level: 0, jitter: 0.5 })
        samples = blank
    }

    Component.onCompleted: reset()
    onActiveChanged: if (active && !busy) reset()

    Timer {
        // ~19 samples a second: fast enough to read as scrolling, slow
        // enough that one word stays on screen for most of a second.
        interval: 52
        repeat: true
        running: root.visible && (root.active || root.busy)
        onTriggered: {
            const next = root.samples.slice(1)
            next.push({
                level: root.busy ? 0 : root.level,
                jitter: 0.45 + 0.55 * Math.random()
            })
            root.samples = next
            root.ripple += 0.42
        }
    }

    Row {
        anchors.verticalCenter: parent.verticalCenter
        spacing: root.gap

        Repeater {
            model: root.barCount

            Rectangle {
                id: bar

                required property int index

                readonly property var sample: root.samples[index] ?? { level: 0, jitter: 0.5 }
                readonly property real t: index / (root.barCount - 1)
                readonly property real centre: Math.pow(Math.sin(t * Math.PI), 0.8)
                readonly property real edge: Math.min(1, t / 0.14, (1 - t) / 0.08)
                readonly property bool speaking: sample.level > root.silenceFloor
                // Normal speech sits around 0.3–0.6, so lift it to fill the pill.
                readonly property real gained: Math.min(1, 1.35 * Math.pow(sample.level, 0.75))
                readonly property real speechHeight: gained * centre * sample.jitter
                                                     * root.height * root.collapse
                readonly property real wave: Math.max(0, Math.sin(root.ripple - index * 0.38))
                readonly property real target: root.busy
                    ? root.dotSize + wave * 6 * (1 - root.collapse)
                    : Math.max(root.dotSize, speaking ? speechHeight : 0)

                anchors.verticalCenter: parent.verticalCenter
                width: root.barWidth
                height: target
                radius: width / 2
                opacity: (0.35 + 0.65 * Math.max(0, edge)) * (root.busy ? 0.55 + 0.45 * wave : 1)
                color: speaking && root.collapse > 0.3
                    ? Qt.tint(Theme.primary, Qt.rgba(Theme.surfaceContainerHigh.r,
                                                    Theme.surfaceContainerHigh.g,
                                                    Theme.surfaceContainerHigh.b,
                                                    0.45 * (1 - t)))
                    : root.busy ? Theme.primary : Theme.barQuiet

                Behavior on height {
                    NumberAnimation { duration: 90; easing.type: Easing.OutCubic }
                }
                Behavior on color {
                    ColorAnimation { duration: 140 }
                }
            }
        }
    }
}
