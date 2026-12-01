import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import BeaconModules
import "../components"

Item
{
    id: root
    property int selectedNoteId: -1
    focus: true

    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    MouseArea {
        anchors.fill: parent
        z: -1
        onClicked: root.forceActiveFocus()
    }

    FileDialog {
        id: fileDialog
        onAccepted: root.attachAtCursor(selectedFile)
    }

    function attachAtCursor(fileUrl)
    {
        const html = NoteManager.attachFile(root.selectedNoteId, fileUrl, Theme.isDarkMode, Theme.accent)
        if (html.length > 0)
        {
            noteEditor.insert(noteEditor.cursorPosition, html)
            NoteManager.updateNote(root.selectedNoteId, noteEditor.text)
        }
    }

    Connections {
        target: Theme
        function onColorsChanged() {
            if (root.selectedNoteId > 0) {
                if (NoteManager.refreshThumbnails(root.selectedNoteId, Theme.isDarkMode, Theme.accent)) {
                    const savedPos = noteEditor.cursorPosition
                    const savedHtml = noteEditor.text
                    noteEditor.text = ""
                    noteEditor.text = savedHtml
                    noteEditor.cursorPosition = savedPos
                }
            }
        }
    }

    Action
    {
        id: boldAction
        shortcut: StandardKey.Bold
        enabled: root.selectedNoteId > 0
        onTriggered: {
            noteEditor.cursorSelection.font.bold = !noteEditor.cursorSelection.font.bold
            NoteManager.updateNote(root.selectedNoteId, noteEditor.text)
            noteEditor.forceActiveFocus()
        }
    }

    Action
    {
        id: italicAction
        shortcut: StandardKey.Italic
        enabled: root.selectedNoteId > 0
        onTriggered: {
            noteEditor.cursorSelection.font.italic = !noteEditor.cursorSelection.font.italic
            NoteManager.updateNote(root.selectedNoteId, noteEditor.text)
            noteEditor.forceActiveFocus()
        }
    }

    Action
    {
        id: underlineAction
        shortcut: StandardKey.Underline
        enabled: root.selectedNoteId > 0
        onTriggered: {
            noteEditor.cursorSelection.font.underline = !noteEditor.cursorSelection.font.underline
            NoteManager.updateNote(root.selectedNoteId, noteEditor.text)
            noteEditor.forceActiveFocus()
        }
    }

    RowLayout
    {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 16

        // Left Sidebar Card
        BCard
        {
            title: "Notes"
            Layout.fillHeight: true
            Layout.fillWidth: false
            Layout.minimumWidth: 230
            Layout.maximumWidth: 300
            Layout.preferredWidth: Math.max(230, Math.min(280, parent.width * 0.22))

            headerItem: BIconButton
            {
                iconName: Theme.isDarkMode ? "sun" : "moon"
                size: 34
                iconSize: 18
                buttonColor: Theme.surfaceAlt
                iconColor: Theme.textPrimary
                tooltipText: Theme.isDarkMode ? "Switch to Light Mode" : "Switch to Dark Mode"
                onClicked: {
                    root.forceActiveFocus()
                    Theme.isDarkMode = !Theme.isDarkMode
                }
            }

            BButton
            {
                fullWidth: true
                text: "+ New Note"
                onClicked: NoteManager.createNote("")
            }

            Rectangle
            {
                Layout.fillWidth: true
                height: 1
                color: Theme.border
                opacity: 0.18
            }

            Item
            {
                Layout.fillWidth: true
                Layout.fillHeight: true

                ListView
                {
                    id: noteList
                    anchors.fill: parent
                    clip: true
                    model: NoteManager.noteListModel
                    spacing: 8
                    ScrollBar.vertical: BScrollBar {}

                    delegate: Rectangle
                    {
                        width: ListView.view.width
                        height: 54
                        radius: Theme.radius
                        color: root.selectedNoteId === noteId
                               ? Theme.accent
                               : (ma.containsMouse ? Theme.surfaceAlt : "transparent")
                        border.width: root.selectedNoteId === noteId ? Theme.borderWidth : 0
                        border.color: Theme.border

                        Behavior on color { ColorAnimation { duration: 120 } }

                        required property int noteId
                        required property string noteName
                        required property string noteContent
                        required property var updatedDate

                        ColumnLayout
                        {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            anchors.topMargin: 8
                            anchors.bottomMargin: 8
                            spacing: 2

                            Text
                            {
                                Layout.fillWidth: true
                                text: noteName.length > 0 ? noteName : "Untitled Note"
                                elide: Text.ElideRight
                                font.family: Theme.fontBody
                                font.pixelSize: 14
                                font.bold: true
                                color: root.selectedNoteId === noteId ? "#FFFFFF" : Theme.textPrimary
                            }

                            Text
                            {
                                Layout.fillWidth: true
                                text: updatedDate ? Qt.formatDateTime(updatedDate, "MMM d · h:mm ap") : ""
                                elide: Text.ElideRight
                                font.family: Theme.fontBody
                                font.pixelSize: 11
                                color: root.selectedNoteId === noteId ? "#E6FFFFFF" : Theme.textSecondary
                            }
                        }

                        MouseArea
                        {
                            id: ma
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor

                            onClicked:
                            {
                                root.forceActiveFocus()
                                NoteManager.refreshThumbnails(noteId, Theme.isDarkMode, Theme.accent)
                                root.selectedNoteId = noteId
                                titleField.text = noteName
                                noteEditor.text = noteContent
                                NoteManager.selectNote(noteId)
                            }
                        }
                    }
                }

                Text
                {
                    anchors.centerIn: parent
                    visible: noteList.count === 0
                    text: "No notes yet"
                    color: Theme.textSecondary
                    font.family: Theme.fontBody
                    font.pixelSize: 13
                }
            }
        }

        // Right Note Editor Card
        BCard
        {
            Layout.fillHeight: true
            Layout.fillWidth: true

            // Clean Empty State when no note is selected
            Item
            {
                visible: root.selectedNoteId <= 0
                Layout.fillWidth: true
                Layout.fillHeight: true

                ColumnLayout
                {
                    anchors.centerIn: parent
                    spacing: 12

                    BIcon
                    {
                        name: "notes"
                        size: 44
                        color: Theme.textSecondary
                        Layout.alignment: Qt.AlignHCenter
                    }

                    Text
                    {
                        text: "No Note Selected"
                        color: Theme.textPrimary
                        font.family: Theme.fontHeading
                        font.pixelSize: 18
                        font.bold: true
                        Layout.alignment: Qt.AlignHCenter
                    }

                    Text
                    {
                        text: "Pick a note from the sidebar or create a new one"
                        color: Theme.textSecondary
                        font.family: Theme.fontBody
                        font.pixelSize: 13
                        Layout.alignment: Qt.AlignHCenter
                    }

                    BButton
                    {
                        text: "+ New Note"
                        Layout.alignment: Qt.AlignHCenter
                        Layout.topMargin: 4
                        onClicked: NoteManager.createNote("")
                    }
                }
            }

            // Active Note Editor
            ColumnLayout
            {
                visible: root.selectedNoteId > 0
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 14

                RowLayout
                {
                    Layout.fillWidth: true
                    spacing: 8
                    z: 1

                    BTextInput
                    {
                        id: titleField
                        placeholderText: "Note Title..."
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        onTextEdited: NoteManager.changeNoteName(root.selectedNoteId, text)
                    }

                    BButton
                    {
                        text: "B"
                        Layout.preferredWidth: 44
                        Layout.alignment: Qt.AlignVCenter
                        buttonColor: Theme.surfaceAlt
                        textColor: Theme.textPrimary
                        isSelected: noteEditor.cursorSelection.font.bold
                        onClicked: boldAction.trigger()
                    }

                    BButton
                    {
                        text: "I"
                        Layout.preferredWidth: 44
                        Layout.alignment: Qt.AlignVCenter
                        buttonColor: Theme.surfaceAlt
                        textColor: Theme.textPrimary
                        isSelected: noteEditor.cursorSelection.font.italic
                        onClicked: italicAction.trigger()
                    }

                    BButton
                    {
                        text: "U"
                        Layout.preferredWidth: 44
                        Layout.alignment: Qt.AlignVCenter
                        buttonColor: Theme.surfaceAlt
                        textColor: Theme.textPrimary
                        isSelected: noteEditor.cursorSelection.font.underline
                        onClicked: underlineAction.trigger()
                    }

                    Rectangle
                    {
                        width: 1
                        Layout.preferredHeight: 26
                        Layout.alignment: Qt.AlignVCenter
                        color: Theme.border
                        opacity: 0.2
                    }

                    BIconButton
                    {
                        iconName: "attach"
                        size: 42
                        iconSize: 19
                        Layout.alignment: Qt.AlignVCenter
                        buttonColor: Theme.surfaceAlt
                        iconColor: Theme.textPrimary
                        tooltipText: "Attach File"
                        onClicked: fileDialog.open()
                    }

                    BIconButton
                    {
                        iconName: "trash"
                        size: 42
                        iconSize: 19
                        Layout.alignment: Qt.AlignVCenter
                        buttonColor: "#C0392B"
                        hoverButtonColor: "#A93226"
                        iconColor: "#FFFFFF"
                        tooltipText: "Delete Note"
                        onClicked: {
                            if (NoteManager.deleteNote(root.selectedNoteId)) {
                                root.selectedNoteId = -1
                                titleField.text = ""
                                noteEditor.text = ""
                            }
                        }
                    }
                }

                Rectangle
                {
                    Layout.fillWidth: true
                    height: 1
                    color: Theme.border
                    opacity: 0.18
                }

                Item
                {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    ScrollView
                    {
                        anchors.fill: parent
                        clip: true

                        ScrollBar.vertical: BScrollBar {}

                        TextArea
                        {
                            id: noteEditor
                            wrapMode: TextArea.Wrap
                            cursorVisible: activeFocus
                            onTextEdited: NoteManager.updateNote(root.selectedNoteId, text)
                            textFormat: TextEdit.RichText
                            persistentSelection: true
                            onLinkActivated: (link) => NoteManager.openAttachment(link)

                            color: Theme.textPrimary
                            font.family: Theme.fontBody
                            font.pixelSize: 15
                            selectionColor: Theme.accent
                            selectedTextColor: "#FFFFFF"
                            background: null
                            placeholderText: "Start writing..."
                            placeholderTextColor: Theme.textSecondary

                            HoverHandler {
                                enabled: noteEditor.hoveredLink.length > 0
                                cursorShape: Qt.PointingHandCursor
                            }
                        }
                    }

                    DropArea
                    {
                        id: dropArea
                        anchors.fill: parent
                        onDropped: (drop) => {
                            if (drop.hasUrls) {
                                for (let i = 0; i < drop.urls.length; ++i) {
                                    root.attachAtCursor(drop.urls[i])
                                }
                            }
                        }
                    }

                    Rectangle
                    {
                        anchors.fill: parent
                        radius: Theme.radius
                        color: Qt.alpha(Theme.accent, 0.08)
                        border.color: Theme.accent
                        border.width: 2
                        visible: dropArea.containsDrag
                    }
                }
            }
        }
    }
}