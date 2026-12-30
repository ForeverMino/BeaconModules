pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import BeaconModules

// Global Ctrl+K Paper & Ink Command Palette & Quick Switcher
Popup {
    id: switcher

    signal openNote(int noteId)
    signal openNotebook(int notebookId)
    signal openTask(int taskId)
    signal openProject(int projectId)
    signal openSmartView(string tabId)
    signal openTaskView(int viewMode)
    signal openAnalytics()
    signal createNewNote()
    signal createNewTask()
    signal toggleTheme()

    property int activeFilterIndex: 0 // 0=All, 1=Notes, 2=Tasks, 3=Folders, 4=Actions
    property var results: []
    property int selectedIndex: 0
    property bool keyboardNavActive: false
    readonly property var filterTabs: [
        { label: "All", icon: "" },
        { label: "Notes", icon: "notes" },
        { label: "Tasks", icon: "check" },
        { label: "Folders", icon: "folder" },
        { label: "Actions", icon: "zap" }
    ]

    width: Math.min(620, Math.max(380, (parent ? parent.width : 800) - 48))
    x: Math.round(((parent ? parent.width : width) - width) * 0.5)
    y: Math.max(28, Math.round((parent ? parent.height : 700) * 0.11))
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    topPadding: 16
    leftPadding: 16
    rightPadding: 16 + Theme.shadowOffset + 2
    bottomPadding: 14 + Theme.shadowOffset + 2

    Overlay.modal: Rectangle {
        color: Qt.rgba(0, 0, 0, Theme.isDarkMode ? 0.58 : 0.36)
    }

    enter: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 165; easing.type: Easing.OutCubic }
            NumberAnimation { property: "scale"; from: 0.96; to: 1.0; duration: 180; easing.type: Easing.OutCubic }
        }
    }

    exit: Transition {
        ParallelAnimation {
            NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 130; easing.type: Easing.OutCubic }
            NumberAnimation { property: "scale"; from: 1.0; to: 0.97; duration: 130; easing.type: Easing.OutCubic }
        }
    }

    function openSwitcher() {
        switcher.activeFilterIndex = 0
        switcher.keyboardNavActive = true
        queryField.text = ""
        switcher.refreshResults()
        switcher.open()
        Qt.callLater(() => {
            if (switcher && switcher.visible) {
                queryField.forceActiveFocus()
                queryField.selectAll()
            }
        })
    }

    function toggleSwitcher() {
        if (switcher.visible || switcher.opened) switcher.close()
        else switcher.openSwitcher()
    }

    function scoreAction(q, title, keywords) {
        if (q.length === 0) return 38
        const t = title.toLowerCase()
        if (t === q) return 118
        if (t.startsWith(q)) return 98
        if (t.indexOf(q) >= 0) return 76
        if (keywords.toLowerCase().indexOf(q) >= 0) return 52
        return 0
    }

    function buildCommandItems(rawQuery) {
        const q = rawQuery.trim().toLowerCase()
        const defs = [
            { actionId: "new-note", title: "New Note", subtitle: "Create a new note in Notes", iconName: "plus", badge: "ACTION", keywords: "create write add note" },
            { actionId: "new-task", title: "New Task", subtitle: "Create a new task in Tasks", iconName: "plus", badge: "ACTION", keywords: "create add todo task" },
            { actionId: "view-today", title: "Go to Today", subtitle: "Open Today's scheduled tasks", iconName: "calendar", badge: "VIEW", keywords: "tasks today schedule" },
            { actionId: "view-inbox", title: "Go to Inbox", subtitle: "Open unscheduled Inbox tasks", iconName: "inbox", badge: "VIEW", keywords: "tasks inbox capture" },
            { actionId: "view-upcoming", title: "Go to Upcoming", subtitle: "Open upcoming tasks", iconName: "clock", badge: "VIEW", keywords: "tasks upcoming future" },
            { actionId: "view-analytics", title: "Focus Analytics", subtitle: "Pomodoro hours & task breakdown graphs", iconName: "chart", badge: "VIEW", keywords: "analytics stats graphs pomodoro focus" },
            { actionId: "toggle-theme", title: Theme.isDarkMode ? "Switch to Light Mode" : "Switch to Dark Mode", subtitle: "Toggle Paper & Ink appearance", iconName: Theme.isDarkMode ? "sun" : "moon", badge: "ACTION", keywords: "theme dark light appearance mode" }
        ]
        const out = []
        for (let i = 0; i < defs.length; ++i) {
            const d = defs[i]
            const s = switcher.scoreAction(q, d.title, d.keywords)
            if (s > 0) {
                out.push({
                    kind: "action",
                    actionId: d.actionId,
                    id: 0,
                    tabId: "",
                    title: d.title,
                    subtitle: d.subtitle,
                    badge: d.badge,
                    iconName: d.iconName,
                    colorHex: "",
                    isCompleted: false,
                    isOverdue: false,
                    priority: 1,
                    score: s
                })
            }
        }
        return out
    }

    function refreshResults() {
        const raw = queryField.text || ""
        const trimmed = raw.trim()
        const filterIdx = switcher.activeFilterIndex
        const combined = []

        const noteKindFilter = (filterIdx === 1) ? 1 : ((filterIdx === 3) ? 2 : 0)
        const taskKindFilter = (filterIdx === 2) ? 1 : ((filterIdx === 3) ? 2 : 0)

        const noteHits = (filterIdx === 0 || filterIdx === 1 || filterIdx === 3)
                         ? (NoteManager.searchForQuickSwitcher(raw, 20, noteKindFilter) || [])
                         : []
        const taskHits = (filterIdx === 0 || filterIdx === 2 || filterIdx === 3)
                         ? (TaskManager.searchForQuickSwitcher(raw, 20, taskKindFilter) || [])
                         : []
        const cmdHits = (filterIdx === 0 || filterIdx === 4)
                        ? switcher.buildCommandItems(raw)
                        : []

        if (filterIdx === 0 && trimmed.length === 0) {
            const notesOnly = noteHits.filter(h => h.kind === "note").slice(0, 4)
            const tasksOnly = taskHits.filter(h => h.kind === "task").slice(0, 5)
            const folders = noteHits.filter(h => h.kind === "notebook").slice(0, 2)
                            .concat(taskHits.filter(h => h.kind === "project" || h.kind === "smartview").slice(0, 2))
            const actions = cmdHits.slice(0, 3)

            for (let i = 0; i < notesOnly.length; ++i) combined.push(notesOnly[i])
            for (let i = 0; i < tasksOnly.length; ++i) combined.push(tasksOnly[i])
            for (let i = 0; i < folders.length; ++i) combined.push(folders[i])
            for (let i = 0; i < actions.length; ++i) combined.push(actions[i])
        } else {
            for (let i = 0; i < noteHits.length; ++i) {
                const h = noteHits[i]
                if (filterIdx === 1 && h.kind !== "note") continue
                if (filterIdx === 3 && h.kind !== "notebook") continue
                combined.push(h)
            }
            for (let i = 0; i < taskHits.length; ++i) {
                const h = taskHits[i]
                if (filterIdx === 2 && h.kind !== "task") continue
                if (filterIdx === 3 && h.kind !== "project" && h.kind !== "smartview") continue
                combined.push(h)
            }
            for (let i = 0; i < cmdHits.length; ++i) {
                combined.push(cmdHits[i])
            }
            combined.sort((a, b) => Number(b.score || 0) - Number(a.score || 0))
        }

        const capped = combined.slice(0, 20)
        switcher.keyboardNavActive = true
        switcher.results = capped
        switcher.selectedIndex = capped.length > 0 ? 0 : -1
        if (resultsList.count > 0) {
            resultsList.positionViewAtBeginning()
        }
    }

    function moveSelection(delta) {
        const n = switcher.results.length
        if (n <= 0) return
        switcher.keyboardNavActive = true
        switcher.selectedIndex = (switcher.selectedIndex + delta + n) % n
        resultsList.positionViewAtIndex(switcher.selectedIndex, ListView.Contain)
    }

    function activateItem(idx) {
        if (idx < 0 || idx >= switcher.results.length) return
        const item = switcher.results[idx]
        switcher.close()

        if (item.kind === "note") {
            switcher.openNote(Number(item.id || 0))
        } else if (item.kind === "notebook") {
            switcher.openNotebook(Number(item.id || 0))
        } else if (item.kind === "task") {
            switcher.openTask(Number(item.id || 0))
        } else if (item.kind === "project") {
            switcher.openProject(Number(item.id || 0))
        } else if (item.kind === "smartview") {
            switcher.openSmartView(String(item.tabId || ""))
        } else if (item.kind === "action") {
            const aid = String(item.actionId || "")
            if (aid === "new-note") switcher.createNewNote()
            else if (aid === "new-task") switcher.createNewTask()
            else if (aid === "view-today") switcher.openTaskView(1)
            else if (aid === "view-inbox") switcher.openTaskView(0)
            else if (aid === "view-upcoming") switcher.openTaskView(2)
            else if (aid === "view-analytics") switcher.openAnalytics()
            else if (aid === "toggle-theme") switcher.toggleTheme()
        }
    }

    function badgeColorForItem(item) {
        if (!item) return Theme.slate
        if (item.kind === "note") return Theme.accent
        if (item.kind === "notebook") return String(item.colorHex || "").length > 0 ? String(item.colorHex) : Theme.accent
        if (item.kind === "project") return String(item.colorHex || "").length > 0 ? String(item.colorHex) : Theme.info
        if (item.kind === "smartview") return String(item.colorHex || "").length > 0 ? String(item.colorHex) : Theme.plum
        if (item.kind === "task") return Boolean(item.isCompleted) ? Theme.success : Theme.info
        return Theme.slate
    }

    // One seamless Paper & Ink 3D card panel
    background: Item {
        Rectangle {
            x: Theme.shadowOffset + 2
            y: Theme.shadowOffset + 2
            width: Math.max(0, parent.width - Theme.shadowOffset - 2)
            height: Math.max(0, parent.height - Theme.shadowOffset - 2)
            radius: Theme.radius
            color: Theme.shadowInk
        }

        Rectangle {
            width: Math.max(0, parent.width - Theme.shadowOffset - 2)
            height: Math.max(0, parent.height - Theme.shadowOffset - 2)
            radius: Theme.radius
            color: Theme.surface
            border.width: Theme.borderWidth
            border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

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
        }
    }

    contentItem: ColumnLayout {
        spacing: 12

        // Crisp 3D Search Input Well (seamlessly inside the single panel)
        Item {
            Layout.fillWidth: true
            implicitHeight: 42 + 2

            Rectangle {
                x: 2
                y: 2
                width: Math.max(0, parent.width - 2)
                height: Math.max(0, parent.height - 2)
                radius: Theme.radius
                color: Theme.shadowInk
            }

            Rectangle {
                width: Math.max(0, parent.width - 2)
                height: Math.max(0, parent.height - 2)
                radius: Theme.radius
                color: Theme.isDarkMode ? Theme.surfaceAlt : Theme.background
                border.width: Theme.borderWidth
                border.color: queryField.activeFocus ? Theme.accent : (Theme.isDarkMode ? "#0A0B0D" : Theme.border)

                Behavior on border.color { ColorAnimation { duration: 150; easing.type: Easing.OutCubic } }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 8
                    spacing: 10

                    BIcon {
                        name: "search"
                        size: 16
                        color: Theme.accent
                        Layout.alignment: Qt.AlignVCenter
                    }

                    TextField {
                        id: queryField
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        padding: 0
                        leftPadding: 0
                        rightPadding: 0
                        topPadding: 0
                        bottomPadding: 0
                        verticalAlignment: TextInput.AlignVCenter
                        placeholderText: ""
                        color: Theme.textPrimary
                        selectionColor: Theme.accent
                        selectedTextColor: "#FFFFFF"
                        font.family: Theme.fontBody
                        font.pixelSize: 14
                        background: null
                        selectByMouse: true
                        cursorDelegate: Component { Item { width: 0; height: 0; visible: false } }

                        Text {
                            anchors.fill: parent
                            verticalAlignment: Text.AlignVCenter
                            text: "Jump to any note, task, folder, or action..."
                            font: queryField.font
                            color: Theme.textSecondary
                            elide: Text.ElideRight
                            opacity: (queryField.text.length === 0 && !queryField.inputMethodComposing) ? 0.65 : 0.0
                            visible: opacity > 0.01
                            enabled: false
                            Behavior on opacity { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                        }

                        BSmoothCaret {
                            target: queryField
                        }

                        onTextChanged: switcher.refreshResults()
                        Keys.onDownPressed: function(event) {
                            switcher.moveSelection(1)
                            event.accepted = true
                        }
                        Keys.onUpPressed: function(event) {
                            switcher.moveSelection(-1)
                            event.accepted = true
                        }
                        Keys.onReturnPressed: function(event) {
                            switcher.activateItem(switcher.selectedIndex)
                            event.accepted = true
                        }
                        Keys.onEnterPressed: function(event) {
                            switcher.activateItem(switcher.selectedIndex)
                            event.accepted = true
                        }
                        Keys.onTabPressed: function(event) {
                            switcher.activeFilterIndex = (switcher.activeFilterIndex + 1) % switcher.filterTabs.length
                            switcher.refreshResults()
                            event.accepted = true
                        }
                        Keys.onBacktabPressed: function(event) {
                            switcher.activeFilterIndex = (switcher.activeFilterIndex - 1 + switcher.filterTabs.length) % switcher.filterTabs.length
                            switcher.refreshResults()
                            event.accepted = true
                        }
                        Keys.onEscapePressed: function(event) {
                            switcher.close()
                            event.accepted = true
                        }
                    }

                    BIconButton {
                        visible: queryField.text.length > 0
                        iconName: "x"
                        size: 24
                        iconSize: 10
                        Layout.alignment: Qt.AlignVCenter
                        buttonColor: Theme.surfaceAlt
                        iconColor: Theme.textSecondary
                        tooltipText: "Clear"
                        onClicked: {
                            queryField.text = ""
                            queryField.forceActiveFocus()
                        }
                    }

                    // Crisp 3D ESC keycap
                    Item {
                        Layout.alignment: Qt.AlignVCenter
                        implicitWidth: escText.implicitWidth + 12 + 1
                        implicitHeight: 22 + 2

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
                            color: escMa.containsMouse ? Theme.surface : Theme.surfaceAlt
                            border.width: 1.5
                            border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

                            transform: Translate {
                                x: escMa.pressed ? 1 : 0
                                y: escMa.pressed ? 2 : 0
                                Behavior on x { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }
                                Behavior on y { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }
                            }

                            Text {
                                id: escText
                                anchors.centerIn: parent
                                text: "ESC"
                                font.family: Theme.fontMono
                                font.pixelSize: 10
                                font.bold: true
                                color: Theme.textPrimary
                            }
                        }

                        MouseArea {
                            id: escMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: switcher.close()
                        }
                    }
                }
            }
        }

        // Tactile 3D Paper & Ink Category Filter Chips
        RowLayout {
            Layout.fillWidth: true
            spacing: 7

            Repeater {
                model: switcher.filterTabs

                delegate: Item {
                    id: filterChip
                    required property var modelData
                    required property int index
                    readonly property bool isSelected: switcher.activeFilterIndex === index
                    readonly property int depth: 2

                    implicitWidth: Math.ceil(chipInnerRow.implicitWidth) + 18 + depth
                    implicitHeight: 28 + depth

                    Rectangle {
                        x: filterChip.depth
                        y: filterChip.depth
                        width: parent.width - filterChip.depth
                        height: parent.height - filterChip.depth
                        radius: Math.max(4, Theme.radius - 1)
                        color: Theme.shadowInk
                    }

                    Rectangle {
                        width: parent.width - filterChip.depth
                        height: parent.height - filterChip.depth
                        radius: Math.max(4, Theme.radius - 1)
                        color: filterChip.isSelected
                               ? Theme.accent
                               : (chipMa.containsMouse ? Theme.surfaceAlt : Theme.surface)
                        border.width: 1.5
                        border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

                        Behavior on color { ColorAnimation { duration: 150; easing.type: Easing.OutCubic } }

                        transform: Translate {
                            x: (chipMa.pressed || filterChip.isSelected) ? filterChip.depth : (chipMa.containsMouse ? -1 : 0)
                            y: (chipMa.pressed || filterChip.isSelected) ? filterChip.depth : (chipMa.containsMouse ? -1 : 0)
                            Behavior on x { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
                            Behavior on y { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
                        }

                        RowLayout {
                            id: chipInnerRow
                            x: Math.round((parent.width - width) * 0.5)
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 5

                            BIcon {
                                visible: String(filterChip.modelData.icon || "").length > 0
                                name: String(filterChip.modelData.icon || "")
                                size: 14
                                color: filterChip.isSelected ? "#FFFFFF" : Theme.textSecondary
                                Layout.alignment: Qt.AlignVCenter
                            }

                            Text {
                                text: String(filterChip.modelData.label || "")
                                font.family: Theme.fontHeading
                                font.pixelSize: 11
                                font.bold: true
                                color: filterChip.isSelected ? "#FFFFFF" : Theme.textPrimary
                                Layout.alignment: Qt.AlignVCenter
                            }
                        }
                    }

                    MouseArea {
                        id: chipMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            switcher.activeFilterIndex = filterChip.index
                            switcher.refreshResults()
                            queryField.forceActiveFocus()
                        }
                    }
                }
            }

            Item { Layout.fillWidth: true }
        }

        // Whisper-subtle hairline (keeps everything one unified seamless panel)
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.border
            opacity: 0.14
        }

        // Results List with Independent Per-Item Highlight, Hover & Click Animations
        Item {
            readonly property real maxListHeight: Math.min(354, Math.max(120, (switcher.parent ? switcher.parent.height : 700) - switcher.y - 170))
            Layout.fillWidth: true
            Layout.preferredHeight: switcher.results.length > 0
                                    ? Math.min(maxListHeight, switcher.results.length * 56 - 4 + 6)
                                    : 88

            Behavior on Layout.preferredHeight {
                NumberAnimation { duration: 165; easing.type: Easing.OutCubic }
            }

            Text {
                visible: switcher.results.length === 0
                anchors.centerIn: parent
                text: queryField.text.trim().length > 0
                      ? ("No matches for \"" + queryField.text.trim() + "\"")
                      : "Start typing to search notes, tasks, or actions..."
                font.family: Theme.fontBody
                font.pixelSize: 13
                color: Theme.textSecondary
            }

            ListView {
                id: resultsList
                visible: switcher.results.length > 0
                anchors.fill: parent
                clip: true
                spacing: 4
                topMargin: 3
                bottomMargin: 3
                model: switcher.results
                currentIndex: switcher.selectedIndex
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: BScrollBar { id: switcherScroll }

                delegate: Item {
                    id: hitRow
                    required property var modelData
                    required property int index
                    readonly property bool isCurrent: switcher.selectedIndex === index
                    readonly property bool isHovered: !switcher.keyboardNavActive && rowMa.containsMouse
                    readonly property bool isActive: isCurrent || isHovered
                    readonly property string swatchHex: String(modelData.colorHex || "")
                    readonly property color badgeBg: switcher.badgeColorForItem(modelData)

                    width: Math.max(0, ListView.view.width - (switcherScroll.visible ? 14 : 0))
                    height: 52

                    // Unified 3D Paper & Ink highlight layer: opaque card occludes shadow inside,
                    // so fading opacity + tucking shadow gives a buttery smooth 3D pop with zero ghosting!
                    Item {
                        id: highlightLayer
                        anchors.fill: parent
                        opacity: hitRow.isCurrent ? 1.0 : (hitRow.isHovered ? 0.65 : 0.0)
                        layer.enabled: opacity > 0.001 && opacity < 0.999

                        Behavior on opacity {
                            NumberAnimation { duration: 190; easing.type: Easing.OutCubic }
                        }

                        Rectangle {
                            x: hitRow.isActive ? 2 : 0
                            y: hitRow.isActive ? 2 : 0
                            width: Math.max(0, parent.width - 2)
                            height: Math.max(0, parent.height - 2)
                            radius: Theme.radius
                            color: Theme.shadowInk

                            Behavior on x { NumberAnimation { duration: 190; easing.type: Easing.OutCubic } }
                            Behavior on y { NumberAnimation { duration: 190; easing.type: Easing.OutCubic } }
                        }

                        Rectangle {
                            x: rowMa.pressed ? 2 : 0
                            y: rowMa.pressed ? 2 : 0
                            width: Math.max(0, parent.width - 2)
                            height: Math.max(0, parent.height - 2)
                            radius: Theme.radius
                            color: rowMa.pressed
                                   ? (Theme.isDarkMode ? Qt.lighter(Theme.surfaceAlt, 1.08) : Qt.darker(Theme.surfaceAlt, 1.04))
                                   : Theme.surfaceAlt
                            border.width: Theme.borderWidth
                            border.color: rowMa.pressed
                                          ? Theme.accent
                                          : (Theme.isDarkMode ? "#0A0B0D" : Theme.border)

                            Behavior on x { NumberAnimation { duration: 100; easing.type: Easing.OutCubic } }
                            Behavior on y { NumberAnimation { duration: 100; easing.type: Easing.OutCubic } }
                            Behavior on color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }
                            Behavior on border.color { ColorAnimation { duration: 120; easing.type: Easing.OutCubic } }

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
                        }
                    }

                    // Row content stays outside layer so icons & text remain 100% razor-sharp at all times
                    Item {
                        x: rowMa.pressed ? 2 : 0
                        y: rowMa.pressed ? 2 : 0
                        width: Math.max(0, parent.width - 2)
                        height: Math.max(0, parent.height - 2)

                        Behavior on x { NumberAnimation { duration: 100; easing.type: Easing.OutCubic } }
                        Behavior on y { NumberAnimation { duration: 100; easing.type: Easing.OutCubic } }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 11

                            // Crisp Paper & Ink Icon Tile
                            Rectangle {
                                Layout.preferredWidth: 32
                                Layout.preferredHeight: 32
                                Layout.alignment: Qt.AlignVCenter
                                radius: Math.max(4, Theme.radius - 1)
                                color: hitRow.swatchHex.length > 0
                                       ? Qt.alpha(hitRow.swatchHex, Theme.isDarkMode ? 0.26 : 0.18)
                                       : (hitRow.isActive ? Theme.surface : Theme.surfaceAlt)
                                border.width: 1.5
                                border.color: hitRow.swatchHex.length > 0
                                              ? hitRow.swatchHex
                                              : (hitRow.isActive
                                                 ? (Theme.isDarkMode ? "#0A0B0D" : Theme.border)
                                                 : Qt.alpha(Theme.border, Theme.isDarkMode ? 0.22 : 0.18))

                                Behavior on color { ColorAnimation { duration: 190; easing.type: Easing.OutCubic } }
                                Behavior on border.color { ColorAnimation { duration: 190; easing.type: Easing.OutCubic } }

                                BIcon {
                                    anchors.centerIn: parent
                                    name: String(hitRow.modelData.iconName || "notes")
                                    size: 16
                                    color: hitRow.swatchHex.length > 0
                                           ? hitRow.swatchHex
                                           : (hitRow.isActive ? Theme.accent : Theme.textPrimary)
                                }
                            }

                            // Title + Subtitle
                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignVCenter
                                spacing: 1

                                Text {
                                    Layout.fillWidth: true
                                    text: String(hitRow.modelData.title || "")
                                    elide: Text.ElideRight
                                    font.family: Theme.fontBody
                                    font.pixelSize: 13
                                    font.bold: true
                                    font.strikeout: Boolean(hitRow.modelData.isCompleted)
                                    color: Boolean(hitRow.modelData.isCompleted) ? Theme.textSecondary : Theme.textPrimary
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: String(hitRow.modelData.subtitle || "")
                                    elide: Text.ElideRight
                                    font.family: Theme.fontBody
                                    font.pixelSize: 11
                                    color: Theme.textSecondary
                                }
                            }

                            // Signature 3D Beacon Status Pill
                            Item {
                                Layout.alignment: Qt.AlignVCenter
                                implicitWidth: hitBadgeTxt.implicitWidth + 14 + 2
                                implicitHeight: 20 + 2

                                Rectangle {
                                    x: 2
                                    y: 2
                                    width: parent.width - 2
                                    height: parent.height - 2
                                    radius: 4
                                    color: Theme.shadowInk
                                }

                                Rectangle {
                                    width: parent.width - 2
                                    height: parent.height - 2
                                    radius: 4
                                    color: hitRow.badgeBg
                                    border.width: 1.5
                                    border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

                                    Text {
                                        id: hitBadgeTxt
                                        anchors.centerIn: parent
                                        text: String(hitRow.modelData.badge || "")
                                        font.family: Theme.fontHeading
                                        font.pixelSize: 9
                                        font.bold: true
                                        font.letterSpacing: 0.5
                                        color: "#FFFFFF"
                                    }
                                }
                            }
                        }
                    }

                    MouseArea {
                        id: rowMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onPositionChanged: {
                            switcher.keyboardNavActive = false
                            if (switcher.selectedIndex !== hitRow.index) {
                                switcher.selectedIndex = hitRow.index
                            }
                        }
                        onEntered: {
                            if (!switcher.keyboardNavActive && switcher.selectedIndex !== hitRow.index) {
                                switcher.selectedIndex = hitRow.index
                            }
                        }
                        onClicked: switcher.activateItem(hitRow.index)
                    }
                }
            }
        }
    }
}
