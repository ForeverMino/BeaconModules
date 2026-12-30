import QtQuick
import QtQuick.Layouts
import BeaconModules
import "../components"

Item {
    id: root
    focus: true

    signal backRequested()

    // qmllint disable missing-property
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    // qmllint enable missing-property
    LayoutMirroring.childrenInherit: true

    // Rest timer (starts automatically when Focus finishes — cannot be triggered early!)
    readonly property int defaultRestMinutes: 5
    property int restTotalSeconds: 0
    property int restRemainingSeconds: 0
    property bool restRunning: false

    readonly property bool focusActive: TaskManager.focusTotalSeconds > 0
    readonly property bool restActive: restTotalSeconds > 0

    readonly property string focusDisplayText: focusActive
                                               ? TaskManager.focusTimeDisplay
                                               : "25:00"
    readonly property string restDisplayText: restActive
                                              ? formatSeconds(restRemainingSeconds)
                                              : formatSeconds(defaultRestMinutes * 60)

    readonly property real focusProgress: focusActive
                                          ? (1.0 - (TaskManager.focusRemainingSeconds / TaskManager.focusTotalSeconds))
                                          : 0.0
    readonly property real restProgress: restActive
                                         ? (1.0 - (restRemainingSeconds / restTotalSeconds))
                                         : 0.0

    function formatSeconds(totalSecs) {
        const clamped = Math.max(0, Math.floor(totalSecs))
        const mins = Math.floor(clamped / 60)
        const secs = clamped % 60
        return String(mins).padStart(2, "0") + ":" + String(secs).padStart(2, "0")
    }

    function startAutoRest() {
        root.restTotalSeconds = root.defaultRestMinutes * 60
        root.restRemainingSeconds = root.restTotalSeconds
        root.restRunning = true
        restTickTimer.start()
    }

    function resetRest() {
        restTickTimer.stop()
        root.restRunning = false
        root.restTotalSeconds = 0
        root.restRemainingSeconds = 0
    }

    Timer {
        id: restTickTimer
        interval: 1000
        repeat: true
        onTriggered: {
            if (!root.restRunning || root.restTotalSeconds <= 0) {
                stop()
                return
            }
            root.restRemainingSeconds -= 1
            if (root.restRemainingSeconds <= 0) {
                root.resetRest()
            }
        }
    }

    Connections {
        target: TaskManager
        function onFocusTimerChanged() {
            if (TaskManager.focusRunning && root.restActive) {
                root.resetRest()
            }
        }
        function onFocusSessionCompleted(taskTitle, minutesLogged) {
            root.startAutoRest()
        }
    }

    // ============================================================
    // Minimal Horizontally Split Layout: TOP = Focus, BOTTOM = Rest
    // ============================================================
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 14

        // ============================================================
        // TOP HALF — FOCUS (coffee icon)
        // ============================================================
        Item {
            id: focusHalf
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: 1

            readonly property bool isHighlighted: !root.restActive
            readonly property int iconPixelSize: Math.max(56, Math.min(220, Math.floor(height * 0.42)))
            readonly property int labelPixelSize: Math.max(18, Math.min(32, Math.floor(height * 0.075)))
            readonly property int timerPixelSize: Math.max(30, Math.min(68, Math.floor(height * 0.16)))

            // 3D Paper & Ink Shadow
            Rectangle {
                x: Theme.shadowOffset
                y: Theme.shadowOffset
                width: Math.max(0, focusHalf.width - Theme.shadowOffset)
                height: Math.max(0, focusHalf.height - Theme.shadowOffset)
                radius: Theme.radius
                color: Theme.shadowInk
            }

            Rectangle {
                id: focusCard
                width: Math.max(0, focusHalf.width - Theme.shadowOffset)
                height: Math.max(0, focusHalf.height - Theme.shadowOffset)
                radius: Theme.radius
                color: focusHalf.isHighlighted
                       ? Qt.tint(Theme.surface, Qt.alpha(Theme.accent, Theme.isDarkMode ? 0.20 : 0.10))
                       : Theme.surface
                border.width: Theme.borderWidth
                border.color: Theme.isDarkMode ? "#0C0D0F" : Theme.border
                clip: true

                Behavior on color { ColorAnimation { duration: 200; easing.type: Easing.OutCubic } }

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
                    opacity: focusHalf.isHighlighted ? 0.16 : 0.08
                }

                // Subtle ambient full-panel progress wash as focus time elapses
                Rectangle {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.margins: Theme.borderWidth
                    width: Math.max(0, (parent.width - Theme.borderWidth * 2) * root.focusProgress)
                    color: Qt.alpha(Theme.accent, Theme.isDarkMode ? 0.14 : 0.10)
                    visible: root.focusActive

                    Behavior on width { NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }
                }

                // Dead-center large Focus vector icon + "Focus" + big countdown
                Column {
                    anchors.centerIn: parent
                    spacing: Math.max(6, Math.floor(focusHalf.height * 0.02))
                    opacity: focusHalf.isHighlighted ? 1.0 : 0.38
                    Behavior on opacity { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }

                    BIcon {
                        anchors.horizontalCenter: parent.horizontalCenter
                        name: "coffee"
                        size: focusHalf.iconPixelSize
                        color: Theme.accent
                    }

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "Focus"
                        font.family: Theme.fontHeading
                        font.pixelSize: focusHalf.labelPixelSize
                        font.bold: true
                        font.letterSpacing: 0.8
                        color: Theme.textPrimary
                    }

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: root.focusDisplayText
                        font.family: Theme.fontMono
                        font.pixelSize: focusHalf.timerPixelSize
                        font.bold: true
                        font.letterSpacing: 2.0
                        color: TaskManager.focusRunning ? Theme.textPrimary : Theme.textSecondary
                    }
                }

                // Active task label pill (top-left) so you always see which task is being tracked
                Rectangle {
                    visible: root.focusActive && TaskManager.focusTaskTitle.length > 0
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.margins: 14
                    implicitWidth: Math.min(parent.width - 150, focusTaskPillRow.implicitWidth + 18)
                    implicitHeight: 32
                    radius: Theme.radius
                    color: Theme.surface
                    border.width: 1.5
                    border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

                    Row {
                        id: focusTaskPillRow
                        anchors.centerIn: parent
                        spacing: 6

                        BIcon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: "target"
                            size: 13
                            color: Theme.accent
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.min(implicitWidth, focusCard.width - 190)
                            text: TaskManager.focusTaskTitle
                            elide: Text.ElideRight
                            font.family: Theme.fontHeading
                            font.pixelSize: 12
                            font.bold: true
                            color: Theme.textPrimary
                        }
                    }
                }

                // Compact side controls (top-right): Pause/Resume, Finish & Log, Back to Tasks
                Row {
                    anchors.top: parent.top
                    anchors.right: parent.right
                    anchors.margins: 14
                    spacing: 8

                    BIconButton {
                        visible: root.focusActive
                        iconName: TaskManager.focusRunning ? "pause" : "play"
                        size: 34
                        iconSize: 15
                        buttonColor: TaskManager.focusRunning ? Theme.surfaceAlt : Theme.accent
                        iconColor: TaskManager.focusRunning ? Theme.textPrimary : "#FFFFFF"
                        tooltipText: TaskManager.focusRunning ? "Pause Focus" : "Resume Focus"
                        onClicked: {
                            if (TaskManager.focusRunning) {
                                TaskManager.pauseFocusSession()
                            } else {
                                TaskManager.resumeFocusSession()
                            }
                        }
                    }

                    BIconButton {
                        visible: root.focusActive
                        iconName: "stop"
                        size: 34
                        iconSize: 15
                        buttonColor: Theme.surfaceAlt
                        hoverButtonColor: Theme.danger
                        iconColor: Theme.dangerText
                        hoverIconColor: "#FFFFFF"
                        tooltipText: "Finish & Log Session"
                        onClicked: {
                            TaskManager.stopFocusSession(true)
                            root.resetRest()
                        }
                    }

                    BIconButton {
                        iconName: "undo"
                        size: 34
                        iconSize: 15
                        buttonColor: Theme.surfaceAlt
                        iconColor: Theme.textPrimary
                        tooltipText: "Back to Tasks"
                        onClicked: root.backRequested()
                    }
                }
            }
        }

        // ============================================================
        // BOTTOM HALF — REST (sleep moon icon, auto-starts when Focus ends)
        // ============================================================
        Item {
            id: restHalf
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: 1

            readonly property bool isHighlighted: root.restActive
            readonly property int iconPixelSize: Math.max(56, Math.min(220, Math.floor(height * 0.42)))
            readonly property int labelPixelSize: Math.max(18, Math.min(32, Math.floor(height * 0.075)))
            readonly property int timerPixelSize: Math.max(30, Math.min(68, Math.floor(height * 0.16)))

            // 3D Paper & Ink Shadow
            Rectangle {
                x: Theme.shadowOffset
                y: Theme.shadowOffset
                width: Math.max(0, restHalf.width - Theme.shadowOffset)
                height: Math.max(0, restHalf.height - Theme.shadowOffset)
                radius: Theme.radius
                color: Theme.shadowInk
            }

            Rectangle {
                id: restCard
                width: Math.max(0, restHalf.width - Theme.shadowOffset)
                height: Math.max(0, restHalf.height - Theme.shadowOffset)
                radius: Theme.radius
                color: restHalf.isHighlighted
                       ? Qt.tint(Theme.surface, Qt.alpha(Theme.success, Theme.isDarkMode ? 0.20 : 0.12))
                       : Theme.surface
                border.width: Theme.borderWidth
                border.color: Theme.isDarkMode ? "#0C0D0F" : Theme.border
                clip: true

                Behavior on color { ColorAnimation { duration: 200; easing.type: Easing.OutCubic } }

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
                    opacity: restHalf.isHighlighted ? 0.16 : 0.08
                }

                // Subtle ambient full-panel progress wash during rest
                Rectangle {
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.margins: Theme.borderWidth
                    width: Math.max(0, (parent.width - Theme.borderWidth * 2) * root.restProgress)
                    color: Qt.alpha(Theme.success, Theme.isDarkMode ? 0.14 : 0.10)
                    visible: root.restActive

                    Behavior on width { NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }
                }

                // Dead-center large Rest vector icon + "Rest" + big countdown
                Column {
                    anchors.centerIn: parent
                    spacing: Math.max(6, Math.floor(restHalf.height * 0.02))
                    opacity: restHalf.isHighlighted ? 1.0 : 0.38
                    Behavior on opacity { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }

                    BIcon {
                        anchors.horizontalCenter: parent.horizontalCenter
                        name: "leaf"
                        size: restHalf.iconPixelSize
                        color: Theme.success
                    }

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "Rest"
                        font.family: Theme.fontHeading
                        font.pixelSize: restHalf.labelPixelSize
                        font.bold: true
                        font.letterSpacing: 0.8
                        color: Theme.textPrimary
                    }

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: root.restDisplayText
                        font.family: Theme.fontMono
                        font.pixelSize: restHalf.timerPixelSize
                        font.bold: true
                        font.letterSpacing: 2.0
                        color: restHalf.isHighlighted ? Theme.textPrimary : Theme.textSecondary
                    }
                }
            }
        }
    }
}
