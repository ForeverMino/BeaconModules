pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import BeaconModules

Item {
    id: root

    property string label: ""
    property var model: []
    property int selectedIndex: 0
    property bool colorSwatchOnly: false
    signal itemSelected(int index, var item)

    property bool expanded: false
    readonly property int depthOffset: Theme.shadowOffset
    // qmllint disable missing-property
    readonly property bool isRtl: Qt.application.layoutDirection === Qt.RightToLeft
    // qmllint enable missing-property

    readonly property int rowHeight: 36
    readonly property int rowSpacing: 4
    readonly property int maxTrayHeight: 220
    property int popupTrayHeight: 160

    readonly property int itemCount: root.model ? root.model.length : 0
    readonly property bool selectedHasColor: Boolean(root.model && root.selectedIndex >= 0 && root.selectedIndex < root.itemCount
                                             && root.model[root.selectedIndex] && root.model[root.selectedIndex].color !== undefined)
    readonly property bool selectedIsColorOption: Boolean(root.selectedHasColor && root.model[root.selectedIndex].hex !== undefined)
    readonly property bool showColorBadgeOnly: (root.colorSwatchOnly || root.selectedIsColorOption) && root.selectedHasColor

    Layout.fillWidth: true
    implicitWidth: 240
    implicitHeight: 40 + root.depthOffset

    function resolveItemText(item) {
        if (item === undefined || item === null) return ""
        if (typeof item === "object") {
            return item.name !== undefined ? String(item.name) : (item.label !== undefined ? String(item.label) : "")
        }
        return String(item)
    }

    function openDropdown() {
        const count = root.itemCount
        const listHeight = count * root.rowHeight + Math.max(0, count - 1) * root.rowSpacing + 12 + Theme.borderWidth * 2
        const idealTrayH = Math.min(root.maxTrayHeight, Math.max(root.rowHeight + 16, listHeight))

        const overlay = Overlay.overlay
        const winH = overlay ? overlay.height : 700
        const mapped = overlay ? root.mapToItem(overlay, 0, 0) : Qt.point(0, 200)

        const spaceBelow = Math.max(0, winH - (mapped.y + root.height) - 16)
        const spaceAbove = Math.max(0, mapped.y - 16)
        const shouldOpenUp = (spaceBelow < Math.min(idealTrayH + 8, 152)) && (spaceAbove > spaceBelow)
        const availSpace = shouldOpenUp ? spaceAbove : spaceBelow
        const finalTrayH = Math.min(idealTrayH, Math.max(96, availSpace - 6))

        root.popupTrayHeight = finalTrayH
        dropdownPopup.x = 0
        dropdownPopup.height = finalTrayH + root.depthOffset
        dropdownPopup.y = shouldOpenUp ? -(dropdownPopup.height + 4) : (root.height + 4)

        if (!dropdownPopup.opened) {
            dropdownPopup.open()
        }

        if (root.selectedIndex > 0) {
            Qt.callLater(function() {
                if (dropdownPopup.visible && root.selectedIndex >= 0 && root.selectedIndex < trayList.count) {
                    trayList.positionViewAtIndex(root.selectedIndex, ListView.Center)
                }
            })
        } else {
            trayList.contentY = 0
        }
    }

    onExpandedChanged: {
        if (expanded) {
            openDropdown()
        } else if (dropdownPopup.visible) {
            dropdownPopup.close()
        }
    }

    onVisibleChanged: {
        if (!visible && dropdownPopup.visible) {
            dropdownPopup.close()
        }
    }

    // 3D Neobrutalist Drop Shadow
    Rectangle {
        x: root.depthOffset
        y: root.depthOffset
        width: Math.max(0, root.width - root.depthOffset)
        height: Math.max(0, root.height - root.depthOffset)
        radius: Theme.radius
        color: root.expanded ? Theme.accent : Theme.shadowInk

        Behavior on color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }
    }

    // Trigger Surface
    Rectangle {
        id: triggerSurface
        width: Math.max(0, root.width - root.depthOffset)
        height: Math.max(0, root.height - root.depthOffset)
        radius: Theme.radius
        color: root.expanded
               ? Theme.surface
               : (triggerMouse.containsMouse
                  ? (Theme.isDarkMode ? Qt.lighter(Theme.surface, 1.07) : "#FAF6EE")
                  : Theme.surface)
        border.color: root.expanded ? Theme.accent : (Theme.isDarkMode ? "#0A0B0D" : Theme.border)
        border.width: Theme.borderWidth

        Behavior on color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }
        Behavior on border.color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }

        Rectangle {
            visible: Theme.isDarkMode && !root.expanded
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: Theme.borderWidth + 1
            anchors.rightMargin: Theme.borderWidth + 1
            anchors.topMargin: Theme.borderWidth
            height: 1
            color: "#F2EFEA"
            opacity: triggerMouse.containsMouse ? 0.26 : 0.18
        }

        Rectangle {
            visible: Theme.isDarkMode && !root.expanded
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.leftMargin: Theme.borderWidth
            anchors.topMargin: Theme.borderWidth + 1
            anchors.bottomMargin: Theme.borderWidth + 1
            width: 1
            color: "#F2EFEA"
            opacity: triggerMouse.containsMouse ? 0.16 : 0.10
        }

        transform: Translate {
            x: triggerMouse.pressed ? 2 : (triggerMouse.containsMouse && !root.expanded ? -1 : 0)
            y: triggerMouse.pressed ? 2 : (triggerMouse.containsMouse && !root.expanded ? -1 : 0)

            Behavior on x { NumberAnimation { duration: triggerMouse.pressed ? 110 : 160; easing.type: Easing.OutCubic } }
            Behavior on y { NumberAnimation { duration: triggerMouse.pressed ? 110 : 160; easing.type: Easing.OutCubic } }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 8
            spacing: 8

            Text {
                visible: root.label.length > 0
                text: root.label
                color: Theme.textSecondary
                font.family: Theme.fontHeading
                font.pixelSize: 12
                font.bold: true
            }

            Item {
                visible: root.showColorBadgeOnly || (root.label.length > 0 && root.selectedHasColor)
                Layout.fillWidth: true
                Layout.minimumWidth: 6
            }

            Rectangle {
                Layout.preferredWidth: root.showColorBadgeOnly ? 26 : 15
                Layout.preferredHeight: root.showColorBadgeOnly ? 18 : 15
                radius: 4
                border.color: Theme.border
                border.width: 1.5
                visible: root.selectedHasColor
                color: visible && root.model[root.selectedIndex] && root.model[root.selectedIndex].color
                       ? root.model[root.selectedIndex].color
                       : "transparent"

                Behavior on color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }
            }

            Text {
                visible: !root.showColorBadgeOnly
                Layout.fillWidth: root.label.length === 0 || !root.selectedHasColor
                Layout.minimumWidth: 0
                text: {
                    if (!root.model || root.selectedIndex < 0 || root.itemCount <= root.selectedIndex) return ""
                    return root.resolveItemText(root.model[root.selectedIndex])
                }
                color: Theme.textPrimary
                font.family: Theme.fontHeading
                font.pixelSize: 13
                font.bold: true
                elide: Text.ElideRight
                horizontalAlignment: root.label.length > 0
                                     ? (root.isRtl ? Text.AlignLeft : Text.AlignRight)
                                     : (root.isRtl ? Text.AlignRight : Text.AlignLeft)
            }

            Rectangle {
                Layout.preferredWidth: 24
                Layout.preferredHeight: 24
                radius: Math.max(4, Theme.radius - 1)
                color: root.expanded ? Theme.accent : Theme.surfaceAlt
                border.color: root.expanded ? Theme.accent : Theme.border
                border.width: 1.5

                Behavior on color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }
                Behavior on border.color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }

                BIcon {
                    anchors.centerIn: parent
                    name: "chevron-down"
                    size: 12
                    color: root.expanded ? "#FFFFFF" : Theme.textPrimary
                    rotation: root.expanded ? 180 : 0

                    Behavior on rotation { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
                }
            }
        }

        MouseArea {
            id: triggerMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.expanded = !root.expanded
        }
    }

    // Floating 3D Dropdown Overlay
    Popup {
        id: dropdownPopup
        parent: root
        width: root.width
        modal: false
        dim: false
        focus: true
        padding: 0
        margins: 0
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent

        background: Item {}

        enter: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 180; easing.type: Easing.OutCubic }
                NumberAnimation { property: "scale"; from: 0.97; to: 1.0; duration: 180; easing.type: Easing.OutCubic }
            }
        }

        exit: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 140; easing.type: Easing.OutCubic }
                NumberAnimation { property: "scale"; from: 1.0; to: 0.98; duration: 140; easing.type: Easing.OutCubic }
            }
        }

        onAboutToHide: {
            if (root.expanded) {
                root.expanded = false
            }
        }

        onClosed: {
            if (root.expanded) {
                root.expanded = false
            }
        }

        contentItem: Item {
            id: popupShell
            implicitWidth: root.width
            implicitHeight: root.popupTrayHeight + root.depthOffset
            LayoutMirroring.enabled: root.isRtl
            LayoutMirroring.childrenInherit: true

            Rectangle {
                x: root.depthOffset
                y: root.depthOffset
                width: Math.max(0, popupShell.width - root.depthOffset)
                height: Math.max(0, popupShell.height - root.depthOffset)
                radius: Theme.radius
                color: Theme.shadowInk
            }

            Rectangle {
                id: traySurface
                width: Math.max(0, popupShell.width - root.depthOffset)
                height: Math.max(0, popupShell.height - root.depthOffset)
                radius: Theme.radius
                color: Theme.surface
                border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border
                border.width: Theme.borderWidth
                clip: true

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
                    opacity: 0.16
                }

                ListView {
                    id: trayList
                    anchors.fill: parent
                    anchors.margins: Theme.borderWidth + 6
                    spacing: root.rowSpacing
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: dropdownPopup.visible ? root.model : null

                    ScrollBar.vertical: BScrollBar {
                        id: trayScroll
                    }

                    delegate: Item {
                        id: rowDelegate
                        required property var modelData
                        required property int index

                        width: Math.max(0, trayList.width - (trayScroll.visible ? 16 : 0))
                        height: root.rowHeight
                        x: (root.isRtl && trayScroll.visible) ? 16 : 0

                        readonly property bool isSelected: index === root.selectedIndex
                        readonly property bool hasColor: Boolean(modelData && modelData.color !== undefined)
                        readonly property color accentTone: (hasColor && modelData.isDefault !== true) ? modelData.color : Theme.accent

                        Rectangle {
                            visible: rowDelegate.isSelected
                            x: 2
                            y: 2
                            width: Math.max(0, rowDelegate.width - 2)
                            height: Math.max(0, rowDelegate.height - 2)
                            radius: Math.max(4, Theme.radius - 1)
                            color: Theme.shadowInk
                        }

                        Rectangle {
                            id: rowFace
                            width: rowDelegate.isSelected ? Math.max(0, rowDelegate.width - 2) : rowDelegate.width
                            height: rowDelegate.isSelected ? Math.max(0, rowDelegate.height - 2) : rowDelegate.height
                            radius: Math.max(4, Theme.radius - 1)

                            color: rowDelegate.isSelected
                                   ? (rowDelegate.hasColor && rowDelegate.modelData.isDefault !== true
                                      ? Qt.tint(Theme.surface, Qt.alpha(rowDelegate.modelData.color, Theme.isDarkMode ? 0.25 : 0.16))
                                      : Theme.surfaceAlt)
                                   : (rowMouse.containsMouse
                                      ? Theme.surfaceAlt
                                      : "transparent")

                            border.color: rowDelegate.isSelected
                                          ? Theme.border
                                          : (rowMouse.containsMouse ? Qt.alpha(Theme.border, 0.35) : "transparent")
                            border.width: rowDelegate.isSelected ? 1.5 : (rowMouse.containsMouse ? 1 : 0)

                            Behavior on color { ColorAnimation { duration: 160; easing.type: Easing.OutCubic } }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 8
                                spacing: 8

                                Rectangle {
                                    Layout.preferredWidth: 16
                                    Layout.preferredHeight: 16
                                    radius: 4
                                    border.color: Theme.border
                                    border.width: 1.5
                                    color: rowDelegate.hasColor ? rowDelegate.modelData.color : "transparent"
                                    visible: rowDelegate.hasColor
                                }

                                Text {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    text: root.resolveItemText(rowDelegate.modelData)
                                    color: Theme.textPrimary
                                    font.family: rowDelegate.isSelected ? Theme.fontHeading : Theme.fontBody
                                    font.pixelSize: 13
                                    font.weight: rowDelegate.isSelected ? Font.Bold : Font.Medium
                                    elide: Text.ElideRight
                                    horizontalAlignment: root.isRtl ? Text.AlignRight : Text.AlignLeft
                                }

                                Rectangle {
                                    visible: rowDelegate.isSelected
                                    Layout.preferredWidth: 20
                                    Layout.preferredHeight: 20
                                    radius: Math.max(3, Theme.radius - 2)
                                    color: rowDelegate.accentTone
                                    border.color: Theme.border
                                    border.width: 1.5

                                    BIcon {
                                        anchors.centerIn: parent
                                        name: "check"
                                        size: 10
                                        color: "#FFFFFF"
                                    }
                                }
                            }

                            MouseArea {
                                id: rowMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    const idx = rowDelegate.index
                                    const data = rowDelegate.modelData
                                    root.expanded = false
                                    root.itemSelected(idx, data)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
