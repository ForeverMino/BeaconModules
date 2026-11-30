import QtQuick
import QtQuick.Controls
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
        color: Theme.isDarkMode ? "#08090A" : Theme.border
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
            return mouseArea.containsMouse ? Qt.darker(root.buttonColor, 1.06) : root.buttonColor;
        }
        border.color: Theme.border
        border.width: Theme.borderWidth

        Behavior on color { ColorAnimation { duration: 120 } }

        transform: Translate {
            x: mouseArea.pressed ? root.depthOffset : 0
            y: mouseArea.pressed ? root.depthOffset : 0

            Behavior on x {
                NumberAnimation {
                    duration: mouseArea.pressed ? 70 : 160
                    easing.type: mouseArea.pressed ? Easing.OutQuad : Easing.OutCubic
                }
            }
            Behavior on y {
                NumberAnimation {
                    duration: mouseArea.pressed ? 70 : 160
                    easing.type: mouseArea.pressed ? Easing.OutQuad : Easing.OutCubic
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

        // Raster Image Fallback
        Image {
            anchors.centerIn: parent
            width: root.iconSize
            height: root.iconSize
            source: root.iconSource
            visible: root.iconSource !== ""
            fillMode: Image.PreserveAspectFit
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
