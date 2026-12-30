import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import BeaconModules

Item {
    id: root

    signal clicked()
    property string text: ""
    property string iconName: ""
    property int iconSize: 16
    property int fontSize: 14
    property color buttonColor: Theme.accent
    property color textColor: Theme.isDarkMode ? "#F2EFEA" : "#FFFFFF"
    property bool fullWidth: false
    property bool isSelected: false
    property string tooltipText: ""

    readonly property int depthOffset: 3

    Layout.fillWidth: fullWidth
    implicitWidth: contentRow.implicitWidth + 32 + depthOffset
    implicitHeight: 42 + depthOffset

    // 3D Shadow Base (No border, pure contrast drop)
    Rectangle {
        x: root.depthOffset
        y: root.depthOffset
        width: Math.max(0, root.width - root.depthOffset)
        height: Math.max(0, root.height - root.depthOffset)
        radius: Theme.radius
        color: Theme.shadowInk
    }

    // Interactive Button Face
    Rectangle {
        id: face
        readonly property bool depressed: mouseArea.pressed || root.isSelected
        readonly property color resolvedBase: mouseArea.containsMouse
                                              ? (Theme.isDarkMode ? Qt.lighter(root.buttonColor, 1.09) : Qt.darker(root.buttonColor, 1.05))
                                              : root.buttonColor

        width: Math.max(0, root.width - root.depthOffset)
        height: Math.max(0, root.height - root.depthOffset)
        radius: Theme.radius
        color: resolvedBase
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
            opacity: face.depressed ? 0.25 : (mouseArea.containsMouse ? 1.0 : 0.85)
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.rgba(0.95, 0.94, 0.92, 0.11) }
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
            opacity: face.depressed ? 0.08 : (mouseArea.containsMouse ? 0.30 : 0.22)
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
            opacity: face.depressed ? 0.04 : (mouseArea.containsMouse ? 0.18 : 0.12)
            Behavior on opacity { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }
        }

        transform: Translate {
            id: trans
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

        RowLayout {
            id: contentRow
            anchors.centerIn: parent
            spacing: 6

            BIcon {
                name: root.iconName
                size: root.iconSize
                color: root.textColor
                visible: root.iconName.length > 0
            }

            Text {
                text: root.text
                color: root.textColor
                font.pixelSize: root.fontSize
                font.bold: true
                visible: root.text.length > 0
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