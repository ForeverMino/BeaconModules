pragma ComponentBehavior: Bound

import QtQuick
import BeaconModules

// Buttery-smooth gliding caret with breathing fade blink for any TextInput / TextField / TextEdit / TextArea
Item {
    id: caretRoot

    required property var target
    property color caretColor: Theme.accent
    property real caretWidth: 2
    property int glideDuration: 125

    // Read reactive cursor geometry from the target editor/input
    readonly property rect targetRect: (target && target.cursorRectangle !== undefined)
                                       ? target.cursorRectangle
                                       : Qt.rect(0, 0, 0, 0)
    readonly property bool targetFocused: target ? Boolean(target.activeFocus) : false
    readonly property bool targetHasSelection: target ? (target.selectionStart !== target.selectionEnd) : false
    readonly property bool shouldShow: targetFocused && !targetHasSelection && targetRect.height > 0

    property bool animEnabled: false
    property real blinkOpacity: 1.0
    property real pulseScale: 1.0

    z: 25
    visible: opacity > 0.01
    opacity: shouldShow ? 1.0 : 0.0
    width: caretWidth
    height: Math.max(12, targetRect.height)
    x: targetRect.x
    y: targetRect.y

    Behavior on x {
        enabled: caretRoot.animEnabled
        NumberAnimation { duration: caretRoot.glideDuration; easing.type: Easing.OutCubic }
    }
    Behavior on y {
        enabled: caretRoot.animEnabled
        NumberAnimation { duration: caretRoot.glideDuration + 25; easing.type: Easing.OutCubic }
    }
    Behavior on height {
        enabled: caretRoot.animEnabled
        NumberAnimation { duration: 165; easing.type: Easing.OutCubic }
    }
    Behavior on opacity {
        NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
    }

    function nudgeTypingActivity() {
        if (!caretRoot.shouldShow) return
        breatheAnim.stop()
        caretRoot.blinkOpacity = 1.0
        pulseAnim.restart()
        idleBlinkTimer.restart()
    }

    Component.onCompleted: {
        if (shouldShow) {
            blinkOpacity = 1.0
            idleBlinkTimer.restart()
            Qt.callLater(() => {
                if (caretRoot && caretRoot.shouldShow) caretRoot.animEnabled = true
            })
        }
    }

    onShouldShowChanged: {
        if (shouldShow) {
            // Keep animEnabled false during the initial show frame so x/y/height snap without flying in from (0, 0)
            animEnabled = false
            breatheAnim.stop()
            pulseAnim.stop()
            pulseScale = 1.0
            blinkOpacity = 1.0
            idleBlinkTimer.restart()
            Qt.callLater(() => {
                if (caretRoot && caretRoot.shouldShow) caretRoot.animEnabled = true
            })
        } else {
            animEnabled = false
            breatheAnim.stop()
            pulseAnim.stop()
            pulseScale = 1.0
            idleBlinkTimer.stop()
        }
    }

    onTargetRectChanged: {
        if (shouldShow && animEnabled) {
            nudgeTypingActivity()
        }
    }

    Timer {
        id: idleBlinkTimer
        interval: 460
        repeat: false
        onTriggered: {
            if (caretRoot.shouldShow) {
                breatheAnim.restart()
            }
        }
    }

    // Soft breathing fade blink when idle (replaces harsh binary on/off blink)
    SequentialAnimation {
        id: breatheAnim
        loops: Animation.Infinite
        NumberAnimation {
            target: caretRoot
            property: "blinkOpacity"
            from: 1.0
            to: 0.14
            duration: 620
            easing.type: Easing.InOutSine
        }
        NumberAnimation {
            target: caretRoot
            property: "blinkOpacity"
            from: 0.14
            to: 1.0
            duration: 620
            easing.type: Easing.InOutSine
        }
    }

    // Crisp micro-settle on keystroke/movement so typing feels responsive and alive
    SequentialAnimation {
        id: pulseAnim
        NumberAnimation {
            target: caretRoot
            property: "pulseScale"
            to: 1.06
            duration: 55
            easing.type: Easing.OutQuad
        }
        NumberAnimation {
            target: caretRoot
            property: "pulseScale"
            to: 1.0
            duration: 125
            easing.type: Easing.OutCubic
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: Math.max(1, caretRoot.caretWidth * 0.5)
        color: caretRoot.caretColor
        opacity: caretRoot.blinkOpacity
        antialiasing: true
        transformOrigin: Item.Center
        scale: caretRoot.pulseScale

        Behavior on color { ColorAnimation { duration: 160; easing.type: Easing.OutCubic } }
    }
}
