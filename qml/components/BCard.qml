import QtQuick
import QtQuick.Layouts
import BeaconModules

Item {
    id: root

    // qmllint disable missing-property
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    // qmllint enable missing-property
    LayoutMirroring.childrenInherit: true

    default property alias content: container.data
    property string title: ""
    property alias headerItem: headerSlot.data

    readonly property int cardShadow: 3

    Layout.fillWidth: true
    implicitWidth: 320
    implicitHeight: contentCol.implicitHeight + 48 + cardShadow

    // Grounded shadow (No border)
    Rectangle {
        x: root.cardShadow
        y: root.cardShadow
        width: Math.max(0, root.width - root.cardShadow)
        height: Math.max(0, root.height - root.cardShadow)
        radius: Theme.radius
        color: Theme.shadowInk
        opacity: Theme.isDarkMode ? 0.95 : 0.18
        Behavior on opacity { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
    }

    // Card Surface
    Rectangle {
        id: cardFace
        width: Math.max(0, root.width - root.cardShadow)
        height: Math.max(0, root.height - root.cardShadow)
        radius: Theme.radius
        color: Theme.surface
        border.color: Theme.isDarkMode ? "#0C0D0F" : Theme.border
        border.width: Theme.borderWidth
        clip: true

        Behavior on color { ColorAnimation { duration: 200; easing.type: Easing.OutCubic } }
        Behavior on border.color { ColorAnimation { duration: 200; easing.type: Easing.OutCubic } }

        // Dark Mode: Top-left catch-light (Light Mode stays pure crisp Paper & Ink!)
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
            opacity: 0.12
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
            opacity: 0.07
        }

        ColumnLayout {
            id: contentCol
            anchors.fill: parent
            anchors.margins: 24
            spacing: 18

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                visible: root.title.length > 0 || headerSlot.children.length > 0

                Text {
                    text: root.title
                    color: Theme.textPrimary
                    font.pixelSize: 15
                    font.bold: true
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                    visible: root.title.length > 0
                }

                RowLayout {
                    id: headerSlot
                    spacing: 8
                    Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                }
            }

            ColumnLayout {
                id: container
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 16
            }
        }
    }
}
