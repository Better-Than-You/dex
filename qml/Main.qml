import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import Dex

/// One capsule for every state. It rises from the anchored screen edge,
/// shows a scrolling waveform while listening, collapses while working, and
/// then morphs in place into the result, the confirmation or the error.
Window {
    id: root

    readonly property int pad: 28 // room for the shadow and the slide-in
    readonly property bool open: AppController.overlayVisible
    readonly property bool fromBottom: AppController.anchorBottom

    // The state to draw. It holds the last visible state while the pill
    // animates out, so the exit does not flash back to the waveform.
    property int shownState: AppController.Listening

    Connections {
        target: AppController
        function onStateChanged() {
            if (AppController.state !== AppController.Hidden)
                root.shownState = AppController.state
        }
    }

    visible: open || pill.opacity > 0.01
    color: "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.NoDropShadowWindowHint
    width: AppController.windowWidth
    height: Math.max(pill.targetHeight, pill.height) + pad * 2

    FocusScope {
        anchors.fill: parent
        focus: AppController.state === AppController.Confirming

        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                AppController.confirmAction()
                event.accepted = true
            } else if (event.key === Qt.Key_Escape) {
                AppController.cancelAction()
                event.accepted = true
            }
        }
    }

    Item {
        id: pill

        readonly property string kind: {
            switch (root.shownState) {
            case AppController.MathResult: return "result"
            case AppController.CommandExecuted: return "done"
            case AppController.Previewing: return "done"
            case AppController.Confirming: return "confirm"
            case AppController.Error: return "error"
            default: return "wave"
            }
        }
        readonly property bool listening: kind === "wave"
                                          && root.shownState !== AppController.Processing
        // Live words while speaking: the waveform shrinks to the left.
        readonly property bool hasText: kind === "wave" && AppController.partialText.length > 0
        readonly property real maxWidth: root.width - root.pad * 2
        readonly property real targetWidth: {
            switch (kind) {
            case "wave": return Math.min(maxWidth, hasText ? Math.max(264, liveText.implicitWidth + 112) : 264)
            case "result": return Math.min(maxWidth, Math.max(240, resultLayer.implicitWidth))
            case "done": return Math.min(maxWidth, Math.max(200, doneLayer.implicitWidth))
            case "confirm": return Math.min(maxWidth, Math.max(320, confirmLayer.implicitWidth))
            default: return Math.min(maxWidth, Math.max(280, errorLayer.implicitWidth))
            }
        }
        readonly property real targetHeight: {
            switch (kind) {
            case "confirm": return confirmLayer.implicitHeight
            case "error": return Math.max(56, errorLayer.implicitHeight)
            default: return 56
            }
        }
        readonly property real targetRadius: kind === "confirm" || (kind === "error" && targetHeight > 60)
                                             ? Theme.radiusCard
                                             : targetHeight / 2

        x: (root.width - width) / 2
        y: root.fromBottom ? root.height - root.pad - height : root.pad
        width: targetWidth
        height: targetHeight

        opacity: root.open ? 1 : 0
        scale: root.open ? 1 : 0.94
        transform: Translate {
            y: root.open ? 0 : (root.fromBottom ? 26 : -26)
            Behavior on y {
                NumberAnimation {
                    duration: root.open ? Theme.durationSlow : Theme.durationMedium
                    easing.type: root.open ? Easing.OutBack : Easing.InCubic
                    easing.overshoot: 1.1
                }
            }
        }

        Behavior on opacity {
            NumberAnimation { duration: root.open ? Theme.durationMedium : Theme.durationMedium; easing.type: Easing.OutCubic }
        }
        Behavior on scale {
            NumberAnimation { duration: Theme.durationSlow; easing.type: Easing.OutCubic }
        }
        Behavior on width {
            NumberAnimation { duration: Theme.durationMorph; easing.type: Easing.OutBack; easing.overshoot: 0.9 }
        }
        Behavior on height {
            NumberAnimation { duration: Theme.durationMorph; easing.type: Easing.OutBack; easing.overshoot: 0.9 }
        }

        // ── Surface ──
        Rectangle {
            id: surface
            anchors.fill: parent
            radius: pill.targetRadius
            color: Theme.pillSurface
            border.width: 1
            border.color: Theme.pillBorder

            Behavior on radius {
                NumberAnimation { duration: Theme.durationMorph; easing.type: Easing.OutCubic }
            }

            layer.enabled: true
            layer.effect: MultiEffect {
                shadowEnabled: true
                shadowBlur: 0.9
                shadowVerticalOffset: 6
                // While listening the shadow picks up the accent and
                // breathes with the voice.
                shadowColor: pill.listening
                    ? Qt.rgba(Theme.primary.r, Theme.primary.g, Theme.primary.b,
                              0.05 + 0.30 * AppController.audioLevel)
                    : Theme.pillShadow
            }

            // Soft top highlight.
            Rectangle {
                anchors.fill: parent
                anchors.margins: 1
                radius: Math.max(0, parent.radius - 1)
                gradient: Gradient {
                    GradientStop { position: 0.0; color: Theme.pillHighlight }
                    GradientStop { position: 0.5; color: "transparent" }
                }
            }
        }

        // ── Listening / working ──
        PillLayer {
            on: pill.kind === "wave"
            Waveform {
                id: wave
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.leftMargin: 22
                anchors.topMargin: 11
                anchors.bottomMargin: 11
                width: pill.hasText ? 64 : parent.width - 44
                barCount: pill.hasText ? 10 : 34
                level: AppController.audioLevel
                active: pill.listening && root.open
                busy: root.shownState === AppController.Processing
            }

            Text {
                id: liveText
                visible: pill.hasText
                anchors.left: wave.right
                anchors.right: parent.right
                anchors.leftMargin: 14
                anchors.rightMargin: 22
                anchors.verticalCenter: parent.verticalCenter
                text: AppController.partialText
                color: Theme.contentSurface
                font.family: Theme.fontSans
                font.pixelSize: Theme.fontBody
                elide: Text.ElideLeft // newest words stay visible
                maximumLineCount: 1
            }
        }

        // ── Maths result ──
        PillLayer {
            id: resultLayer
            on: pill.kind === "result"
            implicitWidth: resultRow.implicitWidth + 36

            RowLayout {
                id: resultRow
                anchors.fill: parent
                anchors.leftMargin: 22
                anchors.rightMargin: 12
                spacing: 10

                Text {
                    Layout.fillWidth: true
                    text: AppController.resultText
                    color: Theme.contentSurface
                    font.family: Theme.fontMono
                    font.pixelSize: Theme.fontLarge
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Rectangle {
                    id: copiedChip
                    visible: AppController.resultCopied
                    implicitWidth: copiedLabel.implicitWidth + 18
                    implicitHeight: 24
                    radius: Theme.radiusChip
                    color: Theme.tertiaryContainer
                    scale: visible && resultLayer.on ? 1 : 0.6
                    Behavior on scale {
                        NumberAnimation { duration: Theme.durationSlow; easing.type: Easing.OutBack }
                    }

                    Text {
                        id: copiedLabel
                        anchors.centerIn: parent
                        text: qsTr("Copied")
                        color: Theme.contentTertiaryContainer
                        font.family: Theme.fontSans
                        font.pixelSize: 11
                        font.weight: Font.Medium
                    }
                }

                PillButton {
                    visible: !AppController.resultCopied
                    glyph: "copy"
                    onClicked: AppController.copyResult()
                }

                PillButton {
                    glyph: "close"
                    onClicked: AppController.hideOverlay()
                }
            }
        }

        // ── Command: previewed, then done ──
        PillLayer {
            id: doneLayer
            on: pill.kind === "done"
            implicitWidth: doneRow.implicitWidth + 40

            readonly property bool previewing: root.shownState === AppController.Previewing

            // Fills over the preview, then the command runs.
            Rectangle {
                id: previewTrack
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.leftMargin: pill.height / 2
                anchors.rightMargin: pill.height / 2
                anchors.bottomMargin: 7
                height: 2
                radius: 1
                color: Theme.outlineVariant
                opacity: doneLayer.previewing ? 1 : 0
                Behavior on opacity {
                    NumberAnimation { duration: Theme.durationMedium }
                }

                // Animate a fraction, not a pixel width: the pill is still
                // morphing when the preview starts, so the track's width
                // changes under the fill.
                property real progress: 0

                Rectangle {
                    height: parent.height
                    radius: 1
                    color: Theme.primary
                    width: previewTrack.width * Math.max(0, Math.min(1, previewTrack.progress))
                }

                NumberAnimation {
                    id: previewRun
                    target: previewTrack
                    property: "progress"
                    from: 0
                    to: 1
                    duration: AppController.previewMs
                    easing.type: Easing.InOutQuad
                }

                Connections {
                    target: doneLayer
                    function onPreviewingChanged() {
                        if (doneLayer.previewing)
                            previewRun.restart()
                    }
                }
            }

            Row {
                id: doneRow
                anchors.centerIn: parent
                spacing: 12

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 28
                    height: 28
                    radius: 14
                    color: Theme.secondaryContainer

                    Glyph {
                        anchors.centerIn: parent
                        width: 16
                        height: 16
                        shape: "play"
                        color: Theme.primary
                        stroke: 2.0
                        opacity: doneLayer.previewing ? 1 : 0
                        scale: doneLayer.previewing ? 1 : 0.5
                        Behavior on opacity {
                            NumberAnimation { duration: Theme.durationFast }
                        }
                        Behavior on scale {
                            NumberAnimation { duration: Theme.durationMedium; easing.type: Easing.OutCubic }
                        }
                    }

                    Glyph {
                        id: doneCheck
                        anchors.centerIn: parent
                        width: 18
                        height: 18
                        shape: "check"
                        color: Theme.contentSecondaryContainer
                        stroke: 2.2
                        progress: doneLayer.on && !doneLayer.previewing ? 1 : 0
                        Behavior on progress {
                            NumberAnimation { duration: 380; easing.type: Easing.OutCubic }
                        }
                    }
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, pill.maxWidth - 80)
                    text: AppController.statusDetail.length > 0
                        ? AppController.statusTitle + "  ·  " + AppController.statusDetail
                        : AppController.statusTitle
                    color: Theme.contentSurface
                    font.family: Theme.fontSans
                    font.pixelSize: Theme.fontTitle
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }
            }
        }

        // ── Confirm ──
        PillLayer {
            id: confirmLayer
            on: pill.kind === "confirm"
            implicitWidth: Math.max(confirmTitle.implicitWidth, buttons.implicitWidth) + 40
            implicitHeight: confirmColumn.implicitHeight + 32

            ColumnLayout {
                id: confirmColumn
                anchors.fill: parent
                anchors.margins: 16
                anchors.leftMargin: 20
                spacing: 12

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        id: confirmTitle
                        Layout.fillWidth: true
                        text: qsTr("Run %1?").arg(AppController.statusTitle)
                        color: Theme.contentSurface
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontTitle
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                        maximumLineCount: 1
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: AppController.statusDetail.length > 0
                        text: AppController.statusDetail
                        color: Theme.contentSurfaceVariant
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontLabel
                        elide: Text.ElideRight
                        maximumLineCount: 1
                    }
                }

                RowLayout {
                    id: buttons
                    Layout.fillWidth: true
                    spacing: 8

                    Item { Layout.fillWidth: true }

                    PillButton {
                        text: qsTr("Cancel")
                        hint: qsTr("Esc")
                        onClicked: AppController.cancelAction()
                    }

                    PillButton {
                        text: qsTr("Run")
                        hint: qsTr("Enter")
                        filled: true
                        onClicked: AppController.confirmAction()
                    }
                }
            }
        }

        // ── Error ──
        PillLayer {
            id: errorLayer
            on: pill.kind === "error"
            implicitWidth: errorRow.implicitWidth + 36
            implicitHeight: errorRow.implicitHeight + 24

            RowLayout {
                id: errorRow
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 22
                spacing: 12

                Rectangle {
                    Layout.alignment: Qt.AlignVCenter
                    implicitWidth: 28
                    implicitHeight: 28
                    radius: 14
                    color: Theme.errorContainer

                    Glyph {
                        anchors.centerIn: parent
                        width: 18
                        height: 18
                        shape: "alert"
                        color: Theme.contentErrorContainer
                        stroke: 2.4
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.maximumWidth: pill.maxWidth - 80
                    spacing: 1

                    Text {
                        Layout.fillWidth: true
                        text: AppController.statusTitle.length > 0
                            ? AppController.statusTitle
                            : qsTr("Something went wrong")
                        color: Theme.contentSurface
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontBody
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                        maximumLineCount: 1
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: AppController.errorText.length > 0
                        text: AppController.errorText
                        color: Theme.contentSurfaceVariant
                        font.family: Theme.fontSans
                        font.pixelSize: Theme.fontLabel
                        wrapMode: Text.Wrap
                        elide: Text.ElideRight
                        maximumLineCount: 2
                    }
                }
            }
        }
    }
}
