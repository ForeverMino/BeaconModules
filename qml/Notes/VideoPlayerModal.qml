pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtMultimedia
import BeaconModules
import "../components"

// In-App Paper & Ink 3D Video Player Modal (plays video attachments without launching an external app)
Popup {
    id: root

    property string videoPath: ""
    property string videoTitle: "Video"
    property bool isScrubbing: false
    property real scrubFraction: 0.0
    property real hoverFraction: 0.0

    readonly property bool isPlaying: player.playbackState === MediaPlayer.PlayingState
    readonly property real progress: {
        if (root.isScrubbing) return root.scrubFraction
        if (player.duration > 0) return Math.max(0.0, Math.min(1.0, player.position / player.duration))
        return 0.0
    }

    function toEncodedFileUrl(path) {
        if (!path || path.length === 0) return ""
        if (path.startsWith("file://")) return path
        const parts = path.split("/")
        for (let i = 0; i < parts.length; ++i) {
            parts[i] = encodeURIComponent(parts[i])
        }
        return "file://" + parts.join("/")
    }

    function openVideo(filePath, title) {
        if (!filePath || filePath.length === 0) return
        VoiceNoteController.stopPlayback()
        root.videoPath = filePath
        root.videoTitle = (title && title.length > 0) ? title : "Video"
        player.stop()
        player.playbackRate = 1.0
        player.source = root.toEncodedFileUrl(filePath)
        root.open()
        player.play()
    }

    function togglePlay() {
        if (root.isPlaying) {
            player.pause()
        } else {
            if (player.duration > 0 && player.position >= player.duration - 150) {
                player.position = 0
            }
            player.play()
        }
    }

    function cycleSpeed() {
        if (player.playbackRate < 1.25) player.playbackRate = 1.5
        else if (player.playbackRate < 1.75) player.playbackRate = 2.0
        else player.playbackRate = 1.0
    }

    function formatMs(ms) {
        const totalSec = Math.max(0, Math.floor(Number(ms || 0) / 1000))
        const mins = Math.floor(totalSec / 60)
        const secs = totalSec % 60
        return mins + ":" + (secs < 10 ? "0" + secs : String(secs))
    }

    anchors.centerIn: parent
    width: parent ? Math.min(820, Math.max(420, parent.width - 72)) : 720
    height: parent ? Math.min(580, Math.max(360, parent.height - 72)) : 500
    modal: true
    focus: true
    padding: 16
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    onClosed: {
        player.stop()
        player.source = ""
        root.isScrubbing = false
    }

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
            NumberAnimation { property: "scale"; from: 0.95; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
        }
    }

    exit: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 150; easing.type: Easing.OutCubic }
            NumberAnimation { property: "scale"; from: 1.0; to: 0.97; duration: 150; easing.type: Easing.OutCubic }
        }
    }

    Overlay.modal: Rectangle {
        color: Qt.rgba(0, 0, 0, Theme.isDarkMode ? 0.68 : 0.50)
    }

    background: Item {
        Rectangle {
            x: 4
            y: 4
            width: parent.width
            height: parent.height
            radius: Theme.radius
            color: Theme.shadowInk
        }
        Rectangle {
            anchors.fill: parent
            radius: Theme.radius
            color: Theme.surface
            border.width: Theme.borderWidth
            border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border
        }
    }

    MediaPlayer {
        id: player
        audioOutput: AudioOutput {
            id: vidAudio
            volume: 1.0
        }
        videoOutput: videoSurface
    }

    contentItem: ColumnLayout {
        spacing: 12
        focus: true

        Keys.onSpacePressed: function(event) {
            root.togglePlay()
            event.accepted = true
        }

        // Top Header: Video Title + Close Button
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Text {
                Layout.fillWidth: true
                text: root.videoTitle
                elide: Text.ElideMiddle
                font.family: Theme.fontHeading
                font.pixelSize: 15
                font.bold: true
                color: Theme.textPrimary
            }

            BIconButton {
                iconName: "x"
                size: 30
                iconSize: 12
                buttonColor: Theme.surfaceAlt
                iconColor: Theme.textPrimary
                tooltipText: "Close Video (Esc)"
                onClicked: root.close()
            }
        }

        // Cinema Video Stage
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: Theme.radius
            color: "#111215"
            border.width: Theme.borderWidth
            border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border
            clip: true

            VideoOutput {
                id: videoSurface
                anchors.fill: parent
                fillMode: VideoOutput.PreserveAspectFit
            }

            // Center Play overlay when paused
            Rectangle {
                anchors.centerIn: parent
                width: 58
                height: 58
                radius: Theme.radius
                color: Qt.alpha(Theme.accent, 0.92)
                border.width: Theme.borderWidth
                border.color: "#0A0B0D"
                opacity: root.isPlaying ? 0.0 : 1.0
                scale: root.isPlaying ? 0.88 : 1.0
                visible: opacity > 0.01

                Behavior on opacity { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }
                Behavior on scale { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }

                BIcon {
                    anchors.centerIn: parent
                    anchors.horizontalCenterOffset: 2
                    name: "play"
                    size: 24
                    color: "#FFFFFF"
                }
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.togglePlay()
            }
        }

        // Bottom Controls Bar: Square Play/Pause + Interactive Scrubber + Speed + Mute
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            BIconButton {
                iconName: root.isPlaying ? "pause" : "play"
                size: 38
                iconSize: 15
                buttonColor: Theme.accent
                hoverButtonColor: Qt.lighter(Theme.accent, 1.08)
                iconColor: "#FFFFFF"
                hoverIconColor: "#FFFFFF"
                tooltipText: root.isPlaying ? "Pause (Space)" : "Play (Space)"
                onClicked: root.togglePlay()
            }

            Text {
                text: root.formatMs(root.isScrubbing ? (root.scrubFraction * player.duration) : player.position)
                      + " / " + root.formatMs(player.duration)
                font.family: Theme.fontMono
                font.pixelSize: 12
                font.bold: true
                color: Theme.textPrimary
                Layout.minimumWidth: 88
            }

            // Interactive Timeline Scrubber Track
            Item {
                id: vidTrack
                Layout.fillWidth: true
                Layout.preferredHeight: 28

                // Base track bar
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: vidTrackMa.containsMouse || root.isScrubbing ? 8 : 6
                    radius: height * 0.5
                    color: Theme.surfaceAlt
                    border.width: 1
                    border.color: Theme.isDarkMode ? "#0A0B0D" : Qt.alpha(Theme.border, 0.55)

                    Behavior on height { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

                    // Hover preview fill
                    Rectangle {
                        visible: vidTrackMa.containsMouse && !root.isScrubbing
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: Math.max(0, parent.width * root.hoverFraction)
                        radius: parent.radius
                        color: Qt.alpha(Theme.accent, 0.35)
                    }

                    // Active playback progress fill
                    Rectangle {
                        anchors.left: parent.left
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        width: Math.max(0, parent.width * root.progress)
                        radius: parent.radius
                        color: Theme.accent
                    }
                }

                // Scrubber thumb
                Rectangle {
                    property real thumbSize: (root.isScrubbing || vidTrackMa.containsMouse) ? 14 : 11
                    width: thumbSize
                    height: thumbSize
                    radius: thumbSize * 0.5
                    x: Math.max(0, Math.min(parent.width - width, parent.width * root.progress - width * 0.5))
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.accent
                    border.width: 1.8
                    border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

                    Behavior on thumbSize { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                }

                // Hover timestamp pill
                Rectangle {
                    readonly property real activeFrac: root.isScrubbing ? root.scrubFraction : root.hoverFraction
                    x: Math.max(0, Math.min(vidTrack.width - width, vidTrack.width * activeFrac - width * 0.5))
                    y: -height - 4
                    implicitWidth: vidHoverTime.implicitWidth + 10
                    implicitHeight: 18
                    radius: 4
                    color: Theme.surface
                    border.width: 1.5
                    border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border
                    opacity: (player.duration > 0 && (vidTrackMa.containsMouse || root.isScrubbing)) ? 1.0 : 0.0
                    visible: opacity > 0.01

                    Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

                    Text {
                        id: vidHoverTime
                        anchors.centerIn: parent
                        text: root.formatMs(parent.activeFrac * player.duration)
                        font.family: Theme.fontMono
                        font.pixelSize: 10
                        font.bold: true
                        color: Theme.textPrimary
                    }
                }

                MouseArea {
                    id: vidTrackMa
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    preventStealing: true

                    function frac(mx) {
                        return Math.max(0.0, Math.min(1.0, mx / Math.max(1, width)))
                    }

                    onPressed: function(mouse) {
                        const f = frac(mouse.x)
                        root.hoverFraction = f
                        root.scrubFraction = f
                        root.isScrubbing = true
                    }

                    onPositionChanged: function(mouse) {
                        const f = frac(mouse.x)
                        root.hoverFraction = f
                        if (root.isScrubbing) root.scrubFraction = f
                    }

                    onReleased: function(mouse) {
                        if (!root.isScrubbing) return
                        const f = frac(mouse.x)
                        root.scrubFraction = f
                        root.isScrubbing = false
                        if (player.duration > 0) {
                            player.position = Math.round(f * player.duration)
                        }
                        if (!root.isPlaying) player.play()
                    }

                    onCanceled: root.isScrubbing = false
                }
            }

            // Playback speed chip (1x / 1.5x / 2x)
            Rectangle {
                implicitWidth: vidSpeedTxt.implicitWidth + 14
                implicitHeight: 28
                radius: Math.max(4, Theme.radius - 1)
                color: vidSpeedMa.containsMouse ? Theme.accent : Theme.surfaceAlt
                border.width: 1.5
                border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

                Behavior on color { ColorAnimation { duration: 150; easing.type: Easing.OutCubic } }

                Text {
                    id: vidSpeedTxt
                    anchors.centerIn: parent
                    text: {
                        const r = player.playbackRate
                        if (r >= 1.9) return "2x"
                        if (r >= 1.4) return "1.5x"
                        return "1x"
                    }
                    font.family: Theme.fontMono
                    font.pixelSize: 11
                    font.bold: true
                    color: vidSpeedMa.containsMouse ? "#FFFFFF" : Theme.textPrimary
                }

                MouseArea {
                    id: vidSpeedMa
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.cycleSpeed()
                }
            }

            // Mute toggle button
            BIconButton {
                iconName: vidAudio.muted ? "x" : "headphones"
                size: 32
                iconSize: 14
                buttonColor: vidAudio.muted ? Theme.danger : Theme.surfaceAlt
                iconColor: vidAudio.muted ? "#FFFFFF" : Theme.textPrimary
                tooltipText: vidAudio.muted ? "Unmute" : "Mute"
                onClicked: vidAudio.muted = !vidAudio.muted
            }
        }
    }
}
