pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import BeaconModules
import "../components"

// WhatsApp-style interactive Voice Note card rendered inline in the Notes editor
Item {
    id: root

    required property string filePath
    required property string fileName
    property string badgeColorHex: ""
    property string footerColorHex: ""
    property bool flipTooltipBelow: false

    signal contextMenuRequested(real mx, real my)

    implicitWidth: 356
    implicitHeight: 74

    readonly property int shadowOffset: 3
    readonly property bool isActive: VoiceNoteController.activeFilePath === root.filePath
    readonly property bool isPlaying: isActive && VoiceNoteController.isPlaying

    // Clean UI display name (strips extension, redundant "Voice Note " prefix, and turns "1-34 pm" into "1:34 pm")
    readonly property string displayTitle: {
        let name = String(root.fileName || "")
        const dotIdx = name.lastIndexOf(".")
        if (dotIdx > 0) name = name.slice(0, dotIdx)
        name = name.replace(/^voice\s*note[\s_-]*/i, "")
        name = name.replace(/(\d)-(\d\d)/g, "$1:$2").trim()
        return name
    }

    readonly property var bars: {
        const rev = VoiceNoteController.waveformRevision
        if (rev < 0) return []
        return VoiceNoteController.waveformForFile(root.filePath)
    }

    readonly property real totalMs: {
        const rev = VoiceNoteController.waveformRevision
        if (rev < 0) return 0
        const d = (root.isActive && VoiceNoteController.durationMs > 0)
                  ? VoiceNoteController.durationMs
                  : VoiceNoteController.durationForFile(root.filePath)
        return Math.max(0, Number(d || 0))
    }

    property bool isScrubbing: false
    property real scrubFraction: 0.0
    property real hoverFraction: 0.0
    property real trackHoverAnim: (waveMa.containsMouse || root.isScrubbing) ? 1.0 : 0.0
    property real thumbRadiusAnim: (root.isScrubbing ? 6.2 : (waveMa.containsMouse ? 5.6 : 4.5))

    Behavior on trackHoverAnim {
        NumberAnimation { duration: 175; easing.type: Easing.OutCubic }
    }
    Behavior on thumbRadiusAnim {
        NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
    }

    readonly property real progress: {
        if (root.isScrubbing) return root.scrubFraction
        if (root.isActive && root.totalMs > 0) {
            return Math.max(0.0, Math.min(1.0, VoiceNoteController.positionMs / root.totalMs))
        }
        return 0.0
    }

    readonly property color accentTone: root.badgeColorHex.length > 0 ? root.badgeColorHex : Theme.accent
    readonly property bool hasCustomCard: root.footerColorHex.length > 0
    readonly property color cardFill: hasCustomCard
                                      ? root.footerColorHex
                                      : (Theme.isDarkMode ? "#2B2E33" : "#EAE3D5")
    readonly property real cardLum: 0.299 * cardFill.r + 0.587 * cardFill.g + 0.114 * cardFill.b
    readonly property bool lightInkOnCard: hasCustomCard ? (cardLum <= 0.62) : Theme.isDarkMode
    readonly property color primaryInk: hasCustomCard
                                        ? (lightInkOnCard ? "#FFFFFF" : "#262422")
                                        : Theme.textPrimary
    readonly property color secondaryInk: hasCustomCard
                                          ? (lightInkOnCard ? Qt.rgba(1, 1, 1, 0.78) : Qt.rgba(0.15, 0.14, 0.13, 0.72))
                                          : Theme.textSecondary
    readonly property real accentLum: 0.299 * accentTone.r + 0.587 * accentTone.g + 0.114 * accentTone.b
    readonly property color playIconInk: accentLum > 0.62 ? "#262422" : "#FFFFFF"

    function formatMs(ms) {
        const totalSec = Math.max(0, Math.floor(Number(ms || 0) / 1000))
        const mins = Math.floor(totalSec / 60)
        const secs = totalSec % 60
        return mins + ":" + (secs < 10 ? "0" + secs : String(secs))
    }

    // Anchored 3D drop shadow
    Rectangle {
        x: root.shadowOffset
        y: root.shadowOffset
        width: Math.max(0, root.width - root.shadowOffset)
        height: Math.max(0, root.height - root.shadowOffset)
        radius: Theme.radius
        color: Theme.shadowInk
    }

    // Interactive Card Face with smooth Paper & Ink hover lift
    Rectangle {
        id: cardFace
        width: Math.max(0, root.width - root.shadowOffset)
        height: Math.max(0, root.height - root.shadowOffset)
        radius: Theme.radius
        color: root.cardFill
        border.width: Theme.borderWidth
        border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

        Behavior on color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }

        transform: Translate {
            x: (cardHover.hovered || root.isPlaying) && !root.isScrubbing ? -2 : 0
            y: (cardHover.hovered || root.isPlaying) && !root.isScrubbing ? -2 : 0

            Behavior on x { NumberAnimation { duration: 165; easing.type: Easing.OutCubic } }
            Behavior on y { NumberAnimation { duration: 165; easing.type: Easing.OutCubic } }
        }

        // Subtle dark-mode top rim highlight
        Rectangle {
            visible: Theme.isDarkMode
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: Theme.borderWidth + 1
            anchors.rightMargin: Theme.borderWidth + 1
            anchors.topMargin: Theme.borderWidth
            height: 1
            color: "#F2EFEA"
            opacity: 0.14
        }

        HoverHandler {
            id: cardHover
        }

        // Card body handles right-click context menu and absorbs stray left-clicks so they never launch external apps
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onPressed: function(mouse) {
                if (mouse.button === Qt.RightButton) {
                    root.contextMenuRequested(mouse.x, mouse.y)
                }
                mouse.accepted = true
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 11
            anchors.rightMargin: 12
            anchors.topMargin: 8
            anchors.bottomMargin: 8
            spacing: 11

            // Square 3D Play / Pause Button (matches BIconButton / BButton aesthetic)
            Item {
                id: playBtn
                Layout.preferredWidth: 42
                Layout.preferredHeight: 42
                Layout.alignment: Qt.AlignVCenter

                Rectangle {
                    x: 2
                    y: 2
                    width: 40
                    height: 40
                    radius: Theme.radius
                    color: Theme.shadowInk
                }

                Rectangle {
                    width: 40
                    height: 40
                    radius: Theme.radius
                    color: playMa.containsMouse
                           ? Qt.lighter(root.accentTone, Theme.isDarkMode ? 1.12 : 1.07)
                           : root.accentTone
                    border.width: Theme.borderWidth
                    border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

                    Behavior on color { ColorAnimation { duration: 150; easing.type: Easing.OutCubic } }

                    // Subtle dark-mode top bevel highlight
                    Rectangle {
                        visible: Theme.isDarkMode
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: Theme.borderWidth + 1
                        anchors.rightMargin: Theme.borderWidth + 1
                        anchors.topMargin: Theme.borderWidth
                        height: 1
                        color: "#F2EFEA"
                        opacity: playMa.pressed ? 0.10 : 0.24
                    }

                    transform: Translate {
                        x: playMa.pressed ? 2 : (playMa.containsMouse ? -1 : 0)
                        y: playMa.pressed ? 2 : (playMa.containsMouse ? -1 : 0)
                        Behavior on x { NumberAnimation { duration: playMa.pressed ? 100 : 155; easing.type: Easing.OutCubic } }
                        Behavior on y { NumberAnimation { duration: playMa.pressed ? 100 : 155; easing.type: Easing.OutCubic } }
                    }

                    BIcon {
                        anchors.centerIn: parent
                        anchors.horizontalCenterOffset: root.isPlaying ? 0 : 1
                        name: root.isPlaying ? "pause" : "play"
                        size: 16
                        color: root.playIconInk
                    }
                }

                MouseArea {
                    id: playMa
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    cursorShape: Qt.PointingHandCursor
                    onClicked: function(mouse) {
                        if (mouse.button === Qt.RightButton) {
                            const pt = playBtn.mapToItem(cardFace, mouse.x, mouse.y)
                            root.contextMenuRequested(pt.x, pt.y)
                        } else {
                            VoiceNoteController.togglePlay(root.filePath)
                        }
                    }
                }
            }

            // Right side: Borderless Interactive Waveform Track (bars highlight directly!) + Meta & Speed Row
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 4

                Item {
                    id: waveTrack
                    Layout.fillWidth: true
                    Layout.preferredHeight: 32
                    Layout.alignment: Qt.AlignVCenter

                    readonly property int barCount: (root.bars && root.bars.length > 0) ? root.bars.length : 40
                    readonly property real padX: 7
                    readonly property real usableW: Math.max(10, width - padX * 2)
                    readonly property real step: usableW / Math.max(1, barCount)
                    readonly property int barW: Math.max(2, Math.min(3, Math.floor(step * 0.6)))

                    // Native GPU-rendered rounded waveform bars (razor-sharp at every DPI & hover state)
                    Repeater {
                        model: waveTrack.barCount

                        delegate: Rectangle {
                            id: waveBar
                            required property int index

                            readonly property real amp: (root.bars && index < root.bars.length)
                                                        ? Math.max(0.14, Math.min(1.0, Number(root.bars[index] || 0.2)))
                                                        : 0.3
                            readonly property real barFrac: (index + 0.5) / Math.max(1, waveTrack.barCount)
                            readonly property real dist: Math.abs(barFrac - root.hoverFraction)
                            readonly property real prox: root.trackHoverAnim > 0.01 ? Math.max(0.0, 1.0 - dist / 0.16) : 0.0
                            readonly property real waveBoost: prox * 0.24 * root.trackHoverAnim
                            readonly property bool isPlayed: (root.isActive || root.isScrubbing) && (barFrac <= root.progress)
                            readonly property bool isHoverPreview: root.trackHoverAnim > 0.04 && !root.isScrubbing
                                                                   && barFrac <= root.hoverFraction && !isPlayed

                            width: waveTrack.barW
                            height: Math.round(Math.min(waveTrack.height - 4,
                                                        Math.max(4, (amp + waveBoost) * (waveTrack.height - 7))))
                            x: Math.round(waveTrack.padX + index * waveTrack.step + (waveTrack.step - width) * 0.5)
                            y: Math.round((waveTrack.height - height) * 0.5)
                            radius: width * 0.5
                            antialiasing: true
                            color: {
                                if (isPlayed) return root.accentTone
                                if (isHoverPreview) {
                                    return Qt.alpha(root.accentTone, (root.lightInkOnCard ? 0.68 : 0.58) * root.trackHoverAnim)
                                }
                                if (prox > 0.25 && root.trackHoverAnim > 0.04) {
                                    return Qt.alpha(root.accentTone, 0.34 * prox * root.trackHoverAnim + 0.18)
                                }
                                return Qt.alpha(root.primaryInk, (root.lightInkOnCard ? 0.28 : 0.24) + 0.14 * root.trackHoverAnim)
                            }

                            Behavior on height { NumberAnimation { duration: 110; easing.type: Easing.OutCubic } }
                            Behavior on color { ColorAnimation { duration: 110; easing.type: Easing.OutCubic } }
                        }
                    }

                    // Crisp native circular scrubber thumb with smooth animated scale
                    Rectangle {
                        id: scrubberThumb
                        readonly property real thumbDiam: Math.round(root.thumbRadiusAnim * 2)
                        width: thumbDiam
                        height: thumbDiam
                        radius: thumbDiam * 0.5
                        x: Math.round(waveTrack.padX + root.progress * waveTrack.usableW - width * 0.5)
                        y: Math.round((waveTrack.height - height) * 0.5)
                        z: 5
                        color: root.accentTone
                        border.width: 1.8
                        border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border
                        antialiasing: true
                    }

                    // Smooth floating timestamp preview pill (flips cleanly below when near editor top edge!)
                    Rectangle {
                        id: hoverTimePill
                        readonly property real activeFrac: root.isScrubbing ? root.scrubFraction : root.hoverFraction
                        readonly property real rawX: 7 + activeFrac * Math.max(10, waveTrack.width - 14) - width * 0.5
                        x: Math.max(0, Math.min(waveTrack.width - width, rawX))
                        y: root.flipTooltipBelow ? (waveTrack.height + 2) : (-height - 4)
                        z: 10
                        implicitWidth: hoverTimeText.implicitWidth + 10
                        implicitHeight: 18
                        radius: 4
                        color: Theme.surface
                        border.width: 1.5
                        border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border
                        opacity: (root.totalMs > 0 && (waveMa.containsMouse || root.isScrubbing)) ? 1.0 : 0.0
                        scale: opacity > 0.01 ? 1.0 : 0.92
                        visible: opacity > 0.01

                        Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                        Behavior on scale { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

                        Text {
                            id: hoverTimeText
                            anchors.centerIn: parent
                            text: root.formatMs(hoverTimePill.activeFrac * root.totalMs)
                            font.family: Theme.fontMono
                            font.pixelSize: 10
                            font.bold: true
                            color: Theme.textPrimary
                        }
                    }

                    MouseArea {
                        id: waveMa
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        cursorShape: Qt.PointingHandCursor
                        preventStealing: true

                        function fracFromX(mx) {
                            const padX = 7
                            const usableW = Math.max(1, width - padX * 2)
                            return Math.max(0.0, Math.min(1.0, (mx - padX) / usableW))
                        }

                        onPressed: function(mouse) {
                            if (mouse.button === Qt.RightButton) {
                                const pt = waveTrack.mapToItem(cardFace, mouse.x, mouse.y)
                                root.contextMenuRequested(pt.x, pt.y)
                                mouse.accepted = true
                                return
                            }
                            const f = fracFromX(mouse.x)
                            root.hoverFraction = f
                            root.isScrubbing = true
                            root.scrubFraction = f
                            mouse.accepted = true
                        }

                        onPositionChanged: function(mouse) {
                            const f = fracFromX(mouse.x)
                            root.hoverFraction = f
                            if (root.isScrubbing) {
                                root.scrubFraction = f
                            }
                        }

                        onReleased: function(mouse) {
                            if (!root.isScrubbing) return
                            const target = fracFromX(mouse.x)
                            root.hoverFraction = target
                            root.scrubFraction = target
                            root.isScrubbing = false
                            VoiceNoteController.seekAndPlay(root.filePath, target, true)
                        }

                        onCanceled: {
                            root.isScrubbing = false
                        }
                    }
                }

                // Bottom meta row: Live Time + Clean Title + Square-Rounded Speed Pill
                RowLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 2
                    Layout.rightMargin: 2
                    spacing: 8

                    Text {
                        text: {
                            if (root.isScrubbing) {
                                return root.formatMs(root.scrubFraction * root.totalMs) + " / " + root.formatMs(root.totalMs)
                            }
                            if (root.isActive) {
                                return root.formatMs(VoiceNoteController.positionMs) + " / " + root.formatMs(root.totalMs)
                            }
                            return root.totalMs > 0 ? root.formatMs(root.totalMs) : "0:00"
                        }
                        font.family: Theme.fontMono
                        font.pixelSize: 11
                        font.bold: true
                        color: root.primaryInk
                    }

                    Text {
                        Layout.fillWidth: true
                        text: root.displayTitle
                        horizontalAlignment: Text.AlignRight
                        elide: Text.ElideRight
                        font.family: Theme.fontBody
                        font.pixelSize: 11
                        color: root.secondaryInk
                    }

                    // Square-rounded Playback Speed Toggle (1x / 1.5x / 2x) matching Beacon chips
                    Rectangle {
                        implicitWidth: speedTxt.implicitWidth + 10
                        implicitHeight: 19
                        radius: Math.max(4, Theme.radius - 1)
                        opacity: root.isActive ? 1.0 : 0.0
                        visible: opacity > 0.01
                        enabled: root.isActive
                        color: speedMa.containsMouse
                               ? root.accentTone
                               : Qt.alpha(root.primaryInk, root.lightInkOnCard ? 0.14 : 0.10)
                        border.width: 1
                        border.color: Theme.isDarkMode ? "#0A0B0D" : Qt.alpha(Theme.border, 0.55)

                        Behavior on opacity { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                        Behavior on color { ColorAnimation { duration: 150; easing.type: Easing.OutCubic } }

                        Text {
                            id: speedTxt
                            anchors.centerIn: parent
                            text: {
                                const r = VoiceNoteController.playbackRate
                                if (r >= 1.9) return "2x"
                                if (r >= 1.4) return "1.5x"
                                return "1x"
                            }
                            font.family: Theme.fontMono
                            font.pixelSize: 10
                            font.bold: true
                            color: speedMa.containsMouse ? root.playIconInk : root.primaryInk
                        }

                        MouseArea {
                            id: speedMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: VoiceNoteController.cyclePlaybackRate()
                        }
                    }
                }
            }
        }
    }
}
