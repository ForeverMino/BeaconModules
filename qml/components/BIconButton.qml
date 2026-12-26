pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import BeaconModules

Item {
    id: root

    signal clicked()
    property string iconName: "settings"
    property string iconSource: ""
    property color buttonColor: Theme.surfaceAlt
    property color iconColor: Theme.textPrimary
    property color hoverButtonColor: "transparent"
    property color hoverIconColor: "transparent"
    property int size: 40
    property int iconSize: 20
    property string tooltipText: ""
    property bool isSelected: false

    readonly property bool hasHoverButtonColor: hoverButtonColor.a > 0
    readonly property bool hasHoverIconColor: hoverIconColor.a > 0

    readonly property int depthOffset: Theme.shadowOffset

    implicitWidth: size + depthOffset
    implicitHeight: size + depthOffset

    // 3D Shadow Base (Matches BButton intensity and solid contrast drop)
    Rectangle {
        x: root.depthOffset
        y: root.depthOffset
        width: root.size
        height: root.size
        radius: Theme.radius
        color: Theme.shadowInk
    }

    // Interactive Button Face
    Rectangle {
        id: face
        width: root.size
        height: root.size
        radius: Theme.radius
        color: {
            if (mouseArea.containsMouse && root.hasHoverButtonColor) {
                return root.hoverButtonColor;
            }
            if (mouseArea.containsMouse) {
                return Theme.isDarkMode ? Qt.lighter(root.buttonColor, 1.12) : Qt.darker(root.buttonColor, 1.06);
            }
            return root.buttonColor;
        }
        border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border
        border.width: Theme.borderWidth
        clip: true

        Behavior on color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }
        Behavior on border.color { ColorAnimation { duration: 180; easing.type: Easing.OutCubic } }

        // Dark Mode: Top-left warm catch-light (Light Mode stays pure crisp Paper & Ink!)
        Rectangle {
            visible: Theme.isDarkMode
            anchors.fill: parent
            anchors.margins: Theme.borderWidth
            radius: Math.max(2, Theme.radius - Theme.borderWidth)
            opacity: (mouseArea.pressed || root.isSelected) ? 0.25 : (mouseArea.containsMouse ? 1.0 : 0.85)
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.rgba(0.95, 0.94, 0.92, 0.12) }
                GradientStop { position: 0.45; color: Qt.rgba(0.95, 0.94, 0.92, 0.02) }
                GradientStop { position: 1.0; color: Qt.rgba(0.0, 0.0, 0.0, 0.12) }
            }
            Behavior on opacity { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }
        }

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
            opacity: (mouseArea.pressed || root.isSelected) ? 0.06 : (mouseArea.containsMouse ? 0.32 : 0.22)
            Behavior on opacity { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }
        }

        Rectangle {
            visible: Theme.isDarkMode
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.leftMargin: Theme.borderWidth
            anchors.topMargin: Theme.borderWidth + 1
            anchors.bottomMargin: Theme.borderWidth + 1
            width: 1
            color: "#F2EFEA"
            opacity: (mouseArea.pressed || root.isSelected) ? 0.04 : (mouseArea.containsMouse ? 0.20 : 0.12)
            Behavior on opacity { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }
        }

        transform: Translate {
            x: (mouseArea.pressed || root.isSelected) ? root.depthOffset : (mouseArea.containsMouse ? -1 : 0)
            y: (mouseArea.pressed || root.isSelected) ? root.depthOffset : (mouseArea.containsMouse ? -1 : 0)

            Behavior on x {
                NumberAnimation {
                    duration: (mouseArea.pressed || root.isSelected) ? 110 : 170
                    easing.type: Easing.OutCubic
                }
            }
            Behavior on y {
                NumberAnimation {
                    duration: (mouseArea.pressed || root.isSelected) ? 110 : 170
                    easing.type: Easing.OutCubic
                }
            }
        }

        // Custom Vector Icon
        BIcon {
            anchors.centerIn: parent
            name: root.iconName
            size: root.iconSize
            color: {
                if (mouseArea.containsMouse && root.hasHoverIconColor) {
                    return root.hoverIconColor;
                }
                return root.iconColor;
            }
            visible: root.iconSource === ""
        }

        // Raster Image Fallback (lazy-loaded only when iconSource is set)
        Loader {
            anchors.centerIn: parent
            width: root.iconSize
            height: root.iconSize
            active: root.iconSource !== ""
            sourceComponent: Image {
                source: root.iconSource
                fillMode: Image.PreserveAspectFit
            }
        }
    }

    MouseArea {
        id: mouseArea
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }

    ToolTip {
        visible: root.tooltipText.length > 0 && mouseArea.containsMouse
        delay: 350
        text: root.tooltipText
        contentItem: Text {
            text: root.tooltipText
            color: Theme.textPrimary
            font.family: Theme.fontBody
            font.pixelSize: 12
            font.bold: true
        }
        background: Rectangle {
            color: Theme.surface
            border.color: Theme.border
            border.width: Theme.borderWidth
            radius: Theme.radius
        }
    }
}
