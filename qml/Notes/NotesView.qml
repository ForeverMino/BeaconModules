pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import BeaconModules
import "../components"

Item {
    id: root
    focus: true

    // qmllint disable missing-property
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    // qmllint enable missing-property
    LayoutMirroring.childrenInherit: true

    // Active editor & collapsible toolbar state
    property int selectedNoteId: -1
    property var selectedNoteDetails: ({})
    property bool searchOpen: false
    property bool filterOpen: false
    property bool formatBarOpen: false
    property bool findBarOpen: false
    property bool zenMode: false
    readonly property bool anyModalOpen: newNoteModal.opened || notebookModal.opened || organizeModal.opened

    // Notebook & new-note modal state
    property int editingNotebookId: 0
    property string notebookModalColor: "#2E8B82"
    property string newNoteColorHex: ""

    // Tag creator color state inside Organize modal
    property string newTagColorHex: "#704264"

    // 20-color Beacon palette options for Notebooks & Tags
    readonly property var paletteColorOptions: {
        const palettes = Theme.availablePalettes || []
        const out = []
        for (let i = 0; i < palettes.length; ++i) {
            out.push({
                name: palettes[i].name,
                color: palettes[i].color,
                hex: String(palettes[i].color)
            })
        }
        return out
    }

    // Default + 20 Beacon palette colors for per-note coloring
    readonly property var noteColorOptions: {
        const out = [{ name: "Default", color: Theme.surfaceAlt, hex: "", isDefault: true }]
        for (let i = 0; i < paletteColorOptions.length; ++i) {
            out.push({
                name: paletteColorOptions[i].name,
                color: paletteColorOptions[i].color,
                hex: paletteColorOptions[i].hex,
                isDefault: false
            })
        }
        return out
    }

    function paletteIndexForHex(hex) {
        const target = String(hex || "").toLowerCase()
        for (let i = 0; i < paletteColorOptions.length; ++i) {
            if (paletteColorOptions[i].hex.toLowerCase() === target) return i
        }
        return 0
    }

    function noteColorIndexForHex(hex) {
        const target = String(hex || "").trim().toLowerCase()
        if (target.length === 0) return 0
        for (let i = 1; i < noteColorOptions.length; ++i) {
            if (noteColorOptions[i].hex.toLowerCase() === target) return i
        }
        return 0
    }

    function findNotebookInfo(notebookId) {
        if (!notebookId || notebookId <= 0) return null
        const model = NoteManager.notebookListModel
        const count = model.rowCount()
        for (let i = 0; i < count; ++i) {
            const idx = model.index(i, 0)
            if (model.data(idx, Qt.UserRole + 1) === notebookId) {
                return {
                    notebookId: notebookId,
                    name: model.data(idx, Qt.UserRole + 2) || "",
                    colorHex: model.data(idx, Qt.UserRole + 3) || "#2E8B82"
                }
            }
        }
        return null
    }

    function noteHasTag(tagName) {
        const tags = root.selectedNoteDetails.tags || []
        const lower = String(tagName || "").toLowerCase()
        for (let i = 0; i < tags.length; ++i) {
            if (String(tags[i]).toLowerCase() === lower) return true
        }
        return false
    }

    function refreshSelectedDetails() {
        if (root.selectedNoteId > 0) {
            root.selectedNoteDetails = NoteManager.getNoteDetails(root.selectedNoteId)
        } else {
            root.selectedNoteDetails = ({})
        }
    }

    function selectAndLoadNote(id, name, content) {
        root.forceActiveFocus()
        NoteManager.refreshThumbnails(id, Theme.isDarkMode, Theme.accent)
        root.selectedNoteId = id
        titleField.text = name
        editorHelper.loading = true
        noteEditor.text = content
        editorHelper.loading = false
        NoteManager.selectNote(id)
        root.refreshSelectedDetails()
        editorHelper.clearFind()
        findInNoteInput.text = ""
    }

    function openNewNoteModal() {
        newNoteTitleInput.text = ""
        root.newNoteColorHex = ""
        newNoteModal.open()
        newNoteTitleInput.forceActiveFocus()
    }

    function attachAtCursor(fileUrl) {
        const html = NoteManager.attachFile(root.selectedNoteId, fileUrl, Theme.isDarkMode, Theme.accent)
        if (html.length > 0) {
            noteEditor.insert(noteEditor.cursorPosition, html)
            NoteManager.updateNote(root.selectedNoteId, noteEditor.text)
        }
    }

    function openNoteById(targetNoteId) {
        if (targetNoteId <= 0) return false
        const model = NoteManager.noteListModel
        const count = model.rowCount()
        for (let i = 0; i < count; ++i) {
            const idx = model.index(i, 0)
            const id = model.data(idx, Qt.UserRole + 1)
            if (id === targetNoteId) {
                const name = model.data(idx, Qt.UserRole + 2) || ""
                const content = model.data(idx, Qt.UserRole + 5) || ""
                NoteManager.refreshThumbnails(id, Theme.isDarkMode, Theme.accent)
                root.selectedNoteId = id
                titleField.text = name
                editorHelper.loading = true
                noteEditor.text = content
                editorHelper.loading = false
                NoteManager.selectNote(id)
                root.refreshSelectedDetails()
                editorHelper.clearFind()
                findInNoteInput.text = ""

                // Locate note in proxy model; clear filters if hidden so user always sees it
                const proxy = NoteManager.noteProxyModel
                let proxyRow = -1
                for (let r = 0; r < proxy.rowCount(); ++r) {
                    if (proxy.data(proxy.index(r, 0), Qt.UserRole + 1) === targetNoteId) {
                        proxyRow = r
                        break
                    }
                }
                if (proxyRow < 0) {
                    NoteManager.clearFilters()
                    NoteManager.selectView(0)
                    for (let r = 0; r < proxy.rowCount(); ++r) {
                        if (proxy.data(proxy.index(r, 0), Qt.UserRole + 1) === targetNoteId) {
                            proxyRow = r
                            break
                        }
                    }
                }
                if (proxyRow >= 0) {
                    noteList.positionViewAtIndex(proxyRow, ListView.Contain)
                }
                return true
            }
        }
        return false
    }

    function openCreateNotebookModal() {
        root.editingNotebookId = 0
        notebookNameInput.text = ""
        root.notebookModalColor = "#2E8B82"
        notebookModal.open()
        notebookNameInput.forceActiveFocus()
    }

    function openEditNotebookModal(nbId, nbName, nbColor) {
        root.editingNotebookId = nbId
        notebookNameInput.text = nbName
        root.notebookModalColor = nbColor || "#2E8B82"
        notebookModal.open()
        notebookNameInput.forceActiveFocus()
    }

    // Inline reusable components
    component NavItemRow: Item {
        id: navItem
        property string iconName: "notes"
        property string label: ""
        property int badgeCount: 0
        property bool active: false
        property color cardColor: "transparent"
        property bool editable: false
        signal clicked()
        signal editClicked()

        readonly property bool hasCardColor: cardColor.a > 0

        Layout.fillWidth: true
        implicitHeight: 36

        Rectangle {
            anchors.fill: parent
            radius: Theme.radius
            color: navItem.active
                   ? (navItem.hasCardColor ? navItem.cardColor : Theme.accent)
                   : (navHover.hovered ? Theme.surfaceAlt : "transparent")
            border.width: navItem.active ? Theme.borderWidth : 0
            border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

            Behavior on color { ColorAnimation { duration: 110 } }

            // Dark Mode top-left catch-light on active row
            Rectangle {
                visible: Theme.isDarkMode && navItem.active
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: Theme.borderWidth + 1
                anchors.rightMargin: Theme.borderWidth + 1
                anchors.topMargin: Theme.borderWidth
                height: 1
                color: "#F2EFEA"
                opacity: 0.24
            }

            Rectangle {
                visible: Theme.isDarkMode && navItem.active
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.leftMargin: Theme.borderWidth
                anchors.topMargin: Theme.borderWidth + 1
                anchors.bottomMargin: Theme.borderWidth + 1
                width: 1
                color: "#F2EFEA"
                opacity: 0.14
            }

            HoverHandler {
                id: navHover
                cursorShape: Qt.PointingHandCursor
            }

            TapHandler {
                onTapped: {
                    root.forceActiveFocus()
                    navItem.clicked()
                }
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 8
                spacing: 8

                BIcon {
                    name: navItem.iconName
                    size: 14
                    color: navItem.active
                           ? "#FFFFFF"
                           : (navItem.hasCardColor ? navItem.cardColor : Theme.textSecondary)
                }

                Text {
                    Layout.fillWidth: true
                    text: navItem.label
                    elide: Text.ElideRight
                    font.family: Theme.fontBody
                    font.pixelSize: 13
                    font.bold: navItem.active
                    color: navItem.active ? "#FFFFFF" : Theme.textPrimary
                }

                Rectangle {
                    visible: navItem.editable && navHover.hovered
                    Layout.preferredWidth: 22
                    Layout.preferredHeight: 22
                    radius: 4
                    color: editBtnHover.hovered
                           ? (navItem.active ? Qt.rgba(255, 255, 255, 0.22) : Theme.surface)
                           : "transparent"

                    BIcon {
                        anchors.centerIn: parent
                        name: "edit"
                        size: 11
                        color: navItem.active ? "#FFFFFF" : Theme.textSecondary
                    }

                    HoverHandler {
                        id: editBtnHover
                        cursorShape: Qt.PointingHandCursor
                    }

                    TapHandler {
                        onTapped: navItem.editClicked()
                    }
                }

                Text {
                    visible: navItem.badgeCount > 0
                    text: String(navItem.badgeCount)
                    font.family: Theme.fontMono
                    font.pixelSize: 11
                    font.bold: true
                    color: navItem.active ? "#E6FFFFFF" : Theme.textSecondary
                }
            }
        }
    }

    component TactileChip: Item {
        id: chip
        property string label: ""
        property bool active: false
        property color activeColor: Theme.accent
        property color dotColor: "transparent"
        property string tooltipText: ""
        signal clicked()

        readonly property int depthOffset: 2
        implicitWidth: chipRow.implicitWidth + 18 + depthOffset
        implicitHeight: 26 + depthOffset

        Rectangle {
            x: chip.depthOffset
            y: chip.depthOffset
            width: Math.max(0, chip.width - chip.depthOffset)
            height: Math.max(0, chip.height - chip.depthOffset)
            radius: Math.max(4, Theme.radius - 1)
            color: Theme.shadowInk
        }

        Rectangle {
            id: chipFace
            width: Math.max(0, chip.width - chip.depthOffset)
            height: Math.max(0, chip.height - chip.depthOffset)
            radius: Math.max(4, Theme.radius - 1)
            color: chip.active
                   ? chip.activeColor
                   : (chipHover.hovered ? Theme.surfaceAlt : Theme.surface)
            border.width: 1.5
            border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

            Behavior on color { ColorAnimation { duration: 100 } }

            transform: Translate {
                x: (chipTap.pressed || chip.active) ? chip.depthOffset : 0
                y: (chipTap.pressed || chip.active) ? chip.depthOffset : 0
                Behavior on x { NumberAnimation { duration: 70; easing.type: Easing.OutQuad } }
                Behavior on y { NumberAnimation { duration: 70; easing.type: Easing.OutQuad } }
            }

            RowLayout {
                id: chipRow
                anchors.centerIn: parent
                spacing: 5

                Rectangle {
                    visible: chip.dotColor.a > 0
                    Layout.preferredWidth: 8
                    Layout.preferredHeight: 8
                    radius: 2
                    color: chip.active ? "#FFFFFF" : chip.dotColor
                    border.width: 1
                    border.color: chip.active ? Qt.rgba(0, 0, 0, 0.25) : Theme.border
                }

                Text {
                    text: chip.label
                    font.family: Theme.fontBody
                    font.pixelSize: 12
                    font.bold: true
                    color: chip.active ? "#FFFFFF" : Theme.textPrimary
                }
            }

            HoverHandler {
                id: chipHover
                cursorShape: Qt.PointingHandCursor
            }

            TapHandler {
                id: chipTap
                onTapped: chip.clicked()
            }
        }

        ToolTip {
            visible: chip.tooltipText.length > 0 && chipHover.hovered
            delay: 350
            text: chip.tooltipText
            contentItem: Text {
                text: chip.tooltipText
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

    // Non-clickable Paper & Ink info badge (matches TasksView)
    component NoteInfoBadge: Rectangle {
        id: infoBadge
        property string label: ""
        property color badgeColor: Theme.accent
        property color swatchColor: "transparent"

        implicitWidth: badgeRow.implicitWidth + 14
        implicitHeight: 22
        radius: 4
        color: infoBadge.badgeColor
        border.width: 1.5
        border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

        RowLayout {
            id: badgeRow
            anchors.centerIn: parent
            spacing: 5

            Rectangle {
                visible: infoBadge.swatchColor.a > 0
                Layout.preferredWidth: 7
                Layout.preferredHeight: 7
                radius: 2
                color: infoBadge.swatchColor
            }

            Text {
                text: infoBadge.label
                font.family: Theme.fontHeading
                font.pixelSize: 11
                font.bold: true
                color: "#FFFFFF"
            }
        }
    }

    // Background click clears input focus
    MouseArea {
        anchors.fill: parent
        z: -1
        onClicked: root.forceActiveFocus()
    }

    FileDialog {
        id: fileDialog
        onAccepted: root.attachAtCursor(selectedFile)
    }

    // Theme & metadata change listeners
    Connections {
        target: Theme
        function onColorsChanged() {
            if (root.selectedNoteId > 0) {
                if (NoteManager.refreshThumbnails(root.selectedNoteId, Theme.isDarkMode, Theme.accent)) {
                    const savedPos = noteEditor.cursorPosition
                    const savedHtml = noteEditor.text
                    editorHelper.loading = true
                    noteEditor.text = ""
                    noteEditor.text = savedHtml
                    noteEditor.cursorPosition = savedPos
                    editorHelper.loading = false
                }
            }
        }
    }

    Connections {
        target: NoteManager
        function onNoteMetadataChanged(noteId) {
            if (noteId === root.selectedNoteId) {
                root.refreshSelectedDetails()
            }
        }
        function onCountsChanged() {
            if (root.selectedNoteId > 0) {
                root.refreshSelectedDetails()
            }
        }
    }

    // Rich-text formatting, live stats & find-in-note helper
    NoteEditorHelper {
        id: editorHelper
        document: noteEditor.textDocument
        cursorPosition: noteEditor.cursorPosition
        selectionStart: noteEditor.selectionStart
        selectionEnd: noteEditor.selectionEnd

        onContentEdited: {
            if (root.selectedNoteId > 0) {
                NoteManager.updateNote(root.selectedNoteId, noteEditor.text)
                editorHelper.refreshStats()
            }
            noteEditor.forceActiveFocus()
        }

        onFocusEditorRequested: noteEditor.forceActiveFocus()

        onSelectRangeRequested: function(start, end) {
            noteEditor.select(start, end)
            const rect = noteEditor.positionToRectangle(start)
            const flick = editorScroll.contentItem as Flickable
            if (flick && flick.contentHeight > editorScroll.height) {
                const targetY = Math.max(0, Math.min(rect.y - editorScroll.height * 0.35, flick.contentHeight - editorScroll.height))
                flick.contentY = targetY
            }
        }
    }

    // Keyboard shortcuts
    Action {
        id: boldAction
        shortcut: StandardKey.Bold
        enabled: root.visible && root.selectedNoteId > 0 && noteEditor.activeFocus
        onTriggered: editorHelper.toggleBold()
    }

    Action {
        id: italicAction
        shortcut: StandardKey.Italic
        enabled: root.visible && root.selectedNoteId > 0 && noteEditor.activeFocus
        onTriggered: editorHelper.toggleItalic()
    }

    Action {
        id: underlineAction
        shortcut: StandardKey.Underline
        enabled: root.visible && root.selectedNoteId > 0 && noteEditor.activeFocus
        onTriggered: editorHelper.toggleUnderline()
    }

    Shortcut {
        sequences: [StandardKey.New]
        enabled: root.visible && !root.anyModalOpen
        onActivated: root.openNewNoteModal()
    }

    Shortcut {
        sequence: "Ctrl+K"
        enabled: root.visible && !root.anyModalOpen
        onActivated: {
            root.zenMode = false
            root.searchOpen = true
            searchInput.forceActiveFocus()
            searchInput.selectAll()
        }
    }

    Shortcut {
        sequences: [StandardKey.Find]
        enabled: root.visible && root.selectedNoteId > 0 && !root.anyModalOpen
        onActivated: {
            root.findBarOpen = true
            findInNoteInput.forceActiveFocus()
            findInNoteInput.selectAll()
        }
    }

    Shortcut {
        sequence: "Ctrl+\\"
        enabled: root.visible && root.selectedNoteId > 0 && !root.anyModalOpen
        onActivated: root.zenMode = !root.zenMode
    }

    // Main Split Layout
    RowLayout {
        id: mainSplit
        anchors.fill: parent
        anchors.margins: 16
        spacing: 0

        // Animated Sidebar Wrapper (smooth slide-collapse for Zen Mode)
        Item {
            id: sidebarWrapper
            property real openProgress: root.zenMode ? 0.0 : 1.0
            readonly property real targetWidth: Math.max(260, Math.min(300, mainSplit.width * 0.25))
            Layout.fillHeight: true
            Layout.fillWidth: false
            Layout.preferredWidth: Math.round((targetWidth + 16) * openProgress)
            Layout.minimumWidth: 0
            clip: true
            opacity: openProgress
            visible: !root.zenMode || openProgress > 0.001

            Behavior on openProgress {
                NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
            }

            // Left Sidebar Card
            BCard {
                anchors.right: parent.right
                anchors.rightMargin: 16
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: sidebarWrapper.targetWidth
                title: "Notes"

            headerItem: [
                BIconButton {
                    iconName: "search"
                    size: 30
                    iconSize: 14
                    buttonColor: (root.searchOpen || NoteManager.searchQuery.length > 0) ? Theme.accent : Theme.surfaceAlt
                    iconColor: (root.searchOpen || NoteManager.searchQuery.length > 0) ? "#FFFFFF" : Theme.textPrimary
                    tooltipText: "Search Notes (Ctrl+K)"
                    onClicked: {
                        root.searchOpen = !root.searchOpen
                        if (root.searchOpen) {
                            searchInput.forceActiveFocus()
                        } else if (NoteManager.searchQuery.length > 0) {
                            searchInput.text = ""
                            NoteManager.setSearchQuery("")
                        }
                    }
                },
                BIconButton {
                    iconName: "filter"
                    size: 30
                    iconSize: 14
                    buttonColor: (root.filterOpen || NoteManager.tagFilter.length > 0) ? Theme.accent : Theme.surfaceAlt
                    iconColor: (root.filterOpen || NoteManager.tagFilter.length > 0) ? "#FFFFFF" : Theme.textPrimary
                    tooltipText: "Sort & Filter by Tag"
                    onClicked: root.filterOpen = !root.filterOpen
                },
                BIconButton {
                    iconName: "plus"
                    size: 30
                    iconSize: 14
                    buttonColor: Theme.accent
                    iconColor: "#FFFFFF"
                    tooltipText: "New Note (Ctrl+N)"
                    onClicked: root.openNewNoteModal()
                }
            ]

            // Collapsible Search Bar
            RowLayout {
                visible: root.searchOpen || NoteManager.searchQuery.length > 0
                Layout.fillWidth: true
                spacing: 6

                BTextInput {
                    id: searchInput
                    placeholderText: "Search notes..."
                    Layout.fillWidth: true
                    implicitHeight: 36 + Theme.shadowOffset
                    onTextEdited: NoteManager.setSearchQuery(text)
                }

                BIconButton {
                    visible: NoteManager.searchQuery.length > 0
                    iconName: "x"
                    size: 32
                    iconSize: 12
                    buttonColor: Theme.surfaceAlt
                    iconColor: Theme.textPrimary
                    tooltipText: "Clear Search"
                    onClicked: {
                        searchInput.text = ""
                        NoteManager.setSearchQuery("")
                    }
                }
            }

            // Collapsible Sort & Tag Filter Panel
            ColumnLayout {
                visible: root.filterOpen
                Layout.fillWidth: true
                spacing: 8

                Text {
                    text: "SORT BY"
                    font.family: Theme.fontHeading
                    font.pixelSize: 10
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: Theme.textSecondary
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 6

                    TactileChip {
                        label: "Updated"
                        active: NoteManager.sortMode === 0
                        onClicked: NoteManager.setSortMode(0)
                    }
                    TactileChip {
                        label: "Created"
                        active: NoteManager.sortMode === 1
                        onClicked: NoteManager.setSortMode(1)
                    }
                    TactileChip {
                        label: "A–Z"
                        active: NoteManager.sortMode === 2
                        onClicked: NoteManager.setSortMode(2)
                    }
                }

                Text {
                    visible: NoteManager.availableTags.length > 0
                    text: "TAG"
                    font.family: Theme.fontHeading
                    font.pixelSize: 10
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: Theme.textSecondary
                }

                Flow {
                    visible: NoteManager.availableTags.length > 0
                    Layout.fillWidth: true
                    spacing: 6

                    TactileChip {
                        label: "All"
                        active: NoteManager.tagFilter.length === 0
                        onClicked: NoteManager.setTagFilter("")
                    }

                    Repeater {
                        model: NoteManager.availableTags
                        delegate: TactileChip {
                            required property string modelData
                            label: modelData
                            active: NoteManager.tagFilter.toLowerCase() === modelData.toLowerCase()
                            activeColor: NoteManager.tagColorHex(modelData)
                            onClicked: {
                                if (active) NoteManager.setTagFilter("")
                                else NoteManager.setTagFilter(modelData)
                            }
                        }
                    }
                }
            }

            // Built-in Views (All Notes, Pinned)
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                NavItemRow {
                    iconName: "notes"
                    label: "All Notes"
                    badgeCount: NoteManager.allNotesCount
                    active: NoteManager.currentView === 0
                    onClicked: NoteManager.selectView(0)
                }

                NavItemRow {
                    iconName: "pin"
                    label: "Pinned"
                    badgeCount: NoteManager.pinnedCount
                    active: NoteManager.currentView === 1
                    onClicked: NoteManager.selectView(1)
                }
            }

            // Notebooks Section
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true

                    Text {
                        Layout.fillWidth: true
                        text: "NOTEBOOKS"
                        font.family: Theme.fontHeading
                        font.pixelSize: 10
                        font.bold: true
                        font.letterSpacing: 0.9
                        color: Theme.textSecondary
                    }

                    BIconButton {
                        iconName: "plus"
                        size: 24
                        iconSize: 11
                        buttonColor: Theme.surfaceAlt
                        iconColor: Theme.textPrimary
                        tooltipText: "New Notebook"
                        onClicked: root.openCreateNotebookModal()
                    }
                }

                ListView {
                    id: notebookList
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(130, contentHeight)
                    visible: count > 0
                    clip: true
                    spacing: 5
                    model: NoteManager.notebookListModel
                    ScrollBar.vertical: BScrollBar {}

                    delegate: NavItemRow {
                        id: nbDelegate
                        required property int notebookId
                        required property string name
                        required property string colorHex
                        required property int noteCount

                        width: ListView.view.width
                        height: 36
                        iconName: "folder"
                        cardColor: nbDelegate.colorHex
                        label: nbDelegate.name
                        badgeCount: nbDelegate.noteCount
                        editable: true
                        active: NoteManager.currentView === 2 && NoteManager.selectedNotebookId === nbDelegate.notebookId
                        onClicked: NoteManager.selectNotebook(nbDelegate.notebookId)
                        onEditClicked: root.openEditNotebookModal(nbDelegate.notebookId, nbDelegate.name, nbDelegate.colorHex)
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.border
                opacity: 0.18
            }

            // Minimal Note Cards List
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                ListView {
                    id: noteList
                    anchors.fill: parent
                    clip: true
                    model: NoteManager.noteProxyModel
                    spacing: 8
                    ScrollBar.vertical: BScrollBar {}

                    delegate: Rectangle {
                        id: noteDelegate
                        required property int noteId
                        required property string noteName
                        required property string noteContent
                        required property var updatedDate
                        required property bool isPinned
                        required property string colorHex

                        readonly property bool isCurrent: root.selectedNoteId === noteDelegate.noteId
                        readonly property bool hasCustomColor: noteDelegate.colorHex.length > 0

                        width: ListView.view.width
                        height: 54
                        radius: Theme.radius
                        color: {
                            if (noteDelegate.isCurrent) {
                                return noteDelegate.hasCustomColor ? noteDelegate.colorHex : Theme.accent
                            }
                            if (noteDelegate.hasCustomColor) {
                                const alpha = ma.containsMouse
                                              ? (Theme.isDarkMode ? 0.30 : 0.22)
                                              : (Theme.isDarkMode ? 0.18 : 0.12)
                                return Qt.tint(Theme.surface, Qt.alpha(noteDelegate.colorHex, alpha))
                            }
                            return ma.containsMouse ? Theme.surfaceAlt : "transparent"
                        }
                        border.width: noteDelegate.isCurrent ? Theme.borderWidth : 0
                        border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

                        Behavior on color { ColorAnimation { duration: 120 } }

                        Rectangle {
                            visible: Theme.isDarkMode && root.selectedNoteId === noteDelegate.noteId
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.leftMargin: Theme.borderWidth + 1
                            anchors.rightMargin: Theme.borderWidth + 1
                            anchors.topMargin: Theme.borderWidth
                            height: 1
                            color: "#F2EFEA"
                            opacity: 0.24
                        }

                        Rectangle {
                            visible: Theme.isDarkMode && root.selectedNoteId === noteDelegate.noteId
                            anchors.left: parent.left
                            anchors.top: parent.top
                            anchors.bottom: parent.bottom
                            anchors.leftMargin: Theme.borderWidth
                            anchors.topMargin: Theme.borderWidth + 1
                            anchors.bottomMargin: Theme.borderWidth + 1
                            width: 1
                            color: "#F2EFEA"
                            opacity: 0.14
                        }

                        ColumnLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            anchors.topMargin: 8
                            anchors.bottomMargin: 8
                            spacing: 2

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Text {
                                    Layout.fillWidth: true
                                    text: noteDelegate.noteName.length > 0 ? noteDelegate.noteName : "Untitled Note"
                                    elide: Text.ElideRight
                                    font.family: Theme.fontBody
                                    font.pixelSize: 14
                                    font.bold: true
                                    color: root.selectedNoteId === noteDelegate.noteId ? "#FFFFFF" : Theme.textPrimary
                                }

                                BIcon {
                                    visible: noteDelegate.isPinned
                                    name: "pin"
                                    size: 12
                                    color: root.selectedNoteId === noteDelegate.noteId ? "#FFFFFF" : Theme.warning
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: noteDelegate.updatedDate ? Qt.formatDateTime(noteDelegate.updatedDate, "MMM d · h:mm ap") : ""
                                elide: Text.ElideRight
                                font.family: Theme.fontBody
                                font.pixelSize: 11
                                color: root.selectedNoteId === noteDelegate.noteId ? "#E6FFFFFF" : Theme.textSecondary
                            }
                        }

                        MouseArea {
                            id: ma
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor

                            onClicked: root.selectAndLoadNote(
                                noteDelegate.noteId,
                                noteDelegate.noteName,
                                noteDelegate.noteContent
                            )
                        }
                    }
                }

                Text {
                    anchors.centerIn: parent
                    visible: noteList.count === 0
                    text: {
                        if (NoteManager.searchQuery.length > 0 || NoteManager.tagFilter.length > 0) return "No matching notes"
                        if (NoteManager.currentView === 1) return "No pinned notes"
                        if (NoteManager.currentView === 2) return "No notes in notebook"
                        return "No notes yet"
                    }
                    color: Theme.textSecondary
                    font.family: Theme.fontBody
                    font.pixelSize: 13
                }
            }
            }
        }

        // Right Note Editor Card
        BCard {
            Layout.fillHeight: true
            Layout.fillWidth: true

            // Clean Empty State when no note is selected
            Item {
                visible: root.selectedNoteId <= 0
                Layout.fillWidth: true
                Layout.fillHeight: true

                ColumnLayout {
                    anchors.centerIn: parent
                    spacing: 12

                    BIcon {
                        name: "notes"
                        size: 44
                        color: Theme.textSecondary
                        Layout.alignment: Qt.AlignHCenter
                    }

                    Text {
                        text: "No Note Selected"
                        color: Theme.textPrimary
                        font.family: Theme.fontHeading
                        font.pixelSize: 18
                        font.bold: true
                        Layout.alignment: Qt.AlignHCenter
                    }

                    Text {
                        text: "Pick a note from the sidebar or create a new one"
                        color: Theme.textSecondary
                        font.family: Theme.fontBody
                        font.pixelSize: 13
                        Layout.alignment: Qt.AlignHCenter
                    }

                    BButton {
                        text: "+ New Note"
                        Layout.alignment: Qt.AlignHCenter
                        Layout.topMargin: 4
                        onClicked: root.openNewNoteModal()
                    }
                }
            }

            // Active Note Editor
            ColumnLayout {
                visible: root.selectedNoteId > 0
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    z: 1

                    BIconButton {
                        iconName: "sidebar"
                        size: 40
                        iconSize: 17
                        Layout.alignment: Qt.AlignVCenter
                        isSelected: root.zenMode
                        buttonColor: root.zenMode ? Theme.accent : Theme.surfaceAlt
                        iconColor: root.zenMode ? "#FFFFFF" : Theme.textPrimary
                        tooltipText: root.zenMode ? "Show Sidebar (Ctrl+\\)" : "Zen Mode — Hide Sidebar (Ctrl+\\)"
                        onClicked: root.zenMode = !root.zenMode
                    }

                    BTextInput {
                        id: titleField
                        placeholderText: "Note Title..."
                        Layout.fillWidth: true
                        Layout.alignment: Qt.AlignVCenter
                        onTextEdited: NoteManager.changeNoteName(root.selectedNoteId, text)
                    }

                    BButton {
                        text: "Aa"
                        Layout.preferredWidth: 46
                        Layout.alignment: Qt.AlignVCenter
                        buttonColor: root.formatBarOpen ? Theme.accent : Theme.surfaceAlt
                        textColor: root.formatBarOpen ? "#FFFFFF" : Theme.textPrimary
                        isSelected: root.formatBarOpen
                        tooltipText: "Formatting Toolbar"
                        onClicked: root.formatBarOpen = !root.formatBarOpen
                    }

                    BIconButton {
                        iconName: "search"
                        size: 40
                        iconSize: 16
                        Layout.alignment: Qt.AlignVCenter
                        isSelected: root.findBarOpen
                        buttonColor: root.findBarOpen ? Theme.accent : Theme.surfaceAlt
                        iconColor: root.findBarOpen ? "#FFFFFF" : Theme.textPrimary
                        tooltipText: "Find in Note (Ctrl+F)"
                        onClicked: {
                            root.findBarOpen = !root.findBarOpen
                            if (root.findBarOpen) {
                                findInNoteInput.forceActiveFocus()
                                findInNoteInput.selectAll()
                            } else {
                                findInNoteInput.text = ""
                                editorHelper.clearFind()
                            }
                        }
                    }

                    Rectangle {
                        Layout.preferredWidth: 1
                        Layout.preferredHeight: 26
                        Layout.alignment: Qt.AlignVCenter
                        color: Theme.border
                        opacity: 0.2
                    }

                    BIconButton {
                        readonly property bool pinned: Boolean(root.selectedNoteDetails.isPinned)
                        iconName: "pin"
                        size: 40
                        iconSize: 17
                        Layout.alignment: Qt.AlignVCenter
                        buttonColor: pinned ? Theme.warning : Theme.surfaceAlt
                        iconColor: pinned ? "#FFFFFF" : Theme.textPrimary
                        tooltipText: pinned ? "Unpin Note" : "Pin Note"
                        onClicked: NoteManager.toggleNotePinned(root.selectedNoteId)
                    }

                    BIconButton {
                        iconName: "settings"
                        size: 40
                        iconSize: 17
                        Layout.alignment: Qt.AlignVCenter
                        buttonColor: Theme.surfaceAlt
                        iconColor: Theme.textPrimary
                        tooltipText: "Note Settings (Color, Notebook & Tags)"
                        onClicked: {
                            root.refreshSelectedDetails()
                            organizeModal.open()
                        }
                    }

                    BIconButton {
                        iconName: "attach"
                        size: 40
                        iconSize: 18
                        Layout.alignment: Qt.AlignVCenter
                        buttonColor: Theme.surfaceAlt
                        iconColor: Theme.textPrimary
                        tooltipText: "Attach File"
                        onClicked: fileDialog.open()
                    }

                    BIconButton {
                        iconName: "trash"
                        size: 40
                        iconSize: 18
                        Layout.alignment: Qt.AlignVCenter
                        buttonColor: "#C0392B"
                        hoverButtonColor: "#A93226"
                        iconColor: "#FFFFFF"
                        tooltipText: "Delete Note"
                        onClicked: {
                            if (NoteManager.deleteNote(root.selectedNoteId)) {
                                root.selectedNoteId = -1
                                root.selectedNoteDetails = ({})
                                root.zenMode = false
                                root.findBarOpen = false
                                findInNoteInput.text = ""
                                editorHelper.clearFind()
                                titleField.text = ""
                                editorHelper.loading = true
                                noteEditor.text = ""
                                editorHelper.loading = false
                            }
                        }
                    }
                }

                // Collapsible Formatting Bar
                Flow {
                    visible: root.formatBarOpen
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: [1, 2, 3, 4, 5]

                        TactileChip {
                            required property int modelData
                            label: "H" + modelData
                            tooltipText: "Heading " + modelData
                            active: editorHelper.headingLevel === modelData
                            onClicked: editorHelper.setHeadingLevel(editorHelper.headingLevel === modelData ? 0 : modelData)
                        }
                    }
                    TactileChip {
                        label: "B"
                        tooltipText: "Bold (Ctrl+B)"
                        active: editorHelper.bold
                        onClicked: editorHelper.toggleBold()
                    }
                    TactileChip {
                        label: "I"
                        tooltipText: "Italic (Ctrl+I)"
                        active: editorHelper.italic
                        onClicked: editorHelper.toggleItalic()
                    }
                    TactileChip {
                        label: "U"
                        tooltipText: "Underline (Ctrl+U)"
                        active: editorHelper.underline
                        onClicked: editorHelper.toggleUnderline()
                    }
                    TactileChip {
                        label: "S"
                        tooltipText: "Strikethrough"
                        active: editorHelper.strikeout
                        onClicked: editorHelper.toggleStrikeout()
                    }
                    TactileChip {
                        label: "• List"
                        tooltipText: "Bullet List"
                        active: editorHelper.listStyle === 1
                        onClicked: editorHelper.toggleList(1)
                    }
                    TactileChip {
                        label: "1. List"
                        tooltipText: "Numbered List"
                        active: editorHelper.listStyle === 2
                        onClicked: editorHelper.toggleList(2)
                    }
                    TactileChip {
                        label: "</>"
                        tooltipText: "Inline Code"
                        active: editorHelper.inlineCode
                        activeColor: Theme.slate
                        onClicked: editorHelper.toggleInlineCode(Theme.isDarkMode ? "#2E323A" : "#E6DFD1")
                    }
                    TactileChip {
                        label: "Highlight"
                        tooltipText: "Highlight Text"
                        active: editorHelper.highlighted
                        activeColor: Theme.warning
                        onClicked: editorHelper.toggleHighlight(
                            Theme.isDarkMode
                            ? Qt.rgba(0.87, 0.59, 0.23, 0.35)
                            : Qt.rgba(0.95, 0.84, 0.42, 0.55)
                        )
                    }
                }

                // Collapsible Find-in-Note Bar (Ctrl+F)
                RowLayout {
                    visible: root.findBarOpen
                    Layout.fillWidth: true
                    spacing: 8

                    BTextInput {
                        id: findInNoteInput
                        placeholderText: "Find in note..."
                        Layout.fillWidth: true
                        implicitHeight: 34 + Theme.shadowOffset
                        onTextEdited: editorHelper.setFindQuery(text)
                        onAccepted: editorHelper.findNext()
                        Keys.onEscapePressed: {
                            root.findBarOpen = false
                            findInNoteInput.text = ""
                            editorHelper.clearFind()
                            noteEditor.forceActiveFocus()
                        }
                    }

                    Text {
                        visible: editorHelper.findQuery.length > 0
                        text: editorHelper.findMatchCount > 0
                              ? (editorHelper.findCurrentIndex + " / " + editorHelper.findMatchCount)
                              : "0 matches"
                        font.family: Theme.fontMono
                        font.pixelSize: 12
                        font.bold: true
                        color: editorHelper.findMatchCount > 0 ? Theme.textPrimary : Theme.dangerText
                    }

                    BIconButton {
                        iconName: "chevron-left"
                        size: 32
                        iconSize: 13
                        buttonColor: Theme.surfaceAlt
                        iconColor: Theme.textPrimary
                        tooltipText: "Previous Match"
                        onClicked: editorHelper.findPrevious()
                    }

                    BIconButton {
                        iconName: "chevron-right"
                        size: 32
                        iconSize: 13
                        buttonColor: Theme.surfaceAlt
                        iconColor: Theme.textPrimary
                        tooltipText: "Next Match"
                        onClicked: editorHelper.findNext()
                    }

                    BIconButton {
                        iconName: "x"
                        size: 32
                        iconSize: 12
                        buttonColor: Theme.surfaceAlt
                        iconColor: Theme.textPrimary
                        tooltipText: "Close Find (Esc)"
                        onClicked: {
                            root.findBarOpen = false
                            findInNoteInput.text = ""
                            editorHelper.clearFind()
                            noteEditor.forceActiveFocus()
                        }
                    }
                }

                // Non-clickable info badges for assigned notebook & tags (only shown when present)
                Flow {
                    readonly property var nbInfo: root.findNotebookInfo(root.selectedNoteDetails.notebookId || 0)
                    readonly property var assignedTags: root.selectedNoteDetails.tags || []
                    visible: nbInfo !== null || assignedTags.length > 0
                    Layout.fillWidth: true
                    spacing: 6

                    NoteInfoBadge {
                        visible: parent.nbInfo !== null
                        label: parent.nbInfo ? parent.nbInfo.name : ""
                        badgeColor: parent.nbInfo ? parent.nbInfo.colorHex : Theme.slate
                    }

                    Repeater {
                        model: parent.assignedTags
                        delegate: NoteInfoBadge {
                            required property string modelData
                            label: "#" + modelData
                            badgeColor: NoteManager.tagColorHex(modelData)
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.border
                    opacity: 0.18
                }

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    ScrollView {
                        id: editorScroll
                        anchors.fill: parent
                        clip: true

                        ScrollBar.vertical: BScrollBar {}

                        TextArea {
                            id: noteEditor
                            wrapMode: TextArea.Wrap
                            cursorVisible: activeFocus
                            onTextEdited: {
                                if (root.selectedNoteId > 0) {
                                    NoteManager.updateNote(root.selectedNoteId, text)
                                    editorHelper.refreshStats()
                                }
                            }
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

                    DropArea {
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

                    Rectangle {
                        anchors.fill: parent
                        radius: Theme.radius
                        color: Qt.alpha(Theme.accent, 0.08)
                        border.color: Theme.accent
                        border.width: 2
                        visible: dropArea.containsDrag
                    }
                }

                // Subtle grouped word/char/reading-time stats badge
                RowLayout {
                    Layout.fillWidth: true

                    Rectangle {
                        implicitWidth: statsText.implicitWidth + 14
                        implicitHeight: 22
                        radius: 4
                        color: Qt.alpha(Theme.surfaceAlt, Theme.isDarkMode ? 0.55 : 0.65)
                        border.width: 1
                        border.color: Qt.alpha(Theme.border, 0.16)

                        Text {
                            id: statsText
                            anchors.centerIn: parent
                            text: {
                                const w = editorHelper.wordCount
                                const c = editorHelper.characterCount
                                const wLabel = w + (w === 1 ? " word" : " words")
                                const cLabel = c + (c === 1 ? " char" : " chars")
                                if (w === 0) return wLabel + "  ·  " + cLabel
                                return wLabel + "  ·  " + cLabel + "  ·  " + editorHelper.readingMinutes + " min read"
                            }
                            font.family: Theme.fontMono
                            font.pixelSize: 11
                            color: Theme.textSecondary
                            opacity: 0.78
                        }
                    }

                    Item { Layout.fillWidth: true }
                }
            }
        }
    }

    // ============================================================
    // Modal: New Note (Title & Optional Color)
    // ============================================================
    Popup {
        id: newNoteModal
        anchors.centerIn: parent
        width: Math.min(400, root.width - 48)
        modal: true
        topPadding: 20
        leftPadding: 20
        rightPadding: 20 + Theme.shadowOffset + 1
        bottomPadding: 20 + Theme.shadowOffset + 1
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        Overlay.modal: Rectangle {
            color: Qt.rgba(0, 0, 0, Theme.isDarkMode ? 0.55 : 0.35)
        }

        background: Item {
            Rectangle {
                x: Theme.shadowOffset + 1
                y: Theme.shadowOffset + 1
                width: Math.max(0, parent.width - Theme.shadowOffset - 1)
                height: Math.max(0, parent.height - Theme.shadowOffset - 1)
                radius: Theme.radius
                color: Theme.shadowInk
            }
            Rectangle {
                width: Math.max(0, parent.width - Theme.shadowOffset - 1)
                height: Math.max(0, parent.height - Theme.shadowOffset - 1)
                radius: Theme.radius
                color: Theme.surface
                border.width: Theme.borderWidth
                border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border
            }
        }

        contentItem: ColumnLayout {
            spacing: 14

            RowLayout {
                Layout.fillWidth: true

                Text {
                    Layout.fillWidth: true
                    text: "New Note"
                    font.family: Theme.fontHeading
                    font.pixelSize: 16
                    font.bold: true
                    color: Theme.textPrimary
                }

                BIconButton {
                    iconName: "x"
                    size: 28
                    iconSize: 12
                    buttonColor: Theme.surfaceAlt
                    iconColor: Theme.textPrimary
                    onClicked: newNoteModal.close()
                }
            }

            BTextInput {
                id: newNoteTitleInput
                placeholderText: "Note title (optional)..."
                Layout.fillWidth: true
                onAccepted: createNoteSubmitBtn.clicked()
            }

            BExpandableList {
                label: "Color"
                model: root.noteColorOptions
                selectedIndex: root.noteColorIndexForHex(root.newNoteColorHex)
                onItemSelected: function(idx, item) {
                    root.newNoteColorHex = (item && item.hex !== undefined) ? item.hex : ""
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Item { Layout.fillWidth: true }

                BButton {
                    text: "Cancel"
                    buttonColor: Theme.surfaceAlt
                    textColor: Theme.textPrimary
                    onClicked: newNoteModal.close()
                }

                BButton {
                    id: createNoteSubmitBtn
                    text: "Create"
                    buttonColor: root.newNoteColorHex.length > 0 ? root.newNoteColorHex : Theme.accent
                    textColor: "#FFFFFF"
                    onClicked: {
                        const newId = NoteManager.createNoteAndReturnId(newNoteTitleInput.text, root.newNoteColorHex)
                        newNoteModal.close()
                        if (newId > 0) {
                            root.openNoteById(newId)
                            noteEditor.forceActiveFocus()
                        }
                    }
                }
            }
        }
    }

    // ============================================================
    // Modal: Create / Edit Notebook
    // ============================================================
    Popup {
        id: notebookModal
        anchors.centerIn: parent
        width: Math.min(400, root.width - 48)
        modal: true
        topPadding: 20
        leftPadding: 20
        rightPadding: 20 + Theme.shadowOffset + 1
        bottomPadding: 20 + Theme.shadowOffset + 1
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        Overlay.modal: Rectangle {
            color: Qt.rgba(0, 0, 0, Theme.isDarkMode ? 0.55 : 0.35)
        }

        background: Item {
            Rectangle {
                x: Theme.shadowOffset + 1
                y: Theme.shadowOffset + 1
                width: Math.max(0, parent.width - Theme.shadowOffset - 1)
                height: Math.max(0, parent.height - Theme.shadowOffset - 1)
                radius: Theme.radius
                color: Theme.shadowInk
            }
            Rectangle {
                width: Math.max(0, parent.width - Theme.shadowOffset - 1)
                height: Math.max(0, parent.height - Theme.shadowOffset - 1)
                radius: Theme.radius
                color: Theme.surface
                border.width: Theme.borderWidth
                border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border
            }
        }

        contentItem: ColumnLayout {
            spacing: 14

            RowLayout {
                Layout.fillWidth: true

                Text {
                    Layout.fillWidth: true
                    text: root.editingNotebookId > 0 ? "Edit Notebook" : "New Notebook"
                    font.family: Theme.fontHeading
                    font.pixelSize: 16
                    font.bold: true
                    color: Theme.textPrimary
                }

                BIconButton {
                    iconName: "x"
                    size: 28
                    iconSize: 12
                    buttonColor: Theme.surfaceAlt
                    iconColor: Theme.textPrimary
                    onClicked: notebookModal.close()
                }
            }

            BTextInput {
                id: notebookNameInput
                placeholderText: "Notebook name..."
                Layout.fillWidth: true
                onAccepted: saveNotebookBtn.clicked()
            }

            BExpandableList {
                label: "Color"
                model: root.paletteColorOptions
                selectedIndex: root.paletteIndexForHex(root.notebookModalColor)
                onItemSelected: function(idx, item) {
                    if (item && item.hex) root.notebookModalColor = item.hex
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                BButton {
                    visible: root.editingNotebookId > 0
                    text: "Delete"
                    buttonColor: Theme.danger
                    textColor: "#FFFFFF"
                    onClicked: {
                        NoteManager.deleteNotebook(root.editingNotebookId)
                        notebookModal.close()
                    }
                }

                Item { Layout.fillWidth: true }

                BButton {
                    text: "Cancel"
                    buttonColor: Theme.surfaceAlt
                    textColor: Theme.textPrimary
                    onClicked: notebookModal.close()
                }

                BButton {
                    id: saveNotebookBtn
                    text: root.editingNotebookId > 0 ? "Save" : "Create"
                    buttonColor: Theme.accent
                    textColor: "#FFFFFF"
                    onClicked: {
                        const trimmed = notebookNameInput.text.trim()
                        if (trimmed.length === 0) return
                        if (root.editingNotebookId > 0) {
                            NoteManager.updateNotebook(root.editingNotebookId, trimmed, root.notebookModalColor)
                        } else {
                            NoteManager.createNotebook(trimmed, root.notebookModalColor)
                        }
                        notebookModal.close()
                    }
                }
            }
        }
    }

    // ============================================================
    // Modal: Organize Note (Notebook & Tags)
    // ============================================================
    Popup {
        id: organizeModal
        anchors.centerIn: parent
        width: Math.min(440, root.width - 48)
        modal: true
        topPadding: 20
        leftPadding: 20
        rightPadding: 20 + Theme.shadowOffset + 1
        bottomPadding: 20 + Theme.shadowOffset + 1
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        Overlay.modal: Rectangle {
            color: Qt.rgba(0, 0, 0, Theme.isDarkMode ? 0.55 : 0.35)
        }

        background: Item {
            Rectangle {
                x: Theme.shadowOffset + 1
                y: Theme.shadowOffset + 1
                width: Math.max(0, parent.width - Theme.shadowOffset - 1)
                height: Math.max(0, parent.height - Theme.shadowOffset - 1)
                radius: Theme.radius
                color: Theme.shadowInk
            }
            Rectangle {
                width: Math.max(0, parent.width - Theme.shadowOffset - 1)
                height: Math.max(0, parent.height - Theme.shadowOffset - 1)
                radius: Theme.radius
                color: Theme.surface
                border.width: Theme.borderWidth
                border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border
            }
        }

        contentItem: ColumnLayout {
            spacing: 14

            RowLayout {
                Layout.fillWidth: true

                Text {
                    Layout.fillWidth: true
                    text: "Note Settings"
                    font.family: Theme.fontHeading
                    font.pixelSize: 16
                    font.bold: true
                    color: Theme.textPrimary
                }

                BIconButton {
                    iconName: "x"
                    size: 28
                    iconSize: 12
                    buttonColor: Theme.surfaceAlt
                    iconColor: Theme.textPrimary
                    onClicked: organizeModal.close()
                }
            }

            // Per-note card color picker
            BExpandableList {
                label: "Color"
                model: root.noteColorOptions
                selectedIndex: root.noteColorIndexForHex(root.selectedNoteDetails.colorHex || "")
                onItemSelected: function(idx, item) {
                    const hex = (item && item.hex !== undefined) ? item.hex : ""
                    NoteManager.setNoteColor(root.selectedNoteId, hex)
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.border
                opacity: 0.16
            }

            // Notebook assignment
            Text {
                text: "NOTEBOOK"
                font.family: Theme.fontHeading
                font.pixelSize: 11
                font.bold: true
                font.letterSpacing: 0.8
                color: Theme.textSecondary
            }

            Flow {
                Layout.fillWidth: true
                spacing: 6

                TactileChip {
                    label: "None"
                    active: (root.selectedNoteDetails.notebookId || 0) === 0
                    activeColor: Theme.slate
                    onClicked: NoteManager.setNoteNotebook(root.selectedNoteId, 0)
                }

                Repeater {
                    model: NoteManager.notebookListModel
                    delegate: TactileChip {
                        required property int notebookId
                        required property string name
                        required property string colorHex
                        label: name
                        dotColor: colorHex
                        active: (root.selectedNoteDetails.notebookId || 0) === notebookId
                        activeColor: colorHex
                        onClicked: NoteManager.setNoteNotebook(root.selectedNoteId, notebookId)
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: Theme.border
                opacity: 0.16
            }

            // Tags assignment
            Text {
                text: "TAGS"
                font.family: Theme.fontHeading
                font.pixelSize: 11
                font.bold: true
                font.letterSpacing: 0.8
                color: Theme.textSecondary
            }

            Flow {
                visible: NoteManager.availableTags.length > 0
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: NoteManager.availableTags
                    delegate: TactileChip {
                        required property string modelData
                        label: modelData
                        active: root.noteHasTag(modelData)
                        activeColor: NoteManager.tagColorHex(modelData)
                        onClicked: {
                            if (active) NoteManager.removeTagFromNote(root.selectedNoteId, modelData)
                            else NoteManager.addTagToNote(root.selectedNoteId, modelData)
                        }
                    }
                }
            }

            // Add new tag row
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                BTextInput {
                    id: newTagInput
                    placeholderText: "New tag name..."
                    Layout.fillWidth: true
                    implicitHeight: 38 + Theme.shadowOffset
                    onAccepted: addTagBtn.clicked()
                }

                BButton {
                    id: addTagBtn
                    text: "+ Add"
                    implicitHeight: 38 + 3
                    buttonColor: root.newTagColorHex
                    textColor: "#FFFFFF"
                    onClicked: {
                        const t = newTagInput.text.trim()
                        if (t.length === 0) return
                        NoteManager.addCustomTag(t, root.newTagColorHex)
                        NoteManager.addTagToNote(root.selectedNoteId, t)
                        newTagInput.text = ""
                    }
                }
            }

            BExpandableList {
                label: "Tag Color"
                model: root.paletteColorOptions
                selectedIndex: root.paletteIndexForHex(root.newTagColorHex)
                onItemSelected: function(idx, item) {
                    if (item && item.hex) root.newTagColorHex = item.hex
                }
            }

            // Manage / delete existing tags
            ColumnLayout {
                visible: NoteManager.availableTags.length > 0
                Layout.fillWidth: true
                spacing: 6

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.border
                    opacity: 0.14
                }

                Text {
                    text: "MANAGE TAGS"
                    font.family: Theme.fontHeading
                    font.pixelSize: 10
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: Theme.textSecondary
                }

                ListView {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(120, contentHeight)
                    clip: true
                    spacing: 4
                    model: NoteManager.availableTags
                    ScrollBar.vertical: BScrollBar {}

                    delegate: Rectangle {
                        id: tagManageRow
                        required property string modelData
                        width: ListView.view.width
                        height: 32
                        radius: Theme.radius
                        color: Theme.surfaceAlt
                        border.width: 1
                        border.color: Theme.border

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 6
                            spacing: 8

                            Rectangle {
                                Layout.preferredWidth: 10
                                Layout.preferredHeight: 10
                                radius: 3
                                color: NoteManager.tagColorHex(tagManageRow.modelData)
                                border.width: 1
                                border.color: Theme.border
                            }

                            Text {
                                Layout.fillWidth: true
                                text: tagManageRow.modelData
                                elide: Text.ElideRight
                                font.family: Theme.fontBody
                                font.pixelSize: 12
                                font.bold: true
                                color: Theme.textPrimary
                            }

                            Rectangle {
                                Layout.preferredWidth: 22
                                Layout.preferredHeight: 22
                                radius: 4
                                color: delTagHover.hovered ? Theme.danger : "transparent"

                                BIcon {
                                    anchors.centerIn: parent
                                    name: "x"
                                    size: 10
                                    color: delTagHover.hovered ? "#FFFFFF" : Theme.textSecondary
                                }

                                HoverHandler {
                                    id: delTagHover
                                    cursorShape: Qt.PointingHandCursor
                                }

                                TapHandler {
                                    onTapped: {
                                        NoteManager.removeTagFromNote(root.selectedNoteId, tagManageRow.modelData)
                                        NoteManager.removeCustomTag(tagManageRow.modelData)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
