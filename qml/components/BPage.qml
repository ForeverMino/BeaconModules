import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import BeaconModules

Item {
    id: root

    default property alias content: contentLayout.data
    property string title: ""

    opacity: 0.0
    transform: Translate {
        id: pageTrans
        y: 12
        Behavior on y { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
    }

    Component.onCompleted: {
        root.opacity = 1.0;
        pageTrans.y = 0;
    }

    Behavior on opacity { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }

    Flickable {
        id: pageFlick
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: innerColumn.implicitHeight
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: BScrollBar {
            id: vPageBar
        }

        onContentXChanged: {
            if (contentX !== 0) contentX = 0;
        }

        ColumnLayout {
            id: innerColumn
            width: Math.min(pageFlick.width - 36, 784)
            x: Math.max(0, Math.round((pageFlick.width - width) / 2))
            spacing: 16

            Text {
                text: root.title
                color: Theme.textPrimary
                font.pixelSize: 22
                font.bold: true
                visible: root.title.length > 0
            }

            ColumnLayout {
                id: contentLayout
                Layout.fillWidth: true
                spacing: 16
            }

            // Bottom breathing room above navbar when scrolled to bottom
            Item {
                implicitHeight: 20
            }
        }
    }
}
