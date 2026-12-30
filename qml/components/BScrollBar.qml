import QtQuick
import QtQuick.Controls.Basic
import BeaconModules

ScrollBar {
    id: control

    implicitWidth: orientation === Qt.Vertical ? 8 : 100
    implicitHeight: orientation === Qt.Vertical ? 100 : 8
    hoverEnabled: true
    policy: ScrollBar.AsNeeded
    interactive: true

    // Only visible when policy is AlwaysOn or when content actually overflows viewport
    visible: policy === ScrollBar.AlwaysOn || (policy === ScrollBar.AsNeeded && size < 0.999)

    // Remove default style padding so the thumb reaches the full top and bottom of the track
    padding: 0
    topPadding: 0
    bottomPadding: 0
    leftPadding: 0
    rightPadding: 0

    // Strictly enforce vertical scrollbar docking with proper inset in both LTR and RTL
    readonly property int edgeOffset: 6
    readonly property int vPadding: 6

    x: {
        if (orientation !== Qt.Vertical) return 0;
        // qmllint disable missing-property
        if (Qt.application.layoutDirection === Qt.RightToLeft) {
            return edgeOffset;
        }
        // qmllint enable missing-property
        return parent ? (parent.width - width - edgeOffset) : 0;
    }

    y: orientation === Qt.Vertical ? vPadding : (parent ? (parent.height - height) : 0)
    height: orientation === Qt.Vertical ? (parent ? Math.max(0, parent.height - vPadding * 2) : implicitHeight) : implicitHeight

    minimumSize: orientation === Qt.Vertical
        ? (availableHeight > 0 ? Math.min(1.0, 36 / availableHeight) : 0.1)
        : (availableWidth > 0 ? Math.min(1.0, 36 / availableWidth) : 0.1)

    // Track Background Groove
    background: Rectangle {
        x: control.leftPadding
        y: control.topPadding
        width: control.availableWidth
        height: control.availableHeight
        radius: (control.orientation === Qt.Vertical ? width : height) / 2
        color: control.hovered ? (Theme.isDarkMode ? "#25282F" : "#E2DCD0") : (Theme.isDarkMode ? "#1B1D22" : "#EBE5D8")
        opacity: control.hovered ? 0.8 : (control.active ? 0.35 : 0.0)
        border.color: Qt.alpha(Theme.border, 0.2)
        border.width: 1

        Behavior on color { ColorAnimation { duration: 150; easing.type: Easing.OutCubic } }
        Behavior on opacity { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
    }

    // Tactile Pill Thumb (handled by Qt's minimumSize layout)
    contentItem: Rectangle {
        visible: control.size < 0.999
        implicitWidth: control.orientation === Qt.Vertical ? control.availableWidth : 36
        implicitHeight: control.orientation === Qt.Vertical ? 36 : control.availableHeight
        radius: (control.orientation === Qt.Vertical ? width : height) / 2

        color: {
            if (control.pressed) return Theme.accent;
            if (control.hovered) return Theme.isDarkMode ? "#8E95A5" : "#524E48";
            return Theme.isDarkMode ? "#5A606E" : "#8A847A";
        }

        border.color: Theme.border
        border.width: control.hovered || control.pressed ? 1 : 0

        // Auto-fade when idle, stay visible on active scrolling, hover, or drag
        opacity: (control.active || control.hovered || control.pressed) ? (control.hovered ? 1.0 : 0.85) : 0.0

        Behavior on opacity { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
        Behavior on color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }
    }
}
