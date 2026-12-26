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
                onOpenLinkedTaskRequested: function(taskId) {
                    root.activeModuleIndex = 1
                    if (!tasksView.openTaskById(taskId)) {
                        root.activeModuleIndex = 0
                    }
                }
            }

            TasksView {
                id: tasksView
                onOpenLinkedNoteRequested: function(noteId) {
                    root.activeModuleIndex = 0
                    if (!notesView.openNoteById(noteId)) {
                        root.activeModuleIndex = 1
                    }
                }
            }
        }
    }
}