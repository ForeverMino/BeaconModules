import QtQuick
import QtQuick.Layouts
import BeaconModules

Item {
    id: root

    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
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
        color: Theme.isDarkMode ? "#08090A" : "#262422"
        opacity: Theme.isDarkMode ? 0.8 : 0.18
    }

    // Card Surface
    Rectangle {
        id: cardFace
        width: Math.max(0, root.width - root.cardShadow)
        height: Math.max(0, root.height - root.cardShadow)
        radius: Theme.radius
        color: Theme.surface
        border.color: Theme.border
        border.width: Theme.borderWidth
        clip: true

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
