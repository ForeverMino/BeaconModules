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

    FileDialog {
        id: fileDialog
        onAccepted: root.attachAtCursor(selectedFile)
    }

    function attachAtCursor(fileUrl)
    {
        const html = NoteManager.attachFile(root.selectedNoteId, fileUrl)
        if (html.length > 0)
        {
            noteEditor.insert(noteEditor.cursorPosition, html)
            NoteManager.updateNote(root.selectedNoteId, noteEditor.text)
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

        BCard // left bar
        {
            title: "Notes"
            Layout.fillHeight: true
            Layout.fillWidth: false
            Layout.preferredWidth: parent.width * 0.2

            headerItem: BButton
            {
                text: Theme.isDarkMode ? "Light" : "Dark"
                buttonColor: Theme.surfaceAlt
                textColor: Theme.textPrimary
                onClicked: Theme.isDarkMode = !Theme.isDarkMode
            }

            BButton
            {
                fullWidth: true
                text: "+ New Note"
                onClicked: NoteManager.createNote("")
            }

            ListView
            {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: NoteManager.noteListModel
                spacing: 6
                ScrollBar.vertical: BScrollBar {}

                delegate: Rectangle
                {
                    width: ListView.view.width
                    height: 40
                    radius: Theme.radius
                    color: root.selectedNoteId === noteId
                           ? Theme.accent
                           : (ma.containsMouse ? Theme.surfaceAlt : "transparent")

                    required property int noteId
                    required property string noteName
                    required property string noteContent

                    Text
                    {
                        text: noteName.length > 0 ? noteName : "Untitled Note"
                        elide: Text.ElideRight
                        color: root.selectedNoteId === noteId ? "#FFFFFF" : Theme.textPrimary
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        verticalAlignment: Text.AlignVCenter
                    }

                    MouseArea
                    {
                        id: ma
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor

                        onClicked:
                        {
                            root.selectedNoteId = noteId
                            titleField.text = noteName
                            noteEditor.text = noteContent
                            NoteManager.selectNote(noteId)
                        }
                    }
                }
            }
        }

        BCard // note
        {
            enabled: root.selectedNoteId > 0
            opacity: enabled ? 1.0 : 0.45
            Layout.fillHeight: true
            Layout.fillWidth: true

            RowLayout
            {
                Layout.fillWidth: true
                spacing: 8
                z: 1

                BButton
                {
                    text: "Delete"
                    onClicked: {
                        if (NoteManager.deleteNote(root.selectedNoteId)) {
                            root.selectedNoteId = -1
                            titleField.text = ""
                            noteEditor.text = ""
                        }
                    }
                    buttonColor: "#C0392B"
                    textColor: "#FFFFFF"
                }

                BButton
                {
                    text: "+ Attachment"
                    onClicked: fileDialog.open()
                    buttonColor: Theme.surfaceAlt
                    textColor: Theme.textPrimary
                }

                BButton
                {
                    text: "B"
                    buttonColor: Theme.surfaceAlt
                    textColor: Theme.textPrimary
                    isSelected: boldAction.checked
                    onClicked: boldAction.trigger()
                }

                BButton
                {
                    text: "I"
                    buttonColor: Theme.surfaceAlt
                    textColor: Theme.textPrimary
                    isSelected: italicAction.checked
                    onClicked: italicAction.trigger()
                }

                BButton
                {
                    text: "U"
                    buttonColor: Theme.surfaceAlt
                    textColor: Theme.textPrimary
                    isSelected: underlineAction.checked
                    onClicked: underlineAction.trigger()
                }

                BTextInput
                {
                    id: titleField
                    placeholderText: "Note Title..."
                    Layout.fillWidth: true
                    onTextEdited: NoteManager.changeNoteName(root.selectedNoteId, text)
                }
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
                    anchors.fill: parent
                    onDropped: (drop) => {
                        if (drop.hasUrls) {
                            for (let i = 0; i < drop.urls.length; ++i) {
                                root.attachAtCursor(drop.urls[i])
                            }
                        }
                    }
                }
            }
        }
    }
}