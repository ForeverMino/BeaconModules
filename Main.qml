import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import BeaconModules
import "qml/Notes"
import "qml/Tasks"
import "qml/components"

ApplicationWindow {
    id: root
    width: 1170
    height: 700
    minimumWidth: 640
    minimumHeight: 480
    visible: true
    title: qsTr("Beacon Modules")
    color: Theme.background
    Behavior on color { ColorAnimation { duration: 200; easing.type: Easing.OutCubic } }

    property int activeModuleIndex: 0 // 0 = Notes, 1 = Tasks

    // Global Quick-Switcher Shortcut (works from anywhere in Notes or Tasks)
    Shortcut {
        sequence: "Ctrl+K"
        context: Qt.ApplicationShortcut
        onActivated: quickSwitcher.toggleSwitcher()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // Top Module Switcher Bar
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 54
            color: Theme.surface
            Behavior on color { ColorAnimation { duration: 200; easing.type: Easing.OutCubic } }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 12

                Text {
                    text: "BEACON MODULES"
                    font.family: Theme.fontHeading
                    font.bold: true
                    font.pixelSize: 15
                    font.letterSpacing: 1.2
                    color: Theme.textPrimary
                }

                Rectangle {
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: 20
                    color: Theme.border
                    opacity: 0.25
                }

                RowLayout {
                    spacing: 8

                    BButton {
                        implicitHeight: 36
                        iconName: "notes"
                        text: "Notes"
                        isSelected: root.activeModuleIndex === 0
                        buttonColor: root.activeModuleIndex === 0 ? Theme.accent : Theme.surfaceAlt
                        textColor: root.activeModuleIndex === 0 ? "#FFFFFF" : Theme.textPrimary
                        onClicked: root.activeModuleIndex = 0
                    }

                    BButton {
                        implicitHeight: 36
                        iconName: "check"
                        text: "Tasks"
                        isSelected: root.activeModuleIndex === 1
                        buttonColor: root.activeModuleIndex === 1 ? Theme.accent : Theme.surfaceAlt
                        textColor: root.activeModuleIndex === 1 ? "#FFFFFF" : Theme.textPrimary
                        onClicked: root.activeModuleIndex = 1
                    }
                }

                Item { Layout.fillWidth: true }

                // Tactile Quick-Switcher Search Bar Pill (Ctrl+K)
                Item {
                    id: quickSwitcherTrigger
                    readonly property int depthOffset: Theme.shadowOffset
                    Layout.alignment: Qt.AlignVCenter
                    implicitWidth: 214 + depthOffset
                    implicitHeight: 36 + depthOffset

                    Rectangle {
                        x: quickSwitcherTrigger.depthOffset
                        y: quickSwitcherTrigger.depthOffset
                        width: Math.max(0, parent.width - quickSwitcherTrigger.depthOffset)
                        height: Math.max(0, parent.height - quickSwitcherTrigger.depthOffset)
                        radius: Theme.radius
                        color: Theme.shadowInk
                    }

                    Rectangle {
                        width: Math.max(0, parent.width - quickSwitcherTrigger.depthOffset)
                        height: Math.max(0, parent.height - quickSwitcherTrigger.depthOffset)
                        radius: Theme.radius
                        color: qsTriggerMa.containsMouse
                               ? (Theme.isDarkMode ? Qt.lighter(Theme.surfaceAlt, 1.08) : Theme.surface)
                               : (Theme.isDarkMode ? Theme.surfaceAlt : Theme.background)
                        border.width: Theme.borderWidth
                        border.color: qsTriggerMa.containsMouse
                                      ? Theme.accent
                                      : (Theme.isDarkMode ? "#0A0B0D" : Theme.border)

                        Behavior on color { ColorAnimation { duration: 160; easing.type: Easing.OutCubic } }
                        Behavior on border.color { ColorAnimation { duration: 160; easing.type: Easing.OutCubic } }

                        transform: Translate {
                            x: qsTriggerMa.pressed ? quickSwitcherTrigger.depthOffset : (qsTriggerMa.containsMouse ? -1 : 0)
                            y: qsTriggerMa.pressed ? quickSwitcherTrigger.depthOffset : (qsTriggerMa.containsMouse ? -1 : 0)
                            Behavior on x { NumberAnimation { duration: qsTriggerMa.pressed ? 100 : 160; easing.type: Easing.OutCubic } }
                            Behavior on y { NumberAnimation { duration: qsTriggerMa.pressed ? 100 : 160; easing.type: Easing.OutCubic } }
                        }

                        // Subtle dark-mode top rim highlight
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
                            opacity: 0.14
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 11
                            anchors.rightMargin: 8
                            spacing: 8

                            BIcon {
                                name: "search"
                                size: 14
                                color: qsTriggerMa.containsMouse ? Theme.accent : Theme.textSecondary
                                Layout.alignment: Qt.AlignVCenter
                            }

                            Text {
                                Layout.fillWidth: true
                                text: "Search..."
                                font.family: Theme.fontBody
                                font.pixelSize: 13
                                color: Theme.textSecondary
                                Layout.alignment: Qt.AlignVCenter
                            }

                            // Crisp tactile keycap badge
                            Item {
                                Layout.alignment: Qt.AlignVCenter
                                implicitWidth: qsKeyText.implicitWidth + 12 + 1
                                implicitHeight: 20 + 2

                                Rectangle {
                                    x: 1
                                    y: 2
                                    width: parent.width - 1
                                    height: parent.height - 2
                                    radius: 4
                                    color: Theme.shadowInk
                                }

                                Rectangle {
                                    width: parent.width - 1
                                    height: parent.height - 2
                                    radius: 4
                                    color: Theme.surfaceAlt
                                    border.width: 1.5
                                    border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

                                    Text {
                                        id: qsKeyText
                                        anchors.centerIn: parent
                                        text: "Ctrl+K"
                                        font.family: Theme.fontMono
                                        font.pixelSize: 10
                                        font.bold: true
                                        color: Theme.textPrimary
                                    }
                                }
                            }
                        }
                    }

                    MouseArea {
                        id: qsTriggerMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: quickSwitcher.openSwitcher()
                    }
                }

                BIconButton {
                    iconName: Theme.isDarkMode ? "sun" : "moon"
                    size: 34
                    iconSize: 18
                    buttonColor: Theme.surfaceAlt
                    iconColor: Theme.textPrimary
                    tooltipText: Theme.isDarkMode ? "Switch to Light Mode" : "Switch to Dark Mode"
                    onClicked: Theme.isDarkMode = !Theme.isDarkMode
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: Theme.borderWidth
                color: Theme.border
            }
        }

        // Active Module Viewport
        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: root.activeModuleIndex

            NotesView {
                id: notesView
                externalModalOpen: quickSwitcher.visible
                onOpenLinkedTaskRequested: function(taskId) {
                    root.activeModuleIndex = 1
                    if (!tasksView.openTaskById(taskId)) {
                        root.activeModuleIndex = 0
                    }
                }
            }

            TasksView {
                id: tasksView
                externalModalOpen: quickSwitcher.visible
                onOpenLinkedNoteRequested: function(noteId) {
                    root.activeModuleIndex = 0
                    if (!notesView.openNoteById(noteId)) {
                        root.activeModuleIndex = 1
                    }
                }
            }
        }
    }

    BQuickSwitcher {
        id: quickSwitcher
        parent: Overlay.overlay
        onOpenNote: function(noteId) {
            root.activeModuleIndex = 0
            notesView.openNoteById(noteId)
        }
        onOpenNotebook: function(notebookId) {
            root.activeModuleIndex = 0
            notesView.openNotebookById(notebookId)
        }
        onOpenTask: function(taskId) {
            root.activeModuleIndex = 1
            tasksView.openTaskById(taskId)
        }
        onOpenProject: function(projectId) {
            root.activeModuleIndex = 1
            tasksView.openProjectById(projectId)
        }
        onOpenSmartView: function(tabId) {
            root.activeModuleIndex = 1
            tasksView.openSmartViewById(tabId)
        }
        onOpenTaskView: function(viewMode) {
            root.activeModuleIndex = 1
            tasksView.openStandardView(viewMode)
        }
        onOpenAnalytics: {
            root.activeModuleIndex = 1
            tasksView.openAnalyticsView()
        }
        onCreateNewNote: {
            root.activeModuleIndex = 0
            Qt.callLater(() => notesView.openNewNoteModal())
        }
        onCreateNewTask: {
            root.activeModuleIndex = 1
            Qt.callLater(() => tasksView.openQuickAddModal())
        }
        onToggleTheme: {
            Theme.isDarkMode = !Theme.isDarkMode
        }
    }
}