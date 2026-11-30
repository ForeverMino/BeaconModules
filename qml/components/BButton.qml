import QtQuick
import QtQuick.Layouts
import BeaconModules

Item {
    id: root

    signal clicked()
    property string text: ""
    property string iconName: ""
    property int iconSize: 16
    property color buttonColor: Theme.accent
    property color textColor: Theme.isDarkMode ? "#F2EFEA" : "#FFFFFF"
    property bool fullWidth: false
    property bool isSelected: false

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
        color: Theme.isDarkMode ? "#08090A" : Theme.border
    }

    // Interactive Button Face
    Rectangle {
        id: face
        width: Math.max(0, root.width - root.depthOffset)
        height: Math.max(0, root.height - root.depthOffset)
        radius: Theme.radius
        color: mouseArea.containsMouse ? Qt.darker(root.buttonColor, 1.05) : root.buttonColor
        border.color: Theme.border
        border.width: Theme.borderWidth

        transform: Translate {
            id: trans
            x: (mouseArea.pressed || root.isSelected) ? root.depthOffset : 0
            y: (mouseArea.pressed || root.isSelected) ? root.depthOffset : 0

            Behavior on x {
                NumberAnimation {
                    duration: (mouseArea.pressed || root.isSelected) ? 70 : 180
                    easing.type: (mouseArea.pressed || root.isSelected) ? Easing.OutQuad : Easing.OutCubic
                }
            }

            Behavior on y {
                NumberAnimation {
                    duration: (mouseArea.pressed || root.isSelected) ? 70 : 180
                    easing.type: (mouseArea.pressed || root.isSelected) ? Easing.OutQuad : Easing.OutCubic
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
                font.pixelSize: 14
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
}