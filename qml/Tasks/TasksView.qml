pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import BeaconModules
import "../components"

Item {
    id: root
    focus: true

    signal openLinkedNoteRequested(int noteId)

    // qmllint disable missing-property
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    // qmllint enable missing-property
    LayoutMirroring.childrenInherit: true

    // Build full 20-color Beacon palette list directly from Theme.availablePalettes
    readonly property var projectColorOptions: {
        const palettes = Theme.availablePalettes || []
        const out = []
        for (let i = 0; i < palettes.length; ++i) {
            out.push({
                name: palettes[i].name,
                color: palettes[i].color,
                subtle: palettes[i].subtle,
                hex: String(palettes[i].color),
                isDefault: false
            })
        }
        return out
    }

    readonly property var taskColorOptions: {
        const out = [{
            name: "Default",
            color: Theme.surfaceAlt,
            subtle: Theme.surfaceAlt,
            hex: "",
            isDefault: true
        }]
        const list = root.projectColorOptions
        for (let i = 0; i < list.length; ++i) {
            out.push(list[i])
        }
        return out
    }

    function paletteNameForHex(hex) {
        if (!hex || hex.length === 0) return "Default"
        const target = hex.toLowerCase()
        const list = root.projectColorOptions
        for (let i = 0; i < list.length; ++i) {
            if (list[i].hex.toLowerCase() === target) {
                return list[i].name
            }
        }
        return hex.toUpperCase()
    }

    function findTaskColorIndex(hex) {
        if (!hex || hex.length === 0) return 0
        const target = hex.toLowerCase()
        const list = root.taskColorOptions
        for (let i = 1; i < list.length; ++i) {
            if (list[i].hex.toLowerCase() === target) return i
        }
        return 0
    }

    function findProjectColorIndex(hex) {
        const target = (hex || "#2E8B82").toLowerCase()
        const list = root.projectColorOptions
        for (let i = 0; i < list.length; ++i) {
            if (list[i].hex.toLowerCase() === target) return i
        }
        return 0
    }

    readonly property var paletteSubtleByHex: {
        const list = root.projectColorOptions
        const map = {}
        for (let i = 0; i < list.length; ++i) {
            if (list[i].subtle) {
                map[list[i].hex.toLowerCase()] = list[i].subtle
            }
        }
        return map
    }

    function subtleCardColor(hex) {
        if (!hex || hex.length === 0) return Theme.surfaceAlt
        if (Theme.isDarkMode) {
            return Qt.tint(Theme.surfaceAlt, Qt.alpha(hex, 0.24))
        }
        const subtle = root.paletteSubtleByHex[hex.toLowerCase()]
        if (subtle) return subtle
        return Qt.tint(Theme.surface, Qt.alpha(hex, 0.20))
    }

    readonly property var emptyList: []
    property var selectedTask: ({})
    property int projectModalEditId: 0
    property string projectModalColor: "#2E8B82"
    property string tagModalColor: "#704264"
    property string customTabModalEditId: ""
    property string customTabModalIcon: "target"
    property string customTabModalColor: "#2E8B82"
    property int customTabModalPriority: -1
    property string customTabModalCategory: ""
    property int customTabModalProjectId: 0
    property bool customTabModalOverdueOnly: false
    property int projectModelRevision: 0
    property int categoryRevision: 0
    property int noteModelRevision: 0
    property bool noteModelDirty: false
    property bool filtersExpanded: false
    property bool searchExpanded: false
    property bool inspectorOpen: false
    property bool focusScreenOpen: false
    property string focusCompletedBanner: ""
    property int quickAddPriority: 1
    property string quickAddSchedule: ""
    property string quickAddCategory: "General"
    property int quickAddProjectId: 0
    property int quickAddRecurrence: 0
    property int quickAddEffort: 0
    readonly property bool anyModalOpen: quickAddModal.opened || projectModal.opened || tagModal.opened
                                         || customTabModal.opened || linkedNotesModal.opened

    onVisibleChanged: {
        if (visible && root.noteModelDirty) {
            root.noteModelDirty = false
            root.noteModelRevision += 1
        }
    }

    readonly property var projectById: {
        const rev = root.projectModelRevision
        const map = {}
        if (rev < 0) return map
        const model = TaskManager.projectListModel
        const count = model.rowCount()
        for (let i = 0; i < count; ++i) {
            const idx = model.index(i, 0)
            const id = model.data(idx, Qt.UserRole + 1)
            map[id] = {
                projectId: id,
                name: model.data(idx, Qt.UserRole + 2) || "",
                colorHex: model.data(idx, Qt.UserRole + 3) || "#2E8B82"
            }
        }
        return map
    }

    readonly property var projectPickerOptions: {
        const rev = root.projectModelRevision
        const out = [{ name: "No Project", projectId: 0 }]
        if (rev < 0) return out
        const model = TaskManager.projectListModel
        const count = model.rowCount()
        for (let i = 0; i < count; ++i) {
            const idx = model.index(i, 0)
            out.push({
                name: model.data(idx, Qt.UserRole + 2) || "",
                color: model.data(idx, Qt.UserRole + 3) || "#2E8B82",
                projectId: model.data(idx, Qt.UserRole + 1)
            })
        }
        return out
    }

    function findProjectPickerIndex(pid) {
        if (!pid || pid <= 0) return 0
        const list = root.projectPickerOptions
        for (let i = 1; i < list.length; ++i) {
            if (list[i].projectId === pid) return i
        }
        return 0
    }

    readonly property var noteTitleMap: {
        const rev = root.noteModelRevision
        const map = {}
        if (rev < 0) return map
        const model = NoteManager.noteListModel
        const count = model.rowCount()
        for (let i = 0; i < count; ++i) {
            const idx = model.index(i, 0)
            const nid = model.data(idx, Qt.UserRole + 1)
            const title = model.data(idx, Qt.UserRole + 2) || "Untitled Note"
            if (nid > 0) map[nid] = title
        }
        return map
    }

    property var linkedNotesPopupItems: []
    property string linkedNotesPopupTaskTitle: ""

    function resolveLinkedNotes(ids) {
        if (!ids || ids.length === 0) return root.emptyList
        const titles = root.noteTitleMap
        const out = []
        for (let i = 0; i < ids.length; ++i) {
            const nid = Number(ids[i])
            if (nid <= 0) continue
            const title = titles[nid] || ""
            if (title.length > 0) {
                out.push({ noteId: nid, title: title })
            }
        }
        return out.length > 0 ? out : root.emptyList
    }

    function unlinkedNoteOptions(linkedIds) {
        const rev = root.noteModelRevision
        if (rev < 0) return root.emptyList
        const linkedSet = {}
        if (linkedIds) {
            for (let i = 0; i < linkedIds.length; ++i) {
                linkedSet[Number(linkedIds[i])] = true
            }
        }
        const model = NoteManager.noteListModel
        const count = model.rowCount()
        const out = []
        for (let i = 0; i < count; ++i) {
            const idx = model.index(i, 0)
            const nid = model.data(idx, Qt.UserRole + 1)
            if (linkedSet[nid]) continue
            const title = model.data(idx, Qt.UserRole + 2) || "Untitled Note"
            out.push({ name: title, noteId: nid })
        }
        return out
    }

    function openTaskLinkedNotes(taskTitle, resolvedNotes) {
        if (!resolvedNotes || resolvedNotes.length === 0) return
        if (resolvedNotes.length === 1) {
            root.openLinkedNoteRequested(resolvedNotes[0].noteId)
            return
        }
        root.linkedNotesPopupTaskTitle = taskTitle || "Linked Notes"
        root.linkedNotesPopupItems = resolvedNotes
        linkedNotesModal.open()
    }

    function formatMinutesLabel(mins) {
        if (!mins || mins <= 0) return ""
        if (mins >= 60 && mins % 60 === 0) return (mins / 60) + "h"
        if (mins > 60) return Math.floor(mins / 60) + "h " + (mins % 60) + "m"
        return mins + "m"
    }

    function anyTextFieldFocused() {
        const f = Window.activeFocusItem
        return Boolean(f && (f instanceof TextInput || f instanceof TextEdit))
    }

    readonly property var customTabIcons: ["target", "star", "zap", "folder", "calendar", "gym", "financials", "notes"]

    readonly property int activeFilterCount: (TaskManager.priorityFilter >= 0 ? 1 : 0)
                                             + (TaskManager.categoryFilter.length > 0 ? 1 : 0)

    function isoDateOffset(offsetDays) {
        const d = new Date()
        d.setDate(d.getDate() + offsetDays)
        const yyyy = d.getFullYear()
        const mm = String(d.getMonth() + 1).padStart(2, "0")
        const dd = String(d.getDate()).padStart(2, "0")
        return yyyy + "-" + mm + "-" + dd
    }

    function findProjectInfo(pid) {
        if (!pid || pid <= 0) return null
        return root.projectById[pid] || null
    }

    function findCustomTabInfo(tabId) {
        if (!tabId || tabId.length === 0) return null
        const tabs = TaskManager.customTabs || []
        for (let i = 0; i < tabs.length; ++i) {
            if (tabs[i].tabId === tabId) return tabs[i]
        }
        return null
    }

    function currentViewTitle() {
        switch (TaskManager.currentView) {
        case 0: return "Inbox"
        case 1: return "Today"
        case 2: return "Upcoming"
        case 3: {
            const info = findProjectInfo(TaskManager.selectedProjectId)
            return info ? info.name : "Project"
        }
        case 4: return "Logbook"
        case 5: {
            const tab = findCustomTabInfo(TaskManager.selectedCustomTabId)
            return tab ? tab.name : "Smart View"
        }
        default: return "Tasks"
        }
    }

    function priorityAccentColor(priority) {
        if (priority === 2) return Theme.danger
        if (priority === 1) return Theme.warning
        return Theme.info
    }

    function hasActiveSubFilters() {
        return TaskManager.priorityFilter >= 0
                || TaskManager.categoryFilter.length > 0
                || TaskManager.searchQuery.length > 0
    }

    function refreshInspector(forceTextSync) {
        if (TaskManager.selectedTaskId <= 0) {
            root.selectedTask = ({})
            root.inspectorOpen = false
            if (forceTextSync) {
                inspectorTitleField.text = ""
                inspectorDescArea.text = ""
                scheduledDateField.text = ""
                dueDateField.text = ""
            }
            return
        }

        const details = TaskManager.getTaskDetails(TaskManager.selectedTaskId)
        root.selectedTask = details

        if (forceTextSync || !inspectorTitleField.activeFocus) {
            inspectorTitleField.text = details.title || ""
        }
        if (forceTextSync || !inspectorDescArea.activeFocus) {
            inspectorDescArea.text = details.description || ""
        }
        if (forceTextSync || !scheduledDateField.activeFocus) {
            scheduledDateField.text = details.scheduledDate || ""
        }
        if (forceTextSync || !dueDateField.activeFocus) {
            dueDateField.text = details.dueDate || ""
        }
    }

    function openTaskSettings(taskId) {
        root.forceActiveFocus()
        if (TaskManager.selectedTaskId === taskId && root.inspectorOpen) {
            root.inspectorOpen = false
            return
        }
        const alreadySelected = TaskManager.selectedTaskId === taskId
        TaskManager.selectTask(taskId)
        if (alreadySelected) root.refreshInspector(true)
        root.inspectorOpen = true
    }

    function openTaskById(targetTaskId) {
        if (targetTaskId <= 0) return false
        const details = TaskManager.getTaskDetails(targetTaskId)
        if (!details || !details.taskId) return false

        root.focusScreenOpen = false
        quickAddModal.close()
        projectModal.close()
        tagModal.close()
        customTabModal.close()
        linkedNotesModal.close()
        searchInput.text = ""
        TaskManager.clearFilters()

        if (details.isCompleted) {
            TaskManager.selectView(4) // Logbook
        } else if (details.projectId > 0) {
            TaskManager.selectProject(details.projectId)
        } else {
            const todayIso = root.isoDateOffset(0)
            const sched = details.scheduledDate || ""
            const due = details.dueDate || ""
            if (details.isOverdue || (sched.length > 0 && sched <= todayIso) || (due.length > 0 && due <= todayIso)) {
                TaskManager.selectView(1) // Today
            } else if (sched.length > 0 || due.length > 0) {
                TaskManager.selectView(2) // Upcoming
            } else {
                TaskManager.selectView(0) // Inbox
            }
        }

        const proxy = TaskManager.taskProxyModel
        const findRow = () => {
            for (let r = 0; r < proxy.rowCount(); ++r) {
                if (proxy.data(proxy.index(r, 0), Qt.UserRole + 1) === targetTaskId) return r
            }
            return -1
        }
        let foundRow = findRow()
        if (foundRow < 0) {
            const fallbackViews = [1, 0, 2, 4]
            for (let v = 0; v < fallbackViews.length && foundRow < 0; ++v) {
                TaskManager.selectView(fallbackViews[v])
                foundRow = findRow()
            }
        }

        const alreadySelected = TaskManager.selectedTaskId === targetTaskId
        TaskManager.selectTask(targetTaskId)
        if (alreadySelected) root.refreshInspector(true)
        if (foundRow >= 0) {
            const targetRow = foundRow
            Qt.callLater(() => taskListView.positionViewAtIndex(targetRow, ListView.Contain))
        }
        return true
    }

    function tagColor(tagName) {
        const rev = root.categoryRevision
        if (rev < 0) return Theme.plum
        return TaskManager.categoryColorHex(tagName || "General")
    }

    function openCreateCustomTabModal() {
        root.customTabModalEditId = ""
        root.customTabModalIcon = "target"
        root.customTabModalColor = "#2E8B82"
        root.customTabModalPriority = -1
        root.customTabModalCategory = ""
        root.customTabModalProjectId = 0
        root.customTabModalOverdueOnly = false
        customTabNameField.text = ""
        customTabModal.open()
        customTabNameField.forceActiveFocus()
    }

    function openEditCustomTabModal(tab) {
        if (!tab) return
        root.customTabModalEditId = tab.tabId || ""
        root.customTabModalIcon = tab.iconName || "target"
        root.customTabModalColor = tab.colorHex || "#2E8B82"
        root.customTabModalPriority = tab.priorityFilter !== undefined ? tab.priorityFilter : -1
        root.customTabModalCategory = tab.categoryFilter || ""
        root.customTabModalProjectId = tab.projectId || 0
        root.customTabModalOverdueOnly = Boolean(tab.overdueOnly)
        customTabNameField.text = tab.name || ""
        customTabModal.open()
        customTabNameField.forceActiveFocus()
    }

    function openTagModal() {
        root.tagModalColor = "#704264"
        tagNameField.text = ""
        tagModal.open()
        tagNameField.forceActiveFocus()
    }

    function openCreateProjectModal() {
        root.projectModalEditId = 0
        root.projectModalColor = "#2E8B82"
        projectNameField.text = ""
        projectModal.open()
        projectNameField.forceActiveFocus()
    }

    function openEditProjectModal(pid, name, colorHex) {
        root.projectModalEditId = pid
        root.projectModalColor = colorHex && colorHex.length > 0 ? colorHex : "#2E8B82"
        projectNameField.text = name || ""
        projectModal.open()
        projectNameField.forceActiveFocus()
    }

    function openQuickAddModal() {
        quickAddInput.text = ""
        root.quickAddPriority = 1
        root.quickAddSchedule = (TaskManager.currentView === 1) ? root.isoDateOffset(0) : ""
        root.quickAddCategory = "General"
        root.quickAddProjectId = (TaskManager.currentView === 3) ? TaskManager.selectedProjectId : 0
        root.quickAddRecurrence = 0
        root.quickAddEffort = 0

        if (TaskManager.currentView === 5) {
            const tab = root.findCustomTabInfo(TaskManager.selectedCustomTabId)
            if (tab) {
                if (tab.priorityFilter >= 0) root.quickAddPriority = tab.priorityFilter
                if ((tab.categoryFilter || "").length > 0) root.quickAddCategory = tab.categoryFilter
                if ((tab.projectId || 0) > 0) root.quickAddProjectId = tab.projectId
            }
        }

        quickAddModal.open()
        quickAddInput.forceActiveFocus()
    }

    function submitQuickAdd() {
        const trimmed = quickAddInput.text.trim()
        if (trimmed.length === 0) return

        const parsed = TaskManager.previewQuickAdd(trimmed)
        const title = (parsed.cleanTitle || "").trim()
        if (title.length === 0) return

        const finalProjectId = (parsed.projectId || 0) > 0 ? parsed.projectId : root.quickAddProjectId
        const finalScheduled = (parsed.scheduledDate || "").length > 0 ? parsed.scheduledDate : root.quickAddSchedule
        const finalDue = parsed.dueDate || ""
        const finalPriority = Boolean(parsed.hasPriority) ? parsed.priority : root.quickAddPriority
        const finalCategory = (parsed.categoryTag || "").length > 0 ? parsed.categoryTag : root.quickAddCategory
        const finalRecurrence = (parsed.recurrenceRule || 0) > 0 ? parsed.recurrenceRule : root.quickAddRecurrence
        const finalEffort = (parsed.estimatedMinutes || 0) > 0 ? parsed.estimatedMinutes : root.quickAddEffort

        if ((parsed.categoryTag || "").length > 0) {
            TaskManager.addCustomCategory(parsed.categoryTag)
        }

        const newId = TaskManager.createTask(title, finalProjectId, finalScheduled, finalDue, finalPriority, finalCategory)
        if (newId > 0) {
            if (finalRecurrence > 0) TaskManager.updateTaskRecurrence(newId, finalRecurrence)
            if (finalEffort > 0) TaskManager.updateTaskEstimatedMinutes(newId, finalEffort)
            quickAddInput.text = ""
            quickAddModal.close()
        }
    }

    Timer {
        id: undoAutoDismissTimer
        interval: 6000
        repeat: false
        onTriggered: TaskManager.dismissUndo()
    }

    Timer {
        id: focusBannerTimer
        interval: 5000
        repeat: false
        onTriggered: root.focusCompletedBanner = ""
    }

    // Keyboard Shortcuts (active only while Tasks workspace is visible)
    Shortcut {
        sequences: [StandardKey.Undo]
        enabled: root.visible && !root.focusScreenOpen && !root.anyModalOpen && TaskManager.canUndo && !root.anyTextFieldFocused()
        onActivated: TaskManager.undoLastAction()
    }

    Shortcut {
        sequence: "Ctrl+N"
        enabled: root.visible && !root.focusScreenOpen && !root.anyModalOpen
        onActivated: root.openQuickAddModal()
    }

    Shortcut {
        sequence: "Ctrl+F"
        enabled: root.visible && !root.focusScreenOpen && !root.anyModalOpen
        onActivated: {
            root.searchExpanded = true
            searchInput.forceActiveFocus()
            searchInput.selectAll()
        }
    }

    Shortcut {
        sequence: "Alt+1"
        enabled: root.visible && !root.focusScreenOpen && !root.anyModalOpen
        onActivated: TaskManager.selectView(0)
    }

    Shortcut {
        sequence: "Alt+2"
        enabled: root.visible && !root.focusScreenOpen && !root.anyModalOpen
        onActivated: TaskManager.selectView(1)
    }

    Shortcut {
        sequence: "Alt+3"
        enabled: root.visible && !root.focusScreenOpen && !root.anyModalOpen
        onActivated: TaskManager.selectView(2)
    }

    Shortcut {
        sequence: "Alt+4"
        enabled: root.visible && !root.focusScreenOpen && !root.anyModalOpen
        onActivated: TaskManager.selectView(4)
    }

    Shortcut {
        sequence: "Escape"
        enabled: root.visible && !root.anyModalOpen && !taskColorPicker.expanded && !linkedNotePicker.expanded
        onActivated: {
            if (root.focusScreenOpen) {
                root.focusScreenOpen = false
            } else if (root.inspectorOpen) {
                root.inspectorOpen = false
            } else if (root.searchExpanded || searchInput.text.length > 0) {
                searchInput.text = ""
                TaskManager.setSearchQuery("")
                root.searchExpanded = false
            } else if (root.filtersExpanded) {
                root.filtersExpanded = false
            } else if (TaskManager.selectedTaskId > 0) {
                TaskManager.selectTask(0)
            }
            root.forceActiveFocus()
        }
    }

    Connections {
        target: TaskManager
        function onSelectedTaskChanged() {
            root.refreshInspector(true)
        }
        function onCountsChanged() {
            if (root.inspectorOpen) root.refreshInspector(false)
        }
        function onTaskNoteLinksChanged() {
            if (root.inspectorOpen && TaskManager.selectedTaskId > 0) {
                root.refreshInspector(false)
            }
        }
        function onCategoriesChanged() {
            root.categoryRevision += 1
        }
        function onUndoStateChanged() {
            if (TaskManager.canUndo) {
                root.focusCompletedBanner = ""
                undoAutoDismissTimer.restart()
            } else {
                undoAutoDismissTimer.stop()
            }
        }
        function onFocusSessionCompleted(taskTitle, minutesLogged) {
            root.focusCompletedBanner = "Focus complete: \"" + taskTitle + "\" (+" + minutesLogged + "m logged)"
            focusBannerTimer.restart()
            if (root.inspectorOpen) root.refreshInspector(false)
        }
        function onFocusTimerChanged() {
            if (TaskManager.focusTaskId === 0 && root.inspectorOpen) {
                root.refreshInspector(false)
            }
        }
    }

    Connections {
        target: NoteManager.noteListModel
        function onDataChanged(topLeft, bottomRight, roles) {
            if (roles && roles.length > 0 && roles.indexOf(Qt.UserRole + 2) < 0) return
            if (root.visible) root.noteModelRevision += 1
            else root.noteModelDirty = true
        }
        function onRowsInserted() {
            if (root.visible) root.noteModelRevision += 1
            else root.noteModelDirty = true
        }
        function onRowsRemoved() {
            if (root.visible) root.noteModelRevision += 1
            else root.noteModelDirty = true
        }
        function onModelReset() {
            if (root.visible) root.noteModelRevision += 1
            else root.noteModelDirty = true
        }
    }

    Connections {
        target: TaskManager.taskProxyModel
        function onDataChanged(topLeft, bottomRight) {
            if (!root.inspectorOpen || TaskManager.selectedTaskId <= 0) return
            const proxy = TaskManager.taskProxyModel
            for (let r = topLeft.row; r <= bottomRight.row; ++r) {
                if (proxy.data(proxy.index(r, 0), Qt.UserRole + 1) === TaskManager.selectedTaskId) {
                    root.refreshInspector(false)
                    return
                }
            }
        }
    }

    Connections {
        target: TaskManager.projectListModel
        function onDataChanged(topLeft, bottomRight, roles) {
            if (roles && roles.length > 0
                && roles.indexOf(Qt.UserRole + 2) < 0
                && roles.indexOf(Qt.UserRole + 3) < 0) {
                return
            }
            root.projectModelRevision += 1
        }
        function onRowsInserted() { root.projectModelRevision += 1 }
        function onRowsRemoved() { root.projectModelRevision += 1 }
        function onModelReset() { root.projectModelRevision += 1 }
    }

    MouseArea {
        anchors.fill: parent
        z: -1
        onClicked: root.forceActiveFocus()
    }

    // Reusable Sidebar View Row
    component ViewNavItem: Rectangle {
        id: navItem
        property string label: ""
        property string iconName: "inbox"
        property int viewIndex: 0
        property int badgeCount: 0
        property int overdueBadge: 0

        readonly property bool isActive: TaskManager.currentView === navItem.viewIndex

        Layout.fillWidth: true
        implicitHeight: 38
        radius: Theme.radius
        color: navItem.isActive
               ? Theme.accent
               : (navHover.hovered ? Theme.surfaceAlt : "transparent")
        border.width: navItem.isActive ? Theme.borderWidth : 0
        border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

        Behavior on color { ColorAnimation { duration: 140; easing.type: Easing.OutQuad } }

        Rectangle {
            visible: Theme.isDarkMode && navItem.isActive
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

        HoverHandler {
            id: navHover
            cursorShape: Qt.PointingHandCursor
        }

        TapHandler {
            onTapped: {
                root.forceActiveFocus()
                TaskManager.selectView(navItem.viewIndex)
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            spacing: 10

            BIcon {
                name: navItem.iconName
                size: 16
                color: navItem.isActive ? "#FFFFFF" : Theme.textPrimary
            }

            Text {
                Layout.fillWidth: true
                text: navItem.label
                elide: Text.ElideRight
                font.family: Theme.fontBody
                font.pixelSize: 14
                font.bold: navItem.isActive
                color: navItem.isActive ? "#FFFFFF" : Theme.textPrimary
            }

            TaskBadge3D {
                visible: navItem.isActive && navItem.overdueBadge > 0
                iconName: "alert"
                label: String(navItem.badgeCount)
                badgeColor: Theme.danger
                useMono: true
                badgeHeight: 19
            }

            RowLayout {
                visible: !navItem.isActive && navItem.overdueBadge > 0
                spacing: 4

                BIcon {
                    name: "alert"
                    size: 12
                    color: Theme.danger
                }

                Text {
                    text: String(navItem.badgeCount)
                    font.family: Theme.fontMono
                    font.pixelSize: 12
                    font.bold: true
                    color: Theme.danger
                }
            }

            Text {
                visible: navItem.badgeCount > 0 && navItem.overdueBadge === 0
                text: String(navItem.badgeCount)
                font.family: Theme.fontMono
                font.pixelSize: 12
                font.bold: true
                color: navItem.isActive ? "#FFFFFF" : Theme.textSecondary
            }
        }
    }

    // Reusable 3D Neobrutalist Tactile Chip (matches BButton depth & press physics)
    component FilterChip: Item {
        id: chip
        signal clicked()
        property string label: ""
        property bool active: false
        property color activeColor: Theme.accent
        property color dotColor: "transparent"

        readonly property int depthOffset: 2

        implicitWidth: chipRow.implicitWidth + 18 + depthOffset
        implicitHeight: 28 + depthOffset

        Rectangle {
            x: chip.depthOffset
            y: chip.depthOffset
            width: Math.max(0, chip.width - chip.depthOffset)
            height: Math.max(0, chip.height - chip.depthOffset)
            radius: Theme.radius
            color: Theme.shadowInk
        }

        Rectangle {
            id: chipFace
            width: Math.max(0, chip.width - chip.depthOffset)
            height: Math.max(0, chip.height - chip.depthOffset)
            radius: Theme.radius
            color: chip.active
                   ? chip.activeColor
                   : (chipHover.hovered ? Theme.surfaceAlt : Theme.surface)
            border.width: Theme.borderWidth
            border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

            Behavior on color { ColorAnimation { duration: 110; easing.type: Easing.OutQuad } }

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
                opacity: (chipTap.pressed || chip.active) ? 0.10 : 0.20
            }

            transform: Translate {
                x: (chipTap.pressed || chip.active) ? chip.depthOffset : (chipHover.hovered ? -1 : 0)
                y: (chipTap.pressed || chip.active) ? chip.depthOffset : (chipHover.hovered ? -1 : 0)

                Behavior on x {
                    NumberAnimation {
                        duration: (chipTap.pressed || chip.active) ? 110 : 165
                        easing.type: Easing.OutCubic
                    }
                }
                Behavior on y {
                    NumberAnimation {
                        duration: (chipTap.pressed || chip.active) ? 110 : 165
                        easing.type: Easing.OutCubic
                    }
                }
            }

            RowLayout {
                id: chipRow
                anchors.centerIn: parent
                spacing: 6

                Rectangle {
                    visible: chip.dotColor.a > 0
                    Layout.preferredWidth: 8
                    Layout.preferredHeight: 8
                    radius: 2
                    color: chip.active ? "#FFFFFF" : chip.dotColor
                    border.width: 1
                    border.color: chip.active ? Qt.rgba(0, 0, 0, 0.3) : Theme.border
                }

                Text {
                    text: chip.label
                    font.family: Theme.fontBody
                    font.pixelSize: 12
                    font.bold: true
                    color: chip.active ? "#FFFFFF" : Theme.textPrimary
                }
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

    // Reusable Beacon 3D Badge (matches BHealthBadge from main Beacon app)
    component TaskBadge3D: Item {
        id: bdg
        property string label: ""
        property string iconName: ""
        property int iconSize: 10
        property color badgeColor: Theme.accent
        property color textColor: "#FFFFFF"
        property bool useMono: false
        property int badgeHeight: 22
        readonly property int shadowOffset: 2

        implicitWidth: bdgRow.implicitWidth + 14 + shadowOffset
        implicitHeight: badgeHeight + shadowOffset

        Rectangle {
            x: bdg.shadowOffset
            y: bdg.shadowOffset
            width: Math.max(0, bdg.width - bdg.shadowOffset)
            height: Math.max(0, bdg.height - bdg.shadowOffset)
            radius: Theme.radius
            color: Theme.shadowInk
        }

        Rectangle {
            width: Math.max(0, bdg.width - bdg.shadowOffset)
            height: Math.max(0, bdg.height - bdg.shadowOffset)
            radius: Theme.radius
            color: bdg.badgeColor
            border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border
            border.width: Theme.borderWidth

            Rectangle {
                visible: Theme.isDarkMode
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: Theme.borderWidth
                anchors.rightMargin: Theme.borderWidth
                anchors.topMargin: Theme.borderWidth
                height: 1
                color: "#F2EFEA"
                opacity: 0.22
            }

            RowLayout {
                id: bdgRow
                anchors.centerIn: parent
                spacing: 4

                BIcon {
                    visible: bdg.iconName.length > 0
                    name: bdg.iconName
                    size: bdg.iconSize
                    color: bdg.textColor
                    Layout.alignment: Qt.AlignVCenter
                }

                Text {
                    text: bdg.label
                    font.family: bdg.useMono ? Theme.fontMono : Theme.fontHeading
                    font.bold: true
                    font.pixelSize: 10
                    color: bdg.textColor
                    Layout.alignment: Qt.AlignVCenter
                }
            }
        }
    }

    // Reusable Beacon 3D Progress Bar (matches FinanceView 3D Inflow/Outflow Bar)
    component ProgressBar3D: Item {
        id: pbar
        property real ratio: 0.0
        property color fillColor: Theme.accent
        property color trackColor: Theme.surface
        property int barHeight: 21
        property int shadowOffset: 3
        property int cornerRadius: Theme.radius

        Layout.fillWidth: true
        implicitHeight: barHeight + shadowOffset

        // Solid 3D Ink Shadow Base (hidden when shadowOffset is 0)
        Rectangle {
            visible: pbar.shadowOffset > 0
            x: pbar.shadowOffset
            y: pbar.shadowOffset
            width: Math.max(0, pbar.width - pbar.shadowOffset)
            height: Math.max(0, pbar.height - pbar.shadowOffset)
            radius: pbar.cornerRadius
            color: Theme.shadowInk
        }

        // Crisp Bordered Track Face
        Rectangle {
            width: Math.max(0, pbar.width - pbar.shadowOffset)
            height: Math.max(0, pbar.height - pbar.shadowOffset)
            radius: pbar.cornerRadius
            color: pbar.trackColor
            border.color: Theme.border
            border.width: Theme.borderWidth
            clip: true

            // Fill Bar inset inside border
            Rectangle {
                x: Theme.borderWidth
                y: Theme.borderWidth
                height: Math.max(0, parent.height - Theme.borderWidth * 2)
                radius: Math.max(0, pbar.cornerRadius - Theme.borderWidth)
                color: pbar.fillColor
                width: {
                    const innerW = Math.max(0, parent.width - Theme.borderWidth * 2)
                    const clamped = Math.max(0.0, Math.min(1.0, pbar.ratio))
                    return clamped > 0 ? Math.max(4, Math.round(innerW * clamped)) : 0
                }

                Behavior on width { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
            }
        }
    }

    // Reusable Inspector Section Container
    component InspectorSection: Rectangle {
        id: sec
        property string heading: ""
        property string trailingText: ""
        property color headingColor: Theme.textSecondary
        default property alias body: secBody.data

        Layout.fillWidth: true
        implicitHeight: secCol.implicitHeight + 24
        radius: Theme.radius
        color: Theme.surfaceAlt
        border.width: 1
        border.color: Qt.alpha(Theme.border, Theme.isDarkMode ? 0.5 : 0.22)

        ColumnLayout {
            id: secCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 12
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                visible: sec.heading.length > 0 || sec.trailingText.length > 0

                Text {
                    Layout.fillWidth: true
                    text: sec.heading
                    font.family: Theme.fontHeading
                    font.pixelSize: 11
                    font.bold: true
                    font.letterSpacing: 0.9
                    color: sec.headingColor
                }

                Text {
                    visible: sec.trailingText.length > 0
                    text: sec.trailingText
                    font.family: Theme.fontMono
                    font.pixelSize: 11
                    font.bold: true
                    color: Theme.textPrimary
                }
            }

            ColumnLayout {
                id: secBody
                Layout.fillWidth: true
                spacing: 8
            }
        }
    }

    // Main Workspace (2-Pane by default; swaps to split FocusView when starting a focus session!)
    RowLayout {
        visible: !root.focusScreenOpen
        anchors.fill: parent
        anchors.margins: 16
        spacing: 16

        // ============================================================
        // PANE 1: Left Navigation & Projects Sidebar
        // ============================================================
        BCard {
            title: "Tasks"
            Layout.fillHeight: true
            Layout.fillWidth: false
            Layout.minimumWidth: 255
            Layout.maximumWidth: 300
            Layout.preferredWidth: Math.max(255, Math.min(285, root.width * 0.24))

            headerItem: [
                BIconButton {
                    iconName: "plus"
                    size: 36
                    iconSize: 17
                    buttonColor: Theme.accent
                    iconColor: "#FFFFFF"
                    tooltipText: "New Task (Ctrl+N)"
                    onClicked: root.openQuickAddModal()
                }
            ]

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                ViewNavItem {
                    label: "Inbox"
                    iconName: "inbox"
                    viewIndex: 0
                    badgeCount: TaskManager.inboxCount
                }

                ViewNavItem {
                    label: "Today"
                    iconName: "star"
                    viewIndex: 1
                    badgeCount: TaskManager.todayCount
                    overdueBadge: TaskManager.overdueCount
                }

                ViewNavItem {
                    label: "Upcoming"
                    iconName: "calendar"
                    viewIndex: 2
                    badgeCount: TaskManager.upcomingCount
                }

                ViewNavItem {
                    label: "Logbook"
                    iconName: "check"
                    viewIndex: 4
                    badgeCount: TaskManager.logbookCount
                }
            }

            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: Theme.border
                opacity: 0.16
            }

            // Smart Views Section
            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    Layout.fillWidth: true
                    text: "SMART VIEWS"
                    font.family: Theme.fontHeading
                    font.pixelSize: 11
                    font.bold: true
                    font.letterSpacing: 1.0
                    color: Theme.textSecondary
                }

                BIconButton {
                    iconName: "plus"
                    size: 30
                    iconSize: 15
                    buttonColor: Theme.surfaceAlt
                    iconColor: Theme.textPrimary
                    tooltipText: "New Smart View"
                    onClicked: root.openCreateCustomTabModal()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                visible: (TaskManager.customTabs || []).length > 0
                spacing: 5

                Repeater {
                    model: TaskManager.customTabs
                    delegate: Item {
                        id: tabDelegate
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: 40

                        readonly property bool isCurrent: TaskManager.currentView === 5
                                                          && TaskManager.selectedCustomTabId === modelData.tabId
                        readonly property bool showActions: tabHover.hovered

                        Rectangle {
                            x: 2; y: 2
                            width: Math.max(0, tabDelegate.width - 2)
                            height: Math.max(0, tabDelegate.height - 2)
                            radius: Theme.radius
                            color: Theme.shadowInk
                            opacity: tabDelegate.isCurrent ? 1.0 : 0.0
                            Behavior on opacity { NumberAnimation { duration: 140 } }
                        }

                        Rectangle {
                            width: Math.max(0, tabDelegate.width - 2)
                            height: Math.max(0, tabDelegate.height - 2)
                            radius: Theme.radius
                            color: tabDelegate.isCurrent
                                   ? root.subtleCardColor(tabDelegate.modelData.colorHex)
                                   : (tabHover.hovered ? Theme.surfaceAlt : "transparent")
                            border.width: tabDelegate.isCurrent ? Theme.borderWidth : 0
                            border.color: Theme.border

                            Behavior on color { ColorAnimation { duration: 130; easing.type: Easing.OutQuad } }

                            HoverHandler {
                                id: tabHover
                                cursorShape: Qt.PointingHandCursor
                            }

                            TapHandler {
                                onTapped: {
                                    root.forceActiveFocus()
                                    TaskManager.selectCustomTab(tabDelegate.modelData.tabId)
                                }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 8
                                spacing: 8

                                BIcon {
                                    name: tabDelegate.modelData.iconName || "target"
                                    size: 15
                                    color: tabDelegate.modelData.colorHex || Theme.accent
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: tabDelegate.modelData.name || ""
                                    elide: Text.ElideRight
                                    font.family: Theme.fontBody
                                    font.pixelSize: 13
                                    font.bold: tabDelegate.isCurrent
                                    color: Theme.textPrimary
                                }

                                Item {
                                    implicitWidth: 50
                                    implicitHeight: 24

                                    Text {
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        opacity: (tabDelegate.modelData.taskCount > 0 && !tabDelegate.showActions) ? 1.0 : 0.0
                                        visible: opacity > 0.01
                                        text: String(tabDelegate.modelData.taskCount)
                                        font.family: Theme.fontMono
                                        font.pixelSize: 12
                                        font.bold: true
                                        color: Theme.textSecondary
                                        Behavior on opacity { NumberAnimation { duration: 120 } }
                                    }

                                    Row {
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        spacing: 4
                                        opacity: tabDelegate.showActions ? 1.0 : 0.0
                                        visible: opacity > 0.01
                                        Behavior on opacity { NumberAnimation { duration: 120 } }

                                        Rectangle {
                                            width: 23; height: 23; radius: 4
                                            color: editTabHover.hovered ? Theme.surface : "transparent"
                                            border.width: editTabHover.hovered ? 1 : 0
                                            border.color: Theme.border
                                            BIcon { anchors.centerIn: parent; name: "edit"; size: 13; color: Theme.textPrimary }
                                            HoverHandler { id: editTabHover; cursorShape: Qt.PointingHandCursor }
                                            MouseArea {
                                                anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: root.openEditCustomTabModal(tabDelegate.modelData)
                                            }
                                        }

                                        Rectangle {
                                            width: 23; height: 23; radius: 4
                                            color: delTabHover.hovered ? Theme.danger : "transparent"
                                            border.width: delTabHover.hovered ? 1 : 0
                                            border.color: Theme.border
                                            BIcon {
                                                anchors.centerIn: parent
                                                name: "trash"; size: 13
                                                color: delTabHover.hovered ? "#FFFFFF" : Theme.dangerText
                                            }
                                            HoverHandler { id: delTabHover; cursorShape: Qt.PointingHandCursor }
                                            MouseArea {
                                                anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: TaskManager.deleteCustomTab(tabDelegate.modelData.tabId)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: Theme.border
                opacity: 0.16
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    Layout.fillWidth: true
                    text: "PROJECTS"
                    font.family: Theme.fontHeading
                    font.pixelSize: 11
                    font.bold: true
                    font.letterSpacing: 1.0
                    color: Theme.textSecondary
                }

                BIconButton {
                    iconName: "plus"
                    size: 30
                    iconSize: 15
                    buttonColor: Theme.surfaceAlt
                    iconColor: Theme.textPrimary
                    tooltipText: "New Project"
                    onClicked: root.openCreateProjectModal()
                }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                ListView {
                    id: projectList
                    anchors.fill: parent
                    clip: true
                    spacing: 6
                    model: TaskManager.projectListModel
                    ScrollBar.vertical: BScrollBar {}

                    add: Transition {
                        ParallelAnimation {
                            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 160; easing.type: Easing.OutCubic }
                            NumberAnimation { property: "scale"; from: 0.96; to: 1.0; duration: 160; easing.type: Easing.OutCubic }
                        }
                    }

                    displaced: Transition {
                        NumberAnimation { property: "y"; duration: 160; easing.type: Easing.OutCubic }
                    }

                    delegate: Item {
                        id: projDelegate
                        width: ListView.view.width
                        height: (totalTaskCount > 0 ? 64 : 44) + 3

                        required property int projectId
                        required property string name
                        required property string colorHex
                        required property int totalTaskCount
                        required property int completedTaskCount

                        readonly property bool isCurrent: TaskManager.currentView === 3
                                                          && TaskManager.selectedProjectId === projectId
                        readonly property bool showActions: projHover.hovered
                        readonly property real progressRatio: totalTaskCount > 0
                                                              ? Math.min(1.0, completedTaskCount / totalTaskCount)
                                                              : 0.0

                        Rectangle {
                            x: 3
                            y: 3
                            width: Math.max(0, projDelegate.width - 3)
                            height: Math.max(0, projDelegate.height - 3)
                            radius: Theme.radius
                            color: Theme.shadowInk
                            opacity: projDelegate.isCurrent ? 1.0 : 0.0

                            Behavior on opacity { NumberAnimation { duration: 140 } }
                        }

                        Rectangle {
                            id: projFace
                            width: Math.max(0, projDelegate.width - 3)
                            height: Math.max(0, projDelegate.height - 3)
                            radius: Theme.radius
                            color: projDelegate.isCurrent
                                   ? Qt.tint(Theme.surface, Qt.alpha(projDelegate.colorHex, Theme.isDarkMode ? 0.28 : 0.18))
                                   : (projHover.hovered ? Theme.surfaceAlt : "transparent")
                            border.width: projDelegate.isCurrent ? Theme.borderWidth : 0
                            border.color: Theme.border

                            Behavior on color { ColorAnimation { duration: 140; easing.type: Easing.OutQuad } }

                            HoverHandler {
                                id: projHover
                                cursorShape: Qt.PointingHandCursor
                            }

                            TapHandler {
                                onTapped: {
                                    root.forceActiveFocus()
                                    TaskManager.selectProject(projDelegate.projectId)
                                }
                            }

                            ColumnLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 10
                                anchors.topMargin: 10
                                anchors.bottomMargin: 10
                                spacing: 8

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Rectangle {
                                        Layout.preferredWidth: 12
                                        Layout.preferredHeight: 12
                                        radius: 3
                                        color: projDelegate.colorHex
                                        border.width: Theme.borderWidth
                                        border.color: Theme.border
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: projDelegate.name
                                        elide: Text.ElideRight
                                        font.family: Theme.fontHeading
                                        font.pixelSize: 14
                                        font.bold: projDelegate.isCurrent
                                        color: Theme.textPrimary
                                    }

                                    Item {
                                        implicitWidth: 50
                                        implicitHeight: 24

                                        Text {
                                            anchors.right: parent.right
                                            anchors.verticalCenter: parent.verticalCenter
                                            opacity: (projDelegate.totalTaskCount > 0 && !projDelegate.showActions) ? 1.0 : 0.0
                                            visible: opacity > 0.01
                                            text: projDelegate.completedTaskCount + "/" + projDelegate.totalTaskCount
                                            font.family: Theme.fontMono
                                            font.pixelSize: 12
                                            font.bold: true
                                            color: Theme.textSecondary

                                            Behavior on opacity { NumberAnimation { duration: 120 } }
                                        }

                                        Row {
                                            anchors.right: parent.right
                                            anchors.verticalCenter: parent.verticalCenter
                                            spacing: 4
                                            opacity: projDelegate.showActions ? 1.0 : 0.0
                                            visible: opacity > 0.01

                                            Behavior on opacity { NumberAnimation { duration: 120 } }

                                            Rectangle {
                                                width: 23
                                                height: 23
                                                radius: 4
                                                color: editProjHover.hovered ? Theme.surface : "transparent"
                                                border.width: editProjHover.hovered ? 1 : 0
                                                border.color: Theme.border

                                                Behavior on color { ColorAnimation { duration: 165; easing.type: Easing.OutCubic } }

                                                BIcon {
                                                    anchors.centerIn: parent
                                                    name: "edit"
                                                    size: 13
                                                    color: Theme.textPrimary
                                                }

                                                HoverHandler {
                                                    id: editProjHover
                                                    cursorShape: Qt.PointingHandCursor
                                                }

                                                MouseArea {
                                                    anchors.fill: parent
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: root.openEditProjectModal(
                                                                   projDelegate.projectId,
                                                                   projDelegate.name,
                                                                   projDelegate.colorHex)
                                                }
                                            }

                                            Rectangle {
                                                width: 23
                                                height: 23
                                                radius: 4
                                                color: delProjHover.hovered ? Theme.danger : "transparent"
                                                border.width: delProjHover.hovered ? 1 : 0
                                                border.color: Theme.border

                                                Behavior on color { ColorAnimation { duration: 165; easing.type: Easing.OutCubic } }

                                                BIcon {
                                                    anchors.centerIn: parent
                                                    name: "trash"
                                                    size: 13
                                                    color: delProjHover.hovered ? "#FFFFFF" : Theme.dangerText
                                                }

                                                HoverHandler {
                                                    id: delProjHover
                                                    cursorShape: Qt.PointingHandCursor
                                                }

                                                MouseArea {
                                                    anchors.fill: parent
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: TaskManager.deleteProject(projDelegate.projectId)
                                                }
                                            }
                                        }
                                    }
                                }

                                // Matches the Subtasks ProgressBar3D shape; flat when unselected, 3D when highlighted
                                ProgressBar3D {
                                    visible: projDelegate.totalTaskCount > 0
                                    Layout.fillWidth: true
                                    barHeight: 12
                                    cornerRadius: 4
                                    shadowOffset: projDelegate.isCurrent ? 2 : 0
                                    ratio: projDelegate.progressRatio
                                    fillColor: projDelegate.colorHex
                                    trackColor: Theme.surface
                                }
                            }
                        }
                    }
                }

                Text {
                    anchors.centerIn: parent
                    visible: projectList.count === 0
                    text: "No projects yet"
                    font.family: Theme.fontBody
                    font.pixelSize: 12
                    color: Theme.textSecondary
                }
            }
        }

        // ============================================================
        // PANE 2: Main Task Feed (with inline Subtasks inside expanded task cards!)
        // ============================================================
        BCard {
            title: root.currentViewTitle()
            Layout.fillHeight: true
            Layout.fillWidth: true
            Layout.minimumWidth: 340

            headerItem: [
                BIconButton {
                    iconName: "search"
                    size: 36
                    iconSize: 17
                    buttonColor: (root.searchExpanded || TaskManager.searchQuery.length > 0)
                                 ? Theme.accent
                                 : Theme.surfaceAlt
                    iconColor: (root.searchExpanded || TaskManager.searchQuery.length > 0)
                               ? "#FFFFFF"
                               : Theme.textPrimary
                    tooltipText: "Search Tasks (Ctrl+F)"
                    onClicked: {
                        root.searchExpanded = !root.searchExpanded
                        if (root.searchExpanded) {
                            searchInput.forceActiveFocus()
                        } else if (searchInput.text.length > 0) {
                            searchInput.text = ""
                            TaskManager.setSearchQuery("")
                        }
                    }
                },
                BIconButton {
                    iconName: "filter"
                    size: 36
                    iconSize: 17
                    buttonColor: (root.filtersExpanded || root.activeFilterCount > 0)
                                 ? Theme.accent
                                 : Theme.surfaceAlt
                    iconColor: (root.filtersExpanded || root.activeFilterCount > 0)
                               ? "#FFFFFF"
                               : Theme.textPrimary
                    tooltipText: root.activeFilterCount > 0
                                 ? ("Filters (" + root.activeFilterCount + " active)")
                                 : "Filter Tasks"
                    onClicked: root.filtersExpanded = !root.filtersExpanded
                },
                BIconButton {
                    visible: root.hasActiveSubFilters()
                    iconName: "x"
                    size: 36
                    iconSize: 15
                    buttonColor: Theme.surfaceAlt
                    iconColor: Theme.textPrimary
                    tooltipText: "Reset Search & Filters"
                    onClicked: {
                        searchInput.text = ""
                        TaskManager.clearFilters()
                        root.searchExpanded = false
                    }
                },
                BButton {
                    visible: TaskManager.currentView === 4 && TaskManager.logbookCount > 0
                    implicitHeight: 36 + Theme.shadowOffset
                    iconName: "trash"
                    iconSize: 15
                    text: "Clear Logbook"
                    buttonColor: Theme.danger
                    textColor: "#FFFFFF"
                    onClicked: TaskManager.clearLogbook()
                },
                BIconButton {
                    visible: TaskManager.currentView === 3 && TaskManager.selectedProjectId > 0
                    iconName: "edit"
                    size: 36
                    iconSize: 17
                    buttonColor: Theme.surfaceAlt
                    iconColor: Theme.textPrimary
                    tooltipText: "Edit Project"
                    onClicked: {
                        const info = root.findProjectInfo(TaskManager.selectedProjectId)
                        if (info) {
                            root.openEditProjectModal(info.projectId, info.name, info.colorHex)
                        }
                    }
                },
                BIconButton {
                    visible: TaskManager.currentView === 5 && TaskManager.selectedCustomTabId.length > 0
                    iconName: "edit"
                    size: 36
                    iconSize: 17
                    buttonColor: Theme.surfaceAlt
                    iconColor: Theme.textPrimary
                    tooltipText: "Edit Smart View"
                    onClicked: {
                        const tab = root.findCustomTabInfo(TaskManager.selectedCustomTabId)
                        if (tab) {
                            root.openEditCustomTabModal(tab)
                        }
                    }
                }
            ]

            // Active Smart View Rule Summary Strip (makes active criteria crystal clear)
            Flow {
                id: activeSmartViewStrip
                readonly property var activeTab: TaskManager.currentView === 5
                                                 ? root.findCustomTabInfo(TaskManager.selectedCustomTabId)
                                                 : null
                visible: activeTab !== null
                Layout.fillWidth: true
                spacing: 6

                Text {
                    height: 22
                    verticalAlignment: Text.AlignVCenter
                    text: "RULES:"
                    font.family: Theme.fontHeading
                    font.pixelSize: 10
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: Theme.textSecondary
                }

                TaskBadge3D {
                    visible: parent.activeTab !== null && parent.activeTab.priorityFilter >= 0
                    label: parent.activeTab
                           ? (parent.activeTab.priorityFilter === 2 ? "High Priority"
                              : (parent.activeTab.priorityFilter === 1 ? "Medium Priority" : "Low Priority"))
                           : ""
                    badgeColor: parent.activeTab ? root.priorityAccentColor(parent.activeTab.priorityFilter) : Theme.accent
                    badgeHeight: 20
                }

                TaskBadge3D {
                    visible: parent.activeTab !== null && (parent.activeTab.categoryFilter || "").length > 0
                    label: parent.activeTab ? parent.activeTab.categoryFilter : ""
                    badgeColor: parent.activeTab ? root.tagColor(parent.activeTab.categoryFilter) : Theme.plum
                    badgeHeight: 20
                }

                TaskBadge3D {
                    readonly property var pInfo: (parent.activeTab && parent.activeTab.projectId > 0)
                                                 ? root.findProjectInfo(parent.activeTab.projectId)
                                                 : null
                    visible: pInfo !== null
                    label: pInfo ? pInfo.name : ""
                    badgeColor: pInfo ? pInfo.colorHex : Theme.accent
                    badgeHeight: 20
                }

                TaskBadge3D {
                    visible: parent.activeTab !== null && Boolean(parent.activeTab.overdueOnly)
                    iconName: "alert"
                    label: "Overdue Only"
                    badgeColor: Theme.danger
                    badgeHeight: 20
                }
            }

            // On-Demand Collapsible Search Bar & 3D Filter Drawer (hidden by default for clean viewer!)
            ColumnLayout {
                visible: root.searchExpanded || root.filtersExpanded
                Layout.fillWidth: true
                spacing: 8

                BTextInput {
                    id: searchInput
                    visible: root.searchExpanded
                    Layout.fillWidth: true
                    implicitHeight: 38 + Theme.shadowOffset
                    placeholderText: "Search tasks..."
                    onTextEdited: TaskManager.setSearchQuery(text)
                }

                Item {
                    Layout.fillWidth: true
                    clip: true
                    implicitHeight: root.filtersExpanded ? filterDrawerCard.implicitHeight : 0
                    opacity: root.filtersExpanded ? 1.0 : 0.0
                    visible: opacity > 0.01
                    enabled: root.filtersExpanded

                    Behavior on implicitHeight {
                        NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
                    }
                    Behavior on opacity {
                        NumberAnimation { duration: 150; easing.type: Easing.OutQuad }
                    }

                    Rectangle {
                        id: filterDrawerCard
                        anchors.left: parent.left
                        anchors.right: parent.right
                        implicitHeight: filterDrawerCol.implicitHeight + 24
                        radius: Theme.radius
                        color: Theme.surfaceAlt
                        border.width: Theme.borderWidth
                        border.color: Theme.border

                        ColumnLayout {
                            id: filterDrawerCol
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.margins: 12
                            spacing: 8

                            Flow {
                                Layout.fillWidth: true
                                spacing: 6

                                FilterChip {
                                    label: "All Priorities"
                                    active: TaskManager.priorityFilter === -1
                                    onClicked: TaskManager.setPriorityFilter(-1)
                                }
                                FilterChip {
                                    label: "High"
                                    active: TaskManager.priorityFilter === 2
                                    activeColor: Theme.danger
                                    dotColor: Theme.danger
                                    onClicked: TaskManager.setPriorityFilter(TaskManager.priorityFilter === 2 ? -1 : 2)
                                }
                                FilterChip {
                                    label: "Medium"
                                    active: TaskManager.priorityFilter === 1
                                    activeColor: Theme.warning
                                    dotColor: Theme.warning
                                    onClicked: TaskManager.setPriorityFilter(TaskManager.priorityFilter === 1 ? -1 : 1)
                                }
                                FilterChip {
                                    label: "Low"
                                    active: TaskManager.priorityFilter === 0
                                    activeColor: Theme.info
                                    dotColor: Theme.info
                                    onClicked: TaskManager.setPriorityFilter(TaskManager.priorityFilter === 0 ? -1 : 0)
                                }
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 6

                                FilterChip {
                                    label: "All Categories"
                                    active: TaskManager.categoryFilter.length === 0
                                    activeColor: Theme.plum
                                    onClicked: TaskManager.setCategoryFilter("")
                                }

                                Repeater {
                                    model: TaskManager.availableCategories
                                    delegate: FilterChip {
                                        required property string modelData
                                        label: modelData
                                        active: TaskManager.categoryFilter.toLowerCase() === modelData.toLowerCase()
                                        activeColor: root.tagColor(modelData)
                                        onClicked: {
                                            if (active) {
                                                TaskManager.setCategoryFilter("")
                                            } else {
                                                TaskManager.setCategoryFilter(modelData)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: Theme.border
                opacity: 0.16
            }

            // Task Feed ListView
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                ListView {
                    id: taskListView
                    anchors.fill: parent
                    clip: true
                    spacing: 10
                    bottomMargin: 8
                    model: TaskManager.taskProxyModel
                    interactive: !isDragging
                    boundsBehavior: Flickable.StopAtBounds
                    flickableDirection: Flickable.VerticalFlick
                    ScrollBar.vertical: BScrollBar {
                        id: taskScrollBar
                    }

                    // Smooth deterministic mouse-wheel scrolling that strictly respects StopAtBounds
                    WheelHandler {
                        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                        onWheel: (event) => {
                            if (taskListView.isDragging) return
                            const minY = taskListView.originY - taskListView.topMargin
                            const maxY = Math.max(minY, taskListView.originY + taskListView.contentHeight + taskListView.bottomMargin - taskListView.height)
                            if (maxY <= minY) return
                            const step = event.pixelDelta.y !== 0 ? -event.pixelDelta.y : -(event.angleDelta.y / 120.0) * 56
                            taskListView.contentY = Math.max(minY, Math.min(maxY, taskListView.contentY + step))
                            event.accepted = true
                        }
                    }

                    property int dragFromIndex: -1
                    property int dragToIndex: -1
                    property real dragOffsetY: 0
                    property real dragStepHeight: 0
                    property bool dragAnimating: false
                    readonly property bool isDragging: dragFromIndex >= 0

                    function computeDropIndex(pointerYInView) {
                        const contentPosY = pointerYInView + taskListView.contentY
                        let target = taskListView.count - 1
                        for (let i = 0; i < taskListView.count; ++i) {
                            const item = taskListView.itemAtIndex(i)
                            if (!item) continue
                            const midY = item.y + item.height * 0.5
                            if (contentPosY < midY) {
                                target = i
                                break
                            }
                        }
                        return Math.max(0, Math.min(taskListView.count - 1, target))
                    }

                    delegate: Item {
                        id: taskRowWrapper
                        width: Math.max(0, ListView.view.width - (taskScrollBar.visible ? 16 : 0))
                        height: taskCardFace.implicitHeight + 3
                        z: isBeingDragged ? 100 : 0

                        required property int index
                        required property int taskId
                        required property int projectId
                        required property string title
                        required property string description
                        required property int priority
                        required property string priorityText
                        required property string categoryTag
                        required property string colorHex
                        required property string scheduledDateDisplay
                        required property string dueDateDisplay
                        required property bool isCompleted
                        required property bool isOverdue
                        required property int subtaskCount
                        required property int completedSubtaskCount
                        required property int recurrenceRule
                        required property string recurrenceText
                        required property int estimatedMinutes
                        required property int focusedMinutes
                        required property int linkedNoteId
                        required property var linkedNoteIds

                        readonly property bool isFocusing: TaskManager.focusTaskId === taskId
                        readonly property var resolvedNotes: root.resolveLinkedNotes(linkedNoteIds)

                        readonly property bool isSelected: TaskManager.selectedTaskId === taskId
                        readonly property bool isSettingsTarget: isSelected && root.inspectorOpen
                        readonly property bool isBeingDragged: taskListView.dragFromIndex === index
                        // Live push-aside offset: neighboring cards smoothly glide out of the way!
                        readonly property real displacedShiftY: {
                            if (!taskListView.isDragging || isBeingDragged) return 0
                            const from = taskListView.dragFromIndex
                            const to = taskListView.dragToIndex
                            if (from < to && index > from && index <= to) {
                                return -taskListView.dragStepHeight
                            }
                            if (from > to && index >= to && index < from) {
                                return taskListView.dragStepHeight
                            }
                            return 0
                        }
                        readonly property var projInfo: root.findProjectInfo(projectId)
                        readonly property bool hasCustomColor: colorHex.length > 0
                        readonly property color baseCardColor: root.subtleCardColor(colorHex)
                        readonly property color hoverCardColor: Qt.darker(baseCardColor, Theme.isDarkMode ? 0.92 : 1.03)
                        readonly property color barAccentColor: (subtaskCount > 0 && completedSubtaskCount === subtaskCount)
                                                                ? Theme.success
                                                                : (hasCustomColor ? colorHex : Theme.accent)
                        readonly property bool hasMetadata: priority === 2
                                                            || (categoryTag.length > 0 && categoryTag !== "General")
                                                            || (projInfo !== null && TaskManager.currentView !== 3)
                                                            || scheduledDateDisplay.length > 0
                                                            || dueDateDisplay.length > 0
                                                            || subtaskCount > 0
                                                            || recurrenceRule > 0
                                                            || estimatedMinutes > 0
                                                            || focusedMinutes > 0
                                                            || resolvedNotes.length > 0

                        // Visual Card Group: dragged card lifts cleanly in-bounds; neighbors smoothly slide aside
                        Item {
                            id: draggableCardGroup
                            width: parent.width
                            height: parent.height
                            y: taskRowWrapper.isBeingDragged ? taskListView.dragOffsetY : 0
                            opacity: taskRowWrapper.isBeingDragged ? 0.96 : 1.0

                            transform: Translate {
                                y: taskRowWrapper.displacedShiftY

                                Behavior on y {
                                    enabled: taskListView.dragAnimating
                                    NumberAnimation { duration: 190; easing.type: Easing.OutCubic }
                                }
                            }

                            Behavior on opacity { NumberAnimation { duration: 120 } }

                        // Solid Full-Opacity 3D Ink Shadow Base (stays strictly within width bounds)
                        Rectangle {
                            x: 3
                            y: taskRowWrapper.isBeingDragged ? 6 : 3
                            width: Math.max(0, taskRowWrapper.width - 3)
                            height: taskCardFace.height
                            radius: Theme.radius
                            color: Theme.shadowInk

                            Behavior on y { NumberAnimation { duration: 130; easing.type: Easing.OutCubic } }
                        }

                        // Clean Full-Border Paper & Ink Task Card
                        Rectangle {
                            id: taskCardFace
                            width: Math.max(0, taskRowWrapper.width - 3)
                            implicitHeight: taskCardCol.implicitHeight + 28
                            height: implicitHeight
                            radius: Theme.radius
                            color: taskHover.hovered ? taskRowWrapper.hoverCardColor : taskRowWrapper.baseCardColor
                            border.width: Theme.borderWidth
                            border.color: taskRowWrapper.isBeingDragged
                                          ? Theme.accent
                                          : (Theme.isDarkMode ? "#0B0C0E" : Theme.border)

                            Behavior on color { ColorAnimation { duration: 140; easing.type: Easing.OutQuad } }
                            Behavior on border.color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }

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
                                opacity: taskHover.hovered ? 0.20 : 0.12
                                Behavior on opacity { NumberAnimation { duration: 120 } }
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
                                opacity: taskHover.hovered ? 0.12 : 0.07
                                Behavior on opacity { NumberAnimation { duration: 120 } }
                            }

                            HoverHandler {
                                id: taskHover
                            }

                            ColumnLayout {
                                id: taskCardCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.leftMargin: 16
                                anchors.rightMargin: 16
                                anchors.topMargin: 14
                                anchors.bottomMargin: 14
                                spacing: 0

                                // Top Main Row: Checkbox + Title + Settings button
                                Item {
                                    Layout.fillWidth: true
                                    implicitHeight: mainHeaderCol.implicitHeight

                                    MouseArea {
                                        id: headerDragArea
                                        anchors.fill: parent
                                        cursorShape: taskRowWrapper.isBeingDragged ? Qt.ClosedHandCursor : Qt.PointingHandCursor
                                        preventStealing: true

                                        property real pressYInView: 0
                                        property bool draggingActive: false

                                        onPressed: (mouse) => {
                                            const pt = mapToItem(taskListView, mouse.x, mouse.y)
                                            pressYInView = pt.y
                                            draggingActive = false
                                        }

                                        onPositionChanged: (mouse) => {
                                            if (TaskManager.currentView === 4 || taskListView.count < 2) return
                                            const pt = mapToItem(taskListView, mouse.x, mouse.y)
                                            const delta = pt.y - pressYInView
                                            if (!draggingActive && Math.abs(delta) > 8) {
                                                draggingActive = true
                                                taskListView.dragAnimating = true
                                                taskListView.dragStepHeight = taskRowWrapper.height + taskListView.spacing
                                                taskListView.dragFromIndex = taskRowWrapper.index
                                                taskListView.dragToIndex = taskRowWrapper.index
                                            }
                                            if (draggingActive) {
                                                const minOffset = taskListView.contentY - taskRowWrapper.y
                                                const maxBottom = taskListView.contentY + Math.min(taskListView.height, Math.max(taskListView.contentHeight, taskRowWrapper.y + taskRowWrapper.height))
                                                const maxOffset = Math.max(minOffset, maxBottom - (taskRowWrapper.y + taskRowWrapper.height) - 3)
                                                taskListView.dragOffsetY = Math.max(minOffset, Math.min(maxOffset, delta))
                                                const clampedPtrY = Math.max(0, Math.min(taskListView.height, pt.y))
                                                taskListView.dragToIndex = taskListView.computeDropIndex(clampedPtrY)
                                            }
                                        }

                                        onReleased: {
                                            if (draggingActive) {
                                                const fromIdx = taskListView.dragFromIndex
                                                const toIdx = taskListView.dragToIndex
                                                draggingActive = false
                                                // Disable shift Behavior BEFORE clearing drag state so neighbors don't twitch back
                                                taskListView.dragAnimating = false
                                                taskListView.dragFromIndex = -1
                                                taskListView.dragToIndex = -1
                                                taskListView.dragOffsetY = 0
                                                taskListView.dragStepHeight = 0
                                                if (fromIdx >= 0 && toIdx >= 0 && fromIdx !== toIdx) {
                                                    TaskManager.reorderVisibleTask(fromIdx, toIdx)
                                                }
                                            } else {
                                                root.forceActiveFocus()
                                                if (taskRowWrapper.isSelected && !root.inspectorOpen) {
                                                    TaskManager.selectTask(0)
                                                } else {
                                                    TaskManager.selectTask(taskRowWrapper.taskId)
                                                }
                                            }
                                        }

                                        onCanceled: {
                                            draggingActive = false
                                            taskListView.dragAnimating = false
                                            taskListView.dragFromIndex = -1
                                            taskListView.dragToIndex = -1
                                            taskListView.dragOffsetY = 0
                                            taskListView.dragStepHeight = 0
                                        }
                                    }

                                    ColumnLayout {
                                        id: mainHeaderCol
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        spacing: 8

                                        RowLayout {
                                            Layout.fillWidth: true
                                            Layout.minimumHeight: 33
                                            spacing: 10

                                            // Tactile Checkbox aligned with Title
                                            Rectangle {
                                                id: checkBox
                                                Layout.alignment: Qt.AlignVCenter
                                                Layout.preferredWidth: 22
                                                Layout.preferredHeight: 22
                                                radius: 5
                                                color: taskRowWrapper.isCompleted
                                                       ? Theme.success
                                                       : (checkHover.hovered
                                                          ? Qt.tint(Theme.surface, Qt.alpha(root.priorityAccentColor(taskRowWrapper.priority), 0.22))
                                                          : Theme.surface)
                                                border.width: Theme.borderWidth
                                                border.color: taskRowWrapper.isCompleted
                                                              ? Theme.border
                                                              : root.priorityAccentColor(taskRowWrapper.priority)

                                                Behavior on color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }

                                                BIcon {
                                                    anchors.centerIn: parent
                                                    visible: taskRowWrapper.isCompleted
                                                    name: "check"
                                                    size: 13
                                                    color: "#FFFFFF"
                                                }

                                                HoverHandler {
                                                    id: checkHover
                                                    cursorShape: Qt.PointingHandCursor
                                                }

                                                MouseArea {
                                                    anchors.fill: parent
                                                    anchors.margins: -4
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: TaskManager.toggleTaskCompleted(taskRowWrapper.taskId)
                                                }
                                            }

                                            Text {
                                                Layout.fillWidth: true
                                                Layout.alignment: Qt.AlignVCenter
                                                text: taskRowWrapper.title
                                                wrapMode: Text.WordWrap
                                                maximumLineCount: 2
                                                elide: Text.ElideRight
                                                font.family: Theme.fontHeading
                                                font.pixelSize: 15
                                                font.bold: !taskRowWrapper.isCompleted
                                                font.strikeout: taskRowWrapper.isCompleted
                                                color: taskRowWrapper.isCompleted ? Theme.textSecondary : Theme.textPrimary
                                            }

                                            // Quick Focus Timer Trigger (launches Focus split-screen on this task!)
                                            // Linked Note(s) Quick-Open Action Button (right beside Focus & Settings!)
                                            BIconButton {
                                                visible: taskRowWrapper.resolvedNotes.length > 0
                                                Layout.alignment: Qt.AlignVCenter
                                                iconName: "notes"
                                                size: 30
                                                iconSize: 16
                                                buttonColor: Theme.surface
                                                hoverButtonColor: Theme.accent
                                                iconColor: Theme.textPrimary
                                                hoverIconColor: "#FFFFFF"
                                                tooltipText: taskRowWrapper.resolvedNotes.length === 1
                                                             ? ("Open Note: " + taskRowWrapper.resolvedNotes[0].title)
                                                             : ("Open Linked Notes (" + taskRowWrapper.resolvedNotes.length + ")")
                                                onClicked: root.openTaskLinkedNotes(taskRowWrapper.title, taskRowWrapper.resolvedNotes)
                                            }

                                            BIconButton {
                                                visible: !taskRowWrapper.isCompleted && taskRowWrapper.isFocusing
                                                Layout.alignment: Qt.AlignVCenter
                                                iconName: "stop"
                                                size: 30
                                                iconSize: 16
                                                buttonColor: Theme.surface
                                                hoverButtonColor: Theme.danger
                                                iconColor: Theme.dangerText
                                                hoverIconColor: "#FFFFFF"
                                                tooltipText: "Stop & Reset Focus Timer"
                                                onClicked: {
                                                    TaskManager.stopFocusSession(true)
                                                    focusScreen.resetRest()
                                                }
                                            }

                                            BIconButton {
                                                visible: !taskRowWrapper.isCompleted
                                                Layout.alignment: Qt.AlignVCenter
                                                iconName: taskRowWrapper.isFocusing ? "coffee" : "play"
                                                size: 30
                                                iconSize: 13
                                                buttonColor: taskRowWrapper.isFocusing ? Theme.accent : Theme.surface
                                                iconColor: taskRowWrapper.isFocusing ? "#FFFFFF" : Theme.textPrimary
                                                tooltipText: taskRowWrapper.isFocusing
                                                             ? "Open Focus Timer"
                                                             : "Start Focus Session"
                                                onClicked: {
                                                    if (!taskRowWrapper.isFocusing) {
                                                        TaskManager.startFocusSession(taskRowWrapper.taskId)
                                                    }
                                                    root.focusScreenOpen = true
                                                }
                                            }

                                            // Always-present crisp Settings button (no layout jump on hover!)
                                            BIconButton {
                                                Layout.alignment: Qt.AlignVCenter
                                                iconName: "settings"
                                                size: 30
                                                iconSize: 15
                                                buttonColor: taskRowWrapper.isSettingsTarget ? Theme.accent : Theme.surface
                                                iconColor: taskRowWrapper.isSettingsTarget ? "#FFFFFF" : Theme.textPrimary
                                                tooltipText: "Task Settings"
                                                onClicked: root.openTaskSettings(taskRowWrapper.taskId)
                                            }
                                        }

                                        // Metadata Row cleanly indented under the title (with Beacon 3D badges!)
                                        Flow {
                                            visible: taskRowWrapper.hasMetadata
                                            Layout.fillWidth: true
                                            Layout.leftMargin: 32
                                            spacing: 8

                                            TaskBadge3D {
                                                visible: taskRowWrapper.priority === 2 && !taskRowWrapper.isCompleted
                                                label: "HIGH"
                                                badgeColor: Theme.danger
                                                badgeHeight: 20
                                            }

                                            RowLayout {
                                                visible: taskRowWrapper.projInfo !== null && TaskManager.currentView !== 3
                                                spacing: 5
                                                height: 22

                                                Rectangle {
                                                    Layout.preferredWidth: 9
                                                    Layout.preferredHeight: 9
                                                    radius: 2
                                                    color: taskRowWrapper.projInfo ? taskRowWrapper.projInfo.colorHex : Theme.accent
                                                    border.width: 1
                                                    border.color: Theme.border
                                                }

                                                Text {
                                                    text: taskRowWrapper.projInfo ? taskRowWrapper.projInfo.name : ""
                                                    font.family: Theme.fontBody
                                                    font.pixelSize: 12
                                                    font.bold: true
                                                    color: Theme.textPrimary
                                                }
                                            }

                                            RowLayout {
                                                visible: taskRowWrapper.scheduledDateDisplay.length > 0
                                                spacing: 4
                                                height: 22

                                                BIcon {
                                                    name: "calendar"
                                                    size: 12
                                                    color: Theme.infoText
                                                }

                                                Text {
                                                    text: taskRowWrapper.scheduledDateDisplay
                                                    font.family: Theme.fontMono
                                                    font.pixelSize: 11
                                                    font.bold: true
                                                    color: Theme.infoText
                                                }
                                            }

                                            TaskBadge3D {
                                                visible: taskRowWrapper.dueDateDisplay.length > 0
                                                iconName: taskRowWrapper.isOverdue ? "alert" : "target"
                                                label: "Due " + taskRowWrapper.dueDateDisplay
                                                badgeColor: taskRowWrapper.isOverdue ? Theme.danger : Theme.warning
                                                useMono: true
                                                badgeHeight: 20
                                            }

                                            TaskBadge3D {
                                                visible: taskRowWrapper.categoryTag.length > 0 && taskRowWrapper.categoryTag !== "General"
                                                label: taskRowWrapper.categoryTag
                                                badgeColor: root.tagColor(taskRowWrapper.categoryTag)
                                                badgeHeight: 20
                                            }

                                            TaskBadge3D {
                                                visible: taskRowWrapper.subtaskCount > 0
                                                iconName: "check"
                                                label: taskRowWrapper.completedSubtaskCount + "/" + taskRowWrapper.subtaskCount
                                                badgeColor: taskRowWrapper.completedSubtaskCount === taskRowWrapper.subtaskCount
                                                            ? Theme.success
                                                            : Theme.slate
                                                useMono: true
                                                badgeHeight: 20
                                            }

                                            TaskBadge3D {
                                                visible: taskRowWrapper.recurrenceRule > 0
                                                iconName: "repeat"
                                                label: taskRowWrapper.recurrenceText
                                                badgeColor: Theme.info
                                                badgeHeight: 20
                                            }

                                            TaskBadge3D {
                                                visible: taskRowWrapper.estimatedMinutes > 0 || taskRowWrapper.focusedMinutes > 0
                                                iconName: "clock"
                                                label: {
                                                    if (taskRowWrapper.focusedMinutes > 0 && taskRowWrapper.estimatedMinutes > 0) {
                                                        return taskRowWrapper.focusedMinutes + "/" + taskRowWrapper.estimatedMinutes + "m"
                                                    }
                                                    if (taskRowWrapper.focusedMinutes > 0) {
                                                        return root.formatMinutesLabel(taskRowWrapper.focusedMinutes) + " logged"
                                                    }
                                                    return "~" + root.formatMinutesLabel(taskRowWrapper.estimatedMinutes)
                                                }
                                                badgeColor: (taskRowWrapper.estimatedMinutes > 0
                                                             && taskRowWrapper.focusedMinutes >= taskRowWrapper.estimatedMinutes)
                                                            ? Theme.success
                                                            : Theme.slate
                                                useMono: true
                                                badgeHeight: 20
                                            }

                                            TaskBadge3D {
                                                visible: taskRowWrapper.resolvedNotes.length > 0
                                                iconName: "notes"
                                                label: taskRowWrapper.resolvedNotes.length === 1
                                                       ? taskRowWrapper.resolvedNotes[0].title
                                                       : (taskRowWrapper.resolvedNotes.length + " Notes")
                                                badgeColor: Theme.plum
                                                badgeHeight: 20
                                            }
                                        }
                                    }
                                }

                                // Smooth Animated Expandable Section: Notes + Beacon 3D Progress Bar + Checklist
                                Item {
                                    Layout.fillWidth: true
                                    Layout.leftMargin: 32
                                    clip: true
                                    implicitHeight: taskRowWrapper.isSelected ? (expandedCol.implicitHeight + 14) : 0
                                    opacity: taskRowWrapper.isSelected ? 1.0 : 0.0
                                    visible: opacity > 0.01
                                    enabled: taskRowWrapper.isSelected

                                    Behavior on implicitHeight {
                                        NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
                                    }
                                    Behavior on opacity {
                                        NumberAnimation { duration: 150; easing.type: Easing.OutQuad }
                                    }

                                    ColumnLayout {
                                        id: expandedCol
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.topMargin: 12
                                        spacing: 10

                                    Rectangle {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 1
                                        color: Theme.border
                                        opacity: 0.16
                                    }

                                    // Optional Notes preview
                                    Text {
                                        visible: taskRowWrapper.description.trim().length > 0
                                        Layout.fillWidth: true
                                        text: taskRowWrapper.description
                                        wrapMode: Text.WordWrap
                                        font.family: Theme.fontBody
                                        font.pixelSize: 13
                                        color: Theme.textSecondary
                                    }

                                    // Authentic Beacon 3D Bar Graph Progress (24px tall, 3px shadow, 3D % badge!)
                                    RowLayout {
                                        visible: taskRowWrapper.subtaskCount > 0
                                        Layout.fillWidth: true
                                        spacing: 10

                                        Text {
                                            text: "SUBTASKS"
                                            font.family: Theme.fontHeading
                                            font.pixelSize: 10
                                            font.bold: true
                                            font.letterSpacing: 0.9
                                            color: Theme.textSecondary
                                            Layout.alignment: Qt.AlignVCenter
                                        }

                                        ProgressBar3D {
                                            Layout.fillWidth: true
                                            Layout.alignment: Qt.AlignVCenter
                                            barHeight: 21
                                            ratio: taskRowWrapper.subtaskCount > 0
                                                   ? (taskRowWrapper.completedSubtaskCount / taskRowWrapper.subtaskCount)
                                                   : 0.0
                                            fillColor: taskRowWrapper.barAccentColor
                                            trackColor: Theme.surface
                                        }

                                        TaskBadge3D {
                                            Layout.alignment: Qt.AlignVCenter
                                            iconName: taskRowWrapper.completedSubtaskCount === taskRowWrapper.subtaskCount ? "check" : ""
                                            label: taskRowWrapper.completedSubtaskCount + "/" + taskRowWrapper.subtaskCount
                                            badgeColor: taskRowWrapper.barAccentColor
                                            useMono: true
                                            badgeHeight: 21
                                        }
                                    }

                                    // Clean Borderless Inline Subtask Rows
                                    ColumnLayout {
                                        visible: taskRowWrapper.subtaskCount > 0
                                        Layout.fillWidth: true
                                        spacing: 2

                                        Repeater {
                                            model: taskRowWrapper.isSelected ? TaskManager.subtaskListModel : null
                                            delegate: Rectangle {
                                                id: subDelegate
                                                Layout.fillWidth: true
                                                implicitHeight: Math.max(30, subTitleText.implicitHeight + 8)
                                                radius: Theme.radius
                                                color: subHover.hovered
                                                       ? Qt.alpha(Theme.border, Theme.isDarkMode ? 0.18 : 0.07)
                                                       : "transparent"

                                                Behavior on color { ColorAnimation { duration: 165; easing.type: Easing.OutCubic } }

                                                required property int subtaskId
                                                required property string title
                                                required property bool isCompleted

                                                HoverHandler {
                                                    id: subHover
                                                    cursorShape: Qt.PointingHandCursor
                                                }

                                                TapHandler {
                                                    onTapped: {
                                                        TaskManager.toggleSubtask(subDelegate.subtaskId)
                                                        root.refreshInspector(false)
                                                    }
                                                }

                                                RowLayout {
                                                    anchors.fill: parent
                                                    anchors.leftMargin: 4
                                                    anchors.rightMargin: 4
                                                    spacing: 10

                                                    Rectangle {
                                                        Layout.alignment: Qt.AlignVCenter
                                                        Layout.preferredWidth: 17
                                                        Layout.preferredHeight: 17
                                                        radius: 4
                                                        color: subDelegate.isCompleted ? Theme.success : Theme.surface
                                                        border.width: Theme.borderWidth
                                                        border.color: Theme.border

                                                        Behavior on color { ColorAnimation { duration: 165; easing.type: Easing.OutCubic } }

                                                        BIcon {
                                                            anchors.centerIn: parent
                                                            visible: subDelegate.isCompleted
                                                            name: "check"
                                                            size: 10
                                                            color: "#FFFFFF"
                                                        }
                                                    }

                                                    Text {
                                                        id: subTitleText
                                                        Layout.fillWidth: true
                                                        Layout.alignment: Qt.AlignVCenter
                                                        text: subDelegate.title
                                                        wrapMode: Text.WordWrap
                                                        font.family: Theme.fontBody
                                                        font.pixelSize: 13
                                                        font.strikeout: subDelegate.isCompleted
                                                        color: subDelegate.isCompleted ? Theme.textSecondary : Theme.textPrimary
                                                    }

                                                    Rectangle {
                                                        Layout.alignment: Qt.AlignVCenter
                                                        Layout.preferredWidth: 22
                                                        Layout.preferredHeight: 22
                                                        radius: 4
                                                        opacity: subHover.hovered ? 1.0 : 0.0
                                                        visible: opacity > 0.01
                                                        color: subDelHover.hovered ? Theme.danger : "transparent"

                                                        Behavior on opacity { NumberAnimation { duration: 110 } }
                                                        Behavior on color { ColorAnimation { duration: 165; easing.type: Easing.OutCubic } }

                                                        BIcon {
                                                            anchors.centerIn: parent
                                                            name: "x"
                                                            size: 10
                                                            color: subDelHover.hovered ? "#FFFFFF" : Theme.textSecondary
                                                        }

                                                        HoverHandler {
                                                            id: subDelHover
                                                            cursorShape: Qt.PointingHandCursor
                                                        }

                                                        MouseArea {
                                                            anchors.fill: parent
                                                            cursorShape: Qt.PointingHandCursor
                                                            onClicked: {
                                                                TaskManager.deleteSubtask(subDelegate.subtaskId)
                                                                root.refreshInspector(false)
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }

                                    // Clean Inline Subtask Quick-Add
                                    Rectangle {
                                        Layout.fillWidth: true
                                        implicitHeight: 34
                                        radius: Theme.radius
                                        color: Theme.surface
                                        border.width: Theme.borderWidth
                                        border.color: inlineSubtaskField.activeFocus ? Theme.accent : Theme.border

                                        Behavior on border.color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 10
                                            anchors.rightMargin: 6
                                            spacing: 8

                                            BIcon {
                                                name: "plus"
                                                size: 13
                                                color: inlineSubtaskField.activeFocus ? Theme.accent : Theme.textSecondary
                                            }

                                            TextField {
                                                id: inlineSubtaskField
                                                Layout.fillWidth: true
                                                Layout.fillHeight: true
                                                verticalAlignment: TextInput.AlignVCenter
                                                placeholderText: "Add a subtask..."
                                                placeholderTextColor: Theme.textSecondary
                                                color: Theme.textPrimary
                                                font.family: Theme.fontBody
                                                font.pixelSize: 13
                                                background: null
                                                selectByMouse: true
                                                onAccepted: {
                                                    const trimmed = text.trim()
                                                    if (trimmed.length === 0) return
                                                    if (TaskManager.createSubtask(taskRowWrapper.taskId, trimmed) > 0) {
                                                        text = ""
                                                        root.refreshInspector(false)
                                                    }
                                                }
                                            }

                                            Rectangle {
                                                visible: inlineSubtaskField.text.trim().length > 0
                                                implicitWidth: addSubLabel.implicitWidth + 14
                                                implicitHeight: 22
                                                radius: 4
                                                color: addSubHover.hovered ? Qt.darker(Theme.accent, 1.08) : Theme.accent
                                                border.width: 1
                                                border.color: Theme.border

                                                Text {
                                                    id: addSubLabel
                                                    anchors.centerIn: parent
                                                    text: "Add"
                                                    font.family: Theme.fontBody
                                                    font.pixelSize: 11
                                                    font.bold: true
                                                    color: "#FFFFFF"
                                                }

                                                HoverHandler {
                                                    id: addSubHover
                                                    cursorShape: Qt.PointingHandCursor
                                                }

                                                MouseArea {
                                                    anchors.fill: parent
                                                    cursorShape: Qt.PointingHandCursor
                                                    onClicked: {
                                                        const trimmed = inlineSubtaskField.text.trim()
                                                        if (trimmed.length === 0) return
                                                        if (TaskManager.createSubtask(taskRowWrapper.taskId, trimmed) > 0) {
                                                            inlineSubtaskField.text = ""
                                                            root.refreshInspector(false)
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
                        }
                    }
                }

                // Contextual Empty State
                ColumnLayout {
                    anchors.centerIn: parent
                    visible: taskListView.count === 0
                    spacing: 10

                    BIcon {
                        name: root.hasActiveSubFilters()
                              ? "search"
                              : (TaskManager.currentView === 4 ? "check" : "star")
                        size: 38
                        color: Theme.textSecondary
                        Layout.alignment: Qt.AlignHCenter
                    }

                    Text {
                        text: root.hasActiveSubFilters()
                              ? "No Matching Tasks"
                              : (TaskManager.currentView === 4
                                 ? "Logbook is Empty"
                                 : "All Clear in " + root.currentViewTitle())
                        font.family: Theme.fontHeading
                        font.pixelSize: 16
                        font.bold: true
                        color: Theme.textPrimary
                        Layout.alignment: Qt.AlignHCenter
                    }

                    Text {
                        text: root.hasActiveSubFilters()
                              ? "Try adjusting your search or active filters"
                              : (TaskManager.currentView === 4
                                 ? "Completed tasks will appear here"
                                 : "Click + or press Ctrl+N to create a task")
                        font.family: Theme.fontBody
                        font.pixelSize: 13
                        color: Theme.textSecondary
                        Layout.alignment: Qt.AlignHCenter
                    }

                    BButton {
                        visible: root.hasActiveSubFilters()
                        text: "Clear Filters"
                        buttonColor: Theme.surfaceAlt
                        textColor: Theme.textPrimary
                        Layout.alignment: Qt.AlignHCenter
                        Layout.topMargin: 4
                        onClicked: {
                            searchInput.text = ""
                            TaskManager.clearFilters()
                        }
                    }
                }
            }
        }

        // ============================================================
        // PANE 3: On-Demand Task Settings Drawer (hidden until opened!)
        // ============================================================
        BCard {
            id: settingsDrawer
            visible: root.inspectorOpen && TaskManager.selectedTaskId > 0
            title: "Task Settings"
            Layout.fillHeight: true
            Layout.fillWidth: false
            Layout.minimumWidth: 295
            Layout.maximumWidth: 365
            Layout.preferredWidth: Math.max(305, Math.min(350, root.width * 0.29))

            headerItem: [
                BIconButton {
                    iconName: "trash"
                    size: 30
                    iconSize: 15
                    buttonColor: Theme.danger
                    iconColor: "#FFFFFF"
                    tooltipText: "Delete Task"
                    onClicked: {
                        TaskManager.deleteTask(TaskManager.selectedTaskId)
                        root.inspectorOpen = false
                    }
                },
                BIconButton {
                    iconName: "x"
                    size: 30
                    iconSize: 13
                    buttonColor: Theme.surfaceAlt
                    iconColor: Theme.textPrimary
                    tooltipText: "Close Settings"
                    onClicked: root.inspectorOpen = false
                }
            ]

            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                ScrollBar.vertical: BScrollBar {}

                ColumnLayout {
                    width: parent.width
                    spacing: 12

                    // Title & Notes
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        BTextInput {
                            id: inspectorTitleField
                            Layout.fillWidth: true
                            placeholderText: "Task title..."
                            onTextEdited: TaskManager.updateTaskTitle(TaskManager.selectedTaskId, text)
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 88
                            radius: Theme.radius
                            color: Theme.surface
                            border.width: Theme.borderWidth
                            border.color: inspectorDescArea.activeFocus ? Theme.accent : Theme.border

                            Behavior on border.color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }

                            ScrollView {
                                anchors.fill: parent
                                anchors.margins: 8
                                clip: true
                                ScrollBar.vertical: BScrollBar {}

                                TextArea {
                                    id: inspectorDescArea
                                    wrapMode: TextArea.Wrap
                                    color: Theme.textPrimary
                                    font.family: Theme.fontBody
                                    font.pixelSize: 13
                                    selectionColor: Theme.accent
                                    selectedTextColor: "#FFFFFF"
                                    background: null
                                    placeholderText: "Notes..."
                                    placeholderTextColor: Theme.textSecondary
                                    onTextEdited: TaskManager.updateTaskDescription(TaskManager.selectedTaskId, text)
                                }
                            }
                        }
                    }

                    // Schedule & Deadline
                    InspectorSection {
                        heading: "SCHEDULE & DEADLINE"
                        trailingText: root.selectedTask.isOverdue ? "OVERDUE" : ""
                        headingColor: root.selectedTask.isOverdue ? Theme.dangerText : Theme.textSecondary

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Text {
                                text: "When"
                                font.family: Theme.fontBody
                                font.pixelSize: 12
                                font.bold: true
                                color: Theme.textPrimary
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 5

                                FilterChip {
                                    label: "Today"
                                    active: (root.selectedTask.scheduledDate || "") === root.isoDateOffset(0)
                                    activeColor: Theme.info
                                    onClicked: {
                                        const d = root.isoDateOffset(0)
                                        TaskManager.updateTaskScheduledDate(TaskManager.selectedTaskId, d)
                                        scheduledDateField.text = d
                                        root.refreshInspector(false)
                                    }
                                }
                                FilterChip {
                                    label: "Tmrw"
                                    active: (root.selectedTask.scheduledDate || "") === root.isoDateOffset(1)
                                    activeColor: Theme.info
                                    onClicked: {
                                        const d = root.isoDateOffset(1)
                                        TaskManager.updateTaskScheduledDate(TaskManager.selectedTaskId, d)
                                        scheduledDateField.text = d
                                        root.refreshInspector(false)
                                    }
                                }
                                FilterChip {
                                    label: "+7d"
                                    active: (root.selectedTask.scheduledDate || "") === root.isoDateOffset(7)
                                    activeColor: Theme.info
                                    onClicked: {
                                        const d = root.isoDateOffset(7)
                                        TaskManager.updateTaskScheduledDate(TaskManager.selectedTaskId, d)
                                        scheduledDateField.text = d
                                        root.refreshInspector(false)
                                    }
                                }
                                FilterChip {
                                    visible: (root.selectedTask.scheduledDate || "").length > 0
                                    label: "Clear"
                                    onClicked: {
                                        TaskManager.updateTaskScheduledDate(TaskManager.selectedTaskId, "")
                                        scheduledDateField.text = ""
                                        root.refreshInspector(false)
                                    }
                                }
                            }

                            BTextInput {
                                id: scheduledDateField
                                Layout.fillWidth: true
                                implicitHeight: 34 + Theme.shadowOffset
                                placeholderText: "YYYY-MM-DD"
                                onEditingFinished: {
                                    TaskManager.updateTaskScheduledDate(TaskManager.selectedTaskId, text)
                                    root.refreshInspector(false)
                                }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            height: 1
                            color: Theme.border
                            opacity: 0.14
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Text {
                                text: "Deadline"
                                font.family: Theme.fontBody
                                font.pixelSize: 12
                                font.bold: true
                                color: root.selectedTask.isOverdue ? Theme.dangerText : Theme.textPrimary
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 5

                                FilterChip {
                                    label: "Today"
                                    active: (root.selectedTask.dueDate || "") === root.isoDateOffset(0)
                                    activeColor: Theme.warning
                                    onClicked: {
                                        const d = root.isoDateOffset(0)
                                        TaskManager.updateTaskDueDate(TaskManager.selectedTaskId, d)
                                        dueDateField.text = d
                                        root.refreshInspector(false)
                                    }
                                }
                                FilterChip {
                                    label: "Tmrw"
                                    active: (root.selectedTask.dueDate || "") === root.isoDateOffset(1)
                                    activeColor: Theme.warning
                                    onClicked: {
                                        const d = root.isoDateOffset(1)
                                        TaskManager.updateTaskDueDate(TaskManager.selectedTaskId, d)
                                        dueDateField.text = d
                                        root.refreshInspector(false)
                                    }
                                }
                                FilterChip {
                                    label: "+7d"
                                    active: (root.selectedTask.dueDate || "") === root.isoDateOffset(7)
                                    activeColor: Theme.warning
                                    onClicked: {
                                        const d = root.isoDateOffset(7)
                                        TaskManager.updateTaskDueDate(TaskManager.selectedTaskId, d)
                                        dueDateField.text = d
                                        root.refreshInspector(false)
                                    }
                                }
                                FilterChip {
                                    visible: (root.selectedTask.dueDate || "").length > 0
                                    label: "Clear"
                                    onClicked: {
                                        TaskManager.updateTaskDueDate(TaskManager.selectedTaskId, "")
                                        dueDateField.text = ""
                                        root.refreshInspector(false)
                                    }
                                }
                            }

                            BTextInput {
                                id: dueDateField
                                Layout.fillWidth: true
                                implicitHeight: 34 + Theme.shadowOffset
                                placeholderText: "YYYY-MM-DD"
                                onEditingFinished: {
                                    TaskManager.updateTaskDueDate(TaskManager.selectedTaskId, text)
                                    root.refreshInspector(false)
                                }
                            }
                        }
                    }

                    // Priority, Category & Project
                    InspectorSection {
                        heading: "ORGANIZATION"

                        // Segmented 3D Priority Control
                        Item {
                            Layout.fillWidth: true
                            implicitHeight: 34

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
                                color: Theme.surface
                                border.width: Theme.borderWidth
                                border.color: Theme.border
                                clip: true

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.margins: Theme.borderWidth
                                    spacing: 0

                                    Repeater {
                                        model: [
                                            { label: "Low", value: 0, accent: Theme.info },
                                            { label: "Medium", value: 1, accent: Theme.warning },
                                            { label: "High", value: 2, accent: Theme.danger }
                                        ]

                                        delegate: Rectangle {
                                            id: priSeg
                                            required property var modelData
                                            required property int index
                                            readonly property bool isCurrent: (root.selectedTask.priority ?? 1) === modelData.value

                                            Layout.fillWidth: true
                                            Layout.fillHeight: true
                                            color: isCurrent
                                                   ? modelData.accent
                                                   : (segHover.hovered ? Theme.surfaceAlt : "transparent")

                                            Behavior on color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }

                                            HoverHandler {
                                                id: segHover
                                                cursorShape: Qt.PointingHandCursor
                                            }

                                            TapHandler {
                                                onTapped: {
                                                    TaskManager.updateTaskPriority(TaskManager.selectedTaskId, priSeg.modelData.value)
                                                    root.refreshInspector(false)
                                                }
                                            }

                                            Rectangle {
                                                visible: priSeg.index > 0
                                                anchors.left: parent.left
                                                anchors.top: parent.top
                                                anchors.bottom: parent.bottom
                                                width: Theme.borderWidth
                                                color: Theme.border
                                            }

                                            Text {
                                                anchors.centerIn: parent
                                                text: priSeg.modelData.label
                                                font.family: Theme.fontBody
                                                font.pixelSize: 12
                                                font.bold: true
                                                color: priSeg.isCurrent ? "#FFFFFF" : Theme.textPrimary
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 5

                            Repeater {
                                model: TaskManager.availableCategories
                                delegate: FilterChip {
                                    required property string modelData
                                    label: modelData
                                    active: (root.selectedTask.categoryTag || "General").toLowerCase() === modelData.toLowerCase()
                                    activeColor: root.tagColor(modelData)
                                    onClicked: {
                                        TaskManager.updateTaskCategory(TaskManager.selectedTaskId, modelData)
                                        root.refreshInspector(false)
                                    }
                                }
                            }

                            FilterChip {
                                label: "+ Tag"
                                active: false
                                activeColor: Theme.accent
                                onClicked: root.openTagModal()
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            height: 1
                            color: Theme.border
                            opacity: 0.14
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 5

                            FilterChip {
                                label: "No Project"
                                active: (root.selectedTask.projectId ?? 0) === 0
                                onClicked: {
                                    TaskManager.updateTaskProject(TaskManager.selectedTaskId, 0)
                                    root.refreshInspector(false)
                                }
                            }

                            Repeater {
                                model: TaskManager.projectListModel
                                delegate: FilterChip {
                                    required property int projectId
                                    required property string name
                                    required property string colorHex
                                    label: name
                                    dotColor: colorHex
                                    active: (root.selectedTask.projectId ?? 0) === projectId
                                    activeColor: colorHex
                                    onClicked: {
                                        TaskManager.updateTaskProject(TaskManager.selectedTaskId, projectId)
                                        root.refreshInspector(false)
                                    }
                                }
                            }
                        }
                    }

                    // Card Color Section (Official 20 Beacon Palettes with Names via BExpandableList)
                    InspectorSection {
                        heading: "CARD COLOR"
                        trailingText: root.paletteNameForHex(root.selectedTask.colorHex).toUpperCase()

                        BExpandableList {
                            id: taskColorPicker
                            label: "Palette"
                            model: root.taskColorOptions
                            selectedIndex: root.findTaskColorIndex(root.selectedTask.colorHex)
                            onItemSelected: function(idx, item) {
                                TaskManager.updateTaskColor(TaskManager.selectedTaskId, item.hex || "")
                                root.refreshInspector(false)
                            }
                        }
                    }

                    // Repeat / Recurrence Section
                    InspectorSection {
                        heading: "REPEAT"
                        trailingText: (root.selectedTask.recurrenceText || "None").toUpperCase()

                        Flow {
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: [
                                    { label: "None", rule: 0 },
                                    { label: "Daily", rule: 1 },
                                    { label: "Weekdays", rule: 2 },
                                    { label: "Weekly", rule: 3 },
                                    { label: "Monthly", rule: 4 }
                                ]
                                delegate: FilterChip {
                                    required property var modelData
                                    label: modelData.label
                                    active: (root.selectedTask.recurrenceRule || 0) === modelData.rule
                                    activeColor: modelData.rule === 0 ? Theme.slate : Theme.info
                                    onClicked: {
                                        TaskManager.updateTaskRecurrence(TaskManager.selectedTaskId, modelData.rule)
                                        root.refreshInspector(false)
                                    }
                                }
                            }
                        }
                    }

                    // Effort Estimate & Focus Session Section
                    InspectorSection {
                        heading: "EFFORT & FOCUS"
                        trailingText: (root.selectedTask.focusedMinutes || 0) > 0
                                      ? ((root.selectedTask.focusedMinutes || 0) + "M LOGGED")
                                      : ""

                        Flow {
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: [
                                    { label: "None", mins: 0 },
                                    { label: "15m", mins: 15 },
                                    { label: "25m", mins: 25 },
                                    { label: "45m", mins: 45 },
                                    { label: "1h", mins: 60 },
                                    { label: "90m", mins: 90 }
                                ]
                                delegate: FilterChip {
                                    required property var modelData
                                    label: modelData.label
                                    active: (root.selectedTask.estimatedMinutes || 0) === modelData.mins
                                    activeColor: Theme.accent
                                    onClicked: {
                                        TaskManager.updateTaskEstimatedMinutes(TaskManager.selectedTaskId, modelData.mins)
                                        root.refreshInspector(false)
                                    }
                                }
                            }
                        }

                        RowLayout {
                            visible: !Boolean(root.selectedTask.isCompleted)
                            Layout.fillWidth: true
                            spacing: 8

                            BButton {
                                Layout.fillWidth: true
                                implicitHeight: 36 + Theme.shadowOffset
                                iconName: TaskManager.focusTaskId === TaskManager.selectedTaskId ? "coffee" : "play"
                                iconSize: 13
                                text: TaskManager.focusTaskId === TaskManager.selectedTaskId
                                      ? "Open Focus Timer (" + TaskManager.focusTimeDisplay + ")"
                                      : ("Start Focus (" + ((root.selectedTask.estimatedMinutes || 0) > 0
                                                            ? root.formatMinutesLabel(root.selectedTask.estimatedMinutes)
                                                            : "25m") + ")")
                                buttonColor: Theme.accent
                                textColor: "#FFFFFF"
                                onClicked: {
                                    if (TaskManager.focusTaskId !== TaskManager.selectedTaskId) {
                                        TaskManager.startFocusSession(TaskManager.selectedTaskId)
                                    }
                                    root.focusScreenOpen = true
                                }
                            }

                            BIconButton {
                                visible: TaskManager.focusTaskId === TaskManager.selectedTaskId
                                iconName: "stop"
                                size: 36
                                iconSize: 18
                                buttonColor: Theme.surfaceAlt
                                hoverButtonColor: Theme.danger
                                iconColor: Theme.dangerText
                                hoverIconColor: "#FFFFFF"
                                tooltipText: "Stop & Reset Focus Timer"
                                onClicked: {
                                    TaskManager.stopFocusSession(true)
                                    focusScreen.resetRest()
                                }
                            }
                        }
                    }

                    // Linked Notes Cross-Module Integration Section (supports multiple notes!)
                    InspectorSection {
                        id: linkedNotesSection
                        readonly property var linkedItems: root.resolveLinkedNotes(root.selectedTask.linkedNoteIds)
                        readonly property var addableOptions: root.unlinkedNoteOptions(root.selectedTask.linkedNoteIds)
                        heading: "LINKED NOTES"
                        trailingText: linkedItems.length > 0 ? String(linkedItems.length) : ""

                        ColumnLayout {
                            visible: linkedNotesSection.linkedItems.length > 0
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: linkedNotesSection.linkedItems
                                delegate: Rectangle {
                                    id: linkedRow
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: 36
                                    radius: Theme.radius
                                    color: linkedRowHover.hovered ? Theme.surface : Theme.surfaceAlt
                                    border.width: 1
                                    border.color: Theme.border

                                    Behavior on color { ColorAnimation { duration: 165; easing.type: Easing.OutCubic } }

                                    HoverHandler {
                                        id: linkedRowHover
                                        cursorShape: Qt.PointingHandCursor
                                    }

                                    TapHandler {
                                        onTapped: root.openLinkedNoteRequested(linkedRow.modelData.noteId)
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 10
                                        anchors.rightMargin: 6
                                        spacing: 8

                                        BIcon {
                                            name: "notes"
                                            size: 16
                                            color: Theme.textPrimary
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: linkedRow.modelData.title
                                            elide: Text.ElideRight
                                            font.family: Theme.fontBody
                                            font.pixelSize: 13
                                            font.bold: true
                                            color: Theme.textPrimary
                                        }

                                        Rectangle {
                                            Layout.preferredWidth: 22
                                            Layout.preferredHeight: 22
                                            radius: 4
                                            color: unlinkHover.hovered ? Theme.danger : "transparent"

                                            BIcon {
                                                anchors.centerIn: parent
                                                name: "x"
                                                size: 10
                                                color: unlinkHover.hovered ? "#FFFFFF" : Theme.textSecondary
                                            }

                                            HoverHandler {
                                                id: unlinkHover
                                                cursorShape: Qt.PointingHandCursor
                                            }

                                            MouseArea {
                                                anchors.fill: parent
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: {
                                                    TaskManager.removeTaskLinkedNote(TaskManager.selectedTaskId, linkedRow.modelData.noteId)
                                                    root.refreshInspector(false)
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        BExpandableList {
                            id: linkedNotePicker
                            visible: linkedNotesSection.addableOptions.length > 0
                            label: "Link existing note..."
                            model: linkedNotesSection.addableOptions
                            selectedIndex: -1
                            onItemSelected: function(idx, item) {
                                if (item && item.noteId > 0) {
                                    TaskManager.addTaskLinkedNote(TaskManager.selectedTaskId, item.noteId)
                                    root.refreshInspector(false)
                                }
                            }
                        }

                        BButton {
                            fullWidth: true
                            implicitHeight: 34 + Theme.shadowOffset
                            iconName: "plus"
                            iconSize: 13
                            text: "New Linked Note"
                            buttonColor: Theme.surface
                            textColor: Theme.textPrimary
                            onClicked: {
                                const newNoteId = NoteManager.createNoteAndReturnId(root.selectedTask.title || "Task Note")
                                if (newNoteId > 0) {
                                    TaskManager.addTaskLinkedNote(TaskManager.selectedTaskId, newNoteId)
                                    root.refreshInspector(false)
                                    root.openLinkedNoteRequested(newNoteId)
                                }
                            }
                        }
                    }

                    Item { Layout.preferredHeight: 6 }
                }
            }
        }
    }

    // ============================================================
    // Dedicated Horizontally Split Focus / Rest Screen (opens from task Focus button!)
    // ============================================================
    FocusView {
        id: focusScreen
        anchors.fill: parent
        visible: root.focusScreenOpen
        onBackRequested: root.focusScreenOpen = false
    }

    // ============================================================
    // Floating 3D Undo & Focus Completion Toast (bottom-center)
    // ============================================================
    Item {
        id: toastContainer
        readonly property bool showingUndo: TaskManager.canUndo
        readonly property bool showingFocusDone: !showingUndo && root.focusCompletedBanner.length > 0
        readonly property bool active: showingUndo || showingFocusDone

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: active ? 22 : -60
        z: 50
        opacity: active ? 1.0 : 0.0
        visible: opacity > 0.01
        implicitWidth: Math.min(root.width - 48, Math.max(320, toastRow.implicitWidth + 32))
        implicitHeight: 48 + 3

        Behavior on anchors.bottomMargin { NumberAnimation { duration: 190; easing.type: Easing.OutCubic } }
        Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutQuad } }

        Rectangle {
            x: 3
            y: 3
            width: Math.max(0, toastContainer.width - 3)
            height: Math.max(0, toastContainer.height - 3)
            radius: Theme.radius
            color: Theme.shadowInk
        }

        Rectangle {
            width: Math.max(0, toastContainer.width - 3)
            height: Math.max(0, toastContainer.height - 3)
            radius: Theme.radius
            color: Theme.surface
            border.width: Theme.borderWidth
            border.color: Theme.border

            RowLayout {
                id: toastRow
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 10
                spacing: 12

                BIcon {
                    name: toastContainer.showingUndo ? "undo" : "clock"
                    size: 16
                    color: toastContainer.showingUndo ? Theme.accent : Theme.success
                }

                Text {
                    Layout.fillWidth: true
                    text: toastContainer.showingUndo ? TaskManager.undoMessage : root.focusCompletedBanner
                    elide: Text.ElideRight
                    font.family: Theme.fontBody
                    font.pixelSize: 13
                    font.bold: true
                    color: Theme.textPrimary
                }

                BButton {
                    visible: toastContainer.showingUndo
                    implicitHeight: 30 + Theme.shadowOffset
                    iconName: "undo"
                    iconSize: 13
                    text: "Undo"
                    buttonColor: Theme.accent
                    textColor: "#FFFFFF"
                    onClicked: TaskManager.undoLastAction()
                }

                BIconButton {
                    iconName: "x"
                    size: 26
                    iconSize: 11
                    buttonColor: Theme.surfaceAlt
                    iconColor: Theme.textPrimary
                    tooltipText: "Dismiss"
                    onClicked: {
                        if (toastContainer.showingUndo) TaskManager.dismissUndo()
                        else root.focusCompletedBanner = ""
                    }
                }
            }
        }
    }

    // ============================================================
    // New Task Composer Modal (3D Paper & Ink — Visual Pickers + Smart Parser)
    // ============================================================
    Popup {
        id: quickAddModal
        anchors.centerIn: parent
        width: Math.min(480, root.width - 48)
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        padding: 20

        enter: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
                NumberAnimation { property: "scale"; from: 0.95; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
            }
        }

        exit: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 150; easing.type: Easing.OutCubic }
                NumberAnimation { property: "scale"; from: 1.0; to: 0.97; duration: 150; easing.type: Easing.OutCubic }
            }
        }

        Overlay.modal: Rectangle {
            color: Qt.rgba(0, 0, 0, 0.45)
        }

        background: Item {
            Rectangle {
                x: 4
                y: 4
                width: parent.width
                height: parent.height
                radius: Theme.radius
                color: Theme.shadowInk
            }
            Rectangle {
                anchors.fill: parent
                radius: Theme.radius
                color: Theme.surface
                border.width: Theme.borderWidth
                border.color: Theme.border
            }
        }

        contentItem: ColumnLayout {
            spacing: 14

            RowLayout {
                Layout.fillWidth: true

                Text {
                    Layout.fillWidth: true
                    text: "New Task"
                    font.family: Theme.fontHeading
                    font.pixelSize: 17
                    font.bold: true
                    color: Theme.textPrimary
                }

                BIconButton {
                    iconName: "x"
                    size: 28
                    iconSize: 13
                    buttonColor: Theme.surfaceAlt
                    iconColor: Theme.textPrimary
                    onClicked: quickAddModal.close()
                }
            }

            // Title input + live parsed chips
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8

                BTextInput {
                    id: quickAddInput
                    Layout.fillWidth: true
                    placeholderText: "What needs to be done?"
                    onAccepted: root.submitQuickAdd()
                }

                Flow {
                    id: quickAddPreviewStrip
                    readonly property var parsed: quickAddInput.text.trim().length > 0
                                                  ? TaskManager.previewQuickAdd(quickAddInput.text)
                                                  : null
                    readonly property bool hasTokens: parsed !== null && (
                        Boolean(parsed.hasPriority)
                        || (parsed.categoryTag || "").length > 0
                        || (parsed.projectId || 0) > 0
                        || (parsed.scheduledDate || "").length > 0
                        || (parsed.dueDate || "").length > 0
                        || (parsed.recurrenceRule || 0) > 0
                        || (parsed.estimatedMinutes || 0) > 0
                    )
                    visible: hasTokens
                    Layout.fillWidth: true
                    spacing: 6

                    Text {
                        height: 22
                        verticalAlignment: Text.AlignVCenter
                        text: "PARSED:"
                        font.family: Theme.fontHeading
                        font.pixelSize: 10
                        font.bold: true
                        font.letterSpacing: 0.8
                        color: Theme.textSecondary
                    }

                    TaskBadge3D {
                        visible: quickAddPreviewStrip.parsed !== null && Boolean(quickAddPreviewStrip.parsed.hasPriority)
                        label: quickAddPreviewStrip.parsed ? (quickAddPreviewStrip.parsed.priorityText + " Priority") : ""
                        badgeColor: quickAddPreviewStrip.parsed ? root.priorityAccentColor(quickAddPreviewStrip.parsed.priority) : Theme.accent
                        badgeHeight: 20
                    }

                    TaskBadge3D {
                        visible: quickAddPreviewStrip.parsed !== null && (quickAddPreviewStrip.parsed.categoryTag || "").length > 0
                        label: quickAddPreviewStrip.parsed ? ("#" + quickAddPreviewStrip.parsed.categoryTag) : ""
                        badgeColor: quickAddPreviewStrip.parsed ? root.tagColor(quickAddPreviewStrip.parsed.categoryTag) : Theme.plum
                        badgeHeight: 20
                    }

                    TaskBadge3D {
                        readonly property var pInfo: (quickAddPreviewStrip.parsed && quickAddPreviewStrip.parsed.projectId > 0)
                                                     ? root.findProjectInfo(quickAddPreviewStrip.parsed.projectId)
                                                     : null
                        visible: pInfo !== null
                        label: pInfo ? ("@" + pInfo.name) : ""
                        badgeColor: pInfo ? pInfo.colorHex : Theme.accent
                        badgeHeight: 20
                    }

                    TaskBadge3D {
                        visible: quickAddPreviewStrip.parsed !== null && (quickAddPreviewStrip.parsed.scheduledDate || "").length > 0
                        iconName: "calendar"
                        label: quickAddPreviewStrip.parsed ? quickAddPreviewStrip.parsed.scheduledDate : ""
                        badgeColor: Theme.info
                        useMono: true
                        badgeHeight: 20
                    }

                    TaskBadge3D {
                        visible: quickAddPreviewStrip.parsed !== null && (quickAddPreviewStrip.parsed.dueDate || "").length > 0
                        iconName: "target"
                        label: quickAddPreviewStrip.parsed ? ("Due " + quickAddPreviewStrip.parsed.dueDate) : ""
                        badgeColor: Theme.warning
                        useMono: true
                        badgeHeight: 20
                    }

                    TaskBadge3D {
                        visible: quickAddPreviewStrip.parsed !== null && (quickAddPreviewStrip.parsed.recurrenceRule || 0) > 0
                        iconName: "repeat"
                        label: quickAddPreviewStrip.parsed ? quickAddPreviewStrip.parsed.recurrenceText : ""
                        badgeColor: Theme.accent
                        badgeHeight: 20
                    }

                    TaskBadge3D {
                        visible: quickAddPreviewStrip.parsed !== null && (quickAddPreviewStrip.parsed.estimatedMinutes || 0) > 0
                        iconName: "clock"
                        label: quickAddPreviewStrip.parsed ? ("~" + root.formatMinutesLabel(quickAddPreviewStrip.parsed.estimatedMinutes)) : ""
                        badgeColor: Theme.slate
                        useMono: true
                        badgeHeight: 20
                    }
                }
            }

            // Structured Options Card
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: composerOptsCol.implicitHeight + 24
                radius: Theme.radius
                color: Theme.surfaceAlt
                border.width: 1
                border.color: Qt.alpha(Theme.border, Theme.isDarkMode ? 0.45 : 0.20)

                ColumnLayout {
                    id: composerOptsCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 12
                    spacing: 12

                    // Schedule
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Text {
                            text: "SCHEDULE"
                            font.family: Theme.fontHeading
                            font.pixelSize: 10
                            font.bold: true
                            font.letterSpacing: 0.9
                            color: Theme.textSecondary
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 6

                            FilterChip {
                                label: "Inbox"
                                active: root.quickAddSchedule.length === 0
                                onClicked: root.quickAddSchedule = ""
                            }
                            FilterChip {
                                label: "Today"
                                active: root.quickAddSchedule === root.isoDateOffset(0)
                                activeColor: Theme.accent
                                onClicked: root.quickAddSchedule = root.isoDateOffset(0)
                            }
                            FilterChip {
                                label: "Tomorrow"
                                active: root.quickAddSchedule === root.isoDateOffset(1)
                                activeColor: Theme.info
                                onClicked: root.quickAddSchedule = root.isoDateOffset(1)
                            }
                            FilterChip {
                                label: "Next Week"
                                active: root.quickAddSchedule === root.isoDateOffset(7)
                                activeColor: Theme.info
                                onClicked: root.quickAddSchedule = root.isoDateOffset(7)
                            }
                        }
                    }

                    // Priority
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Text {
                            text: "PRIORITY"
                            font.family: Theme.fontHeading
                            font.pixelSize: 10
                            font.bold: true
                            font.letterSpacing: 0.9
                            color: Theme.textSecondary
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 6

                            FilterChip {
                                label: "Low"
                                active: root.quickAddPriority === 0
                                activeColor: Theme.info
                                onClicked: root.quickAddPriority = 0
                            }
                            FilterChip {
                                label: "Medium"
                                active: root.quickAddPriority === 1
                                activeColor: Theme.warning
                                onClicked: root.quickAddPriority = 1
                            }
                            FilterChip {
                                label: "High"
                                active: root.quickAddPriority === 2
                                activeColor: Theme.danger
                                onClicked: root.quickAddPriority = 2
                            }
                        }
                    }

                    // Tag
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Text {
                            text: "TAG"
                            font.family: Theme.fontHeading
                            font.pixelSize: 10
                            font.bold: true
                            font.letterSpacing: 0.9
                            color: Theme.textSecondary
                        }

                        Flow {
                            Layout.fillWidth: true
                            spacing: 6

                            Repeater {
                                model: TaskManager.availableCategories
                                delegate: FilterChip {
                                    required property string modelData
                                    label: modelData
                                    active: root.quickAddCategory.toLowerCase() === modelData.toLowerCase()
                                    activeColor: root.tagColor(modelData)
                                    onClicked: root.quickAddCategory = modelData
                                }
                            }
                        }
                    }

                    // Project (only shown if projects exist)
                    ColumnLayout {
                        visible: root.projectPickerOptions.length > 1
                        Layout.fillWidth: true
                        spacing: 6

                        Text {
                            text: "PROJECT"
                            font.family: Theme.fontHeading
                            font.pixelSize: 10
                            font.bold: true
                            font.letterSpacing: 0.9
                            color: Theme.textSecondary
                        }

                        BExpandableList {
                            label: "Project"
                            model: root.projectPickerOptions
                            selectedIndex: root.findProjectPickerIndex(root.quickAddProjectId)
                            onItemSelected: function(idx, item) {
                                root.quickAddProjectId = item.projectId || 0
                            }
                        }
                    }

                    // Repeat & Focus Effort
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Text {
                                text: "REPEAT"
                                font.family: Theme.fontHeading
                                font.pixelSize: 10
                                font.bold: true
                                font.letterSpacing: 0.9
                                color: Theme.textSecondary
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 5

                                Repeater {
                                    model: [
                                        { label: "Off", val: 0 },
                                        { label: "Daily", val: 1 },
                                        { label: "Weekly", val: 3 },
                                        { label: "Monthly", val: 4 }
                                    ]
                                    delegate: FilterChip {
                                        required property var modelData
                                        label: modelData.label
                                        active: root.quickAddRecurrence === modelData.val
                                        activeColor: modelData.val === 0 ? Theme.slate : Theme.info
                                        onClicked: root.quickAddRecurrence = modelData.val
                                    }
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Text {
                                text: "FOCUS"
                                font.family: Theme.fontHeading
                                font.pixelSize: 10
                                font.bold: true
                                font.letterSpacing: 0.9
                                color: Theme.textSecondary
                            }

                            Flow {
                                Layout.fillWidth: true
                                spacing: 5

                                Repeater {
                                    model: [
                                        { label: "25m", val: 25 },
                                        { label: "45m", val: 45 },
                                        { label: "1h", val: 60 }
                                    ]
                                    delegate: FilterChip {
                                        required property var modelData
                                        label: modelData.label
                                        active: root.quickAddEffort === modelData.val
                                        activeColor: Theme.accent
                                        onClicked: root.quickAddEffort = (root.quickAddEffort === modelData.val ? 0 : modelData.val)
                                    }
                                }
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 2
                spacing: 10

                Item { Layout.fillWidth: true }

                BButton {
                    text: "Cancel"
                    buttonColor: Theme.surfaceAlt
                    textColor: Theme.textPrimary
                    onClicked: quickAddModal.close()
                }

                BIconButton {
                    iconName: "plus"
                    size: 40
                    iconSize: 18
                    buttonColor: quickAddInput.text.trim().length > 0 ? Theme.accent : Theme.surfaceAlt
                    iconColor: quickAddInput.text.trim().length > 0 ? "#FFFFFF" : Theme.textSecondary
                    enabled: quickAddInput.text.trim().length > 0
                    tooltipText: "Create Task"
                    onClicked: root.submitQuickAdd()
                }
            }
        }
    }

    // ============================================================
    // Linked Notes Picker Popup (when a task has 2+ linked notes!)
    // ============================================================
    Popup {
        id: linkedNotesModal
        anchors.centerIn: parent
        width: 340
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        padding: 18

        enter: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
                NumberAnimation { property: "scale"; from: 0.95; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
            }
        }

        exit: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 150; easing.type: Easing.OutCubic }
                NumberAnimation { property: "scale"; from: 1.0; to: 0.97; duration: 150; easing.type: Easing.OutCubic }
            }
        }

        Overlay.modal: Rectangle {
            color: Qt.rgba(0, 0, 0, 0.45)
        }

        background: Item {
            Rectangle {
                x: 4; y: 4
                width: parent.width; height: parent.height
                radius: Theme.radius
                color: Theme.shadowInk
            }
            Rectangle {
                anchors.fill: parent
                radius: Theme.radius
                color: Theme.surface
                border.width: Theme.borderWidth
                border.color: Theme.border
            }
        }

        contentItem: ColumnLayout {
            spacing: 12

            RowLayout {
                Layout.fillWidth: true

                Text {
                    Layout.fillWidth: true
                    text: root.linkedNotesPopupTaskTitle
                    elide: Text.ElideRight
                    font.family: Theme.fontHeading
                    font.pixelSize: 15
                    font.bold: true
                    color: Theme.textPrimary
                }

                BIconButton {
                    iconName: "x"
                    size: 28
                    iconSize: 13
                    buttonColor: Theme.surfaceAlt
                    iconColor: Theme.textPrimary
                    onClicked: linkedNotesModal.close()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Repeater {
                    model: root.linkedNotesPopupItems
                    delegate: Item {
                        id: pickNoteItem
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: 40 + 2

                        Rectangle {
                            x: 2; y: 2
                            width: Math.max(0, pickNoteItem.width - 2)
                            height: Math.max(0, pickNoteItem.height - 2)
                            radius: Theme.radius
                            color: Theme.shadowInk
                        }

                        Rectangle {
                            x: pickNoteMa.pressed ? 1 : 0
                            y: pickNoteMa.pressed ? 1 : 0
                            width: Math.max(0, pickNoteItem.width - 2)
                            height: Math.max(0, pickNoteItem.height - 2)
                            radius: Theme.radius
                            color: pickNoteHover.hovered ? Theme.accent : Theme.surfaceAlt
                            border.width: Theme.borderWidth
                            border.color: Theme.border

                            Behavior on color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 10

                                BIcon {
                                    name: "notes"
                                    size: 16
                                    color: pickNoteHover.hovered ? "#FFFFFF" : Theme.textPrimary
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: pickNoteItem.modelData.title
                                    elide: Text.ElideRight
                                    font.family: Theme.fontBody
                                    font.pixelSize: 13
                                    font.bold: true
                                    color: pickNoteHover.hovered ? "#FFFFFF" : Theme.textPrimary
                                }
                            }

                            HoverHandler {
                                id: pickNoteHover
                                cursorShape: Qt.PointingHandCursor
                            }

                            MouseArea {
                                id: pickNoteMa
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    linkedNotesModal.close()
                                    root.openLinkedNoteRequested(pickNoteItem.modelData.noteId)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ============================================================
    // Create / Edit Project Modal (Smooth Paper & Ink Popup)
    // ============================================================
    Popup {
        id: projectModal
        anchors.centerIn: parent
        width: 360
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        padding: 20

        enter: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
                NumberAnimation { property: "scale"; from: 0.95; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
            }
        }

        exit: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 150; easing.type: Easing.OutCubic }
                NumberAnimation { property: "scale"; from: 1.0; to: 0.97; duration: 150; easing.type: Easing.OutCubic }
            }
        }

        Overlay.modal: Rectangle {
            color: Qt.rgba(0, 0, 0, 0.45)
        }

        background: Item {
            Rectangle {
                x: 4
                y: 4
                width: parent.width
                height: parent.height
                radius: Theme.radius
                color: Theme.shadowInk
            }
            Rectangle {
                anchors.fill: parent
                radius: Theme.radius
                color: Theme.surface
                border.width: Theme.borderWidth
                border.color: Theme.border
            }
        }

        contentItem: ColumnLayout {
            spacing: 16

            RowLayout {
                Layout.fillWidth: true

                Text {
                    Layout.fillWidth: true
                    text: root.projectModalEditId > 0 ? "Edit Project" : "New Project"
                    font.family: Theme.fontHeading
                    font.pixelSize: 16
                    font.bold: true
                    color: Theme.textPrimary
                }

                BIconButton {
                    iconName: "x"
                    size: 28
                    iconSize: 13
                    buttonColor: Theme.surfaceAlt
                    iconColor: Theme.textPrimary
                    onClicked: projectModal.close()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: "PROJECT NAME"
                    font.family: Theme.fontHeading
                    font.pixelSize: 11
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: Theme.textSecondary
                }

                BTextInput {
                    id: projectNameField
                    Layout.fillWidth: true
                    placeholderText: "e.g. Beacon Launch, Fitness..."
                    onAccepted: saveProjectBtn.clicked()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    text: "ACCENT COLOR"
                    font.family: Theme.fontHeading
                    font.pixelSize: 11
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: Theme.textSecondary
                }

                BExpandableList {
                    id: projectColorPicker
                    label: "Palette"
                    model: root.projectColorOptions
                    selectedIndex: root.findProjectColorIndex(root.projectModalColor)
                    onItemSelected: function(idx, item) {
                        root.projectModalColor = item.hex || "#2E8B82"
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 10

                Item { Layout.fillWidth: true }

                BButton {
                    text: "Cancel"
                    buttonColor: Theme.surfaceAlt
                    textColor: Theme.textPrimary
                    onClicked: projectModal.close()
                }

                BButton {
                    id: saveProjectBtn
                    text: root.projectModalEditId > 0 ? "Save" : "Create"
                    buttonColor: root.projectModalColor
                    textColor: "#FFFFFF"
                    onClicked: {
                        const trimmed = projectNameField.text.trim()
                        if (trimmed.length === 0) return

                        if (root.projectModalEditId > 0) {
                            TaskManager.updateProject(root.projectModalEditId, trimmed, root.projectModalColor)
                        } else {
                            const newId = TaskManager.createProject(trimmed, root.projectModalColor)
                            if (newId > 0) {
                                TaskManager.selectProject(newId)
                            }
                        }
                        projectModal.close()
                    }
                }
            }
        }
    }

    // ============================================================
    // Create / Manage Custom Tags Modal (with all 20 Beacon Palettes!)
    // ============================================================
    Popup {
        id: tagModal
        anchors.centerIn: parent
        width: 370
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        padding: 20

        enter: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
                NumberAnimation { property: "scale"; from: 0.95; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
            }
        }

        exit: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 150; easing.type: Easing.OutCubic }
                NumberAnimation { property: "scale"; from: 1.0; to: 0.97; duration: 150; easing.type: Easing.OutCubic }
            }
        }

        Overlay.modal: Rectangle {
            color: Qt.rgba(0, 0, 0, 0.45)
        }

        background: Item {
            Rectangle {
                x: 4
                y: 4
                width: parent.width
                height: parent.height
                radius: Theme.radius
                color: Theme.shadowInk
            }
            Rectangle {
                anchors.fill: parent
                radius: Theme.radius
                color: Theme.surface
                border.width: Theme.borderWidth
                border.color: Theme.border
            }
        }

        contentItem: ColumnLayout {
            spacing: 14

            RowLayout {
                Layout.fillWidth: true

                Text {
                    Layout.fillWidth: true
                    text: "Manage Tags"
                    font.family: Theme.fontHeading
                    font.pixelSize: 16
                    font.bold: true
                    color: Theme.textPrimary
                }

                BIconButton {
                    iconName: "x"
                    size: 28
                    iconSize: 13
                    buttonColor: Theme.surfaceAlt
                    iconColor: Theme.textPrimary
                    onClicked: tagModal.close()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: "TAG NAME"
                    font.family: Theme.fontHeading
                    font.pixelSize: 11
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: Theme.textSecondary
                }

                BTextInput {
                    id: tagNameField
                    Layout.fillWidth: true
                    placeholderText: "e.g. Programming, Study, Errands..."
                    onAccepted: saveTagBtn.clicked()
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: "TAG COLOR"
                    font.family: Theme.fontHeading
                    font.pixelSize: 11
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: Theme.textSecondary
                }

                BExpandableList {
                    id: tagColorPicker
                    label: "Palette"
                    model: root.projectColorOptions
                    selectedIndex: root.findProjectColorIndex(root.tagModalColor)
                    onItemSelected: function(idx, item) {
                        root.tagModalColor = item.hex || "#704264"
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                Item { Layout.fillWidth: true }

                BButton {
                    text: "Close"
                    buttonColor: Theme.surfaceAlt
                    textColor: Theme.textPrimary
                    onClicked: tagModal.close()
                }

                BButton {
                    id: saveTagBtn
                    text: "Save Tag"
                    buttonColor: root.tagModalColor
                    textColor: "#FFFFFF"
                    onClicked: {
                        const trimmed = tagNameField.text.trim()
                        if (trimmed.length === 0) return
                        TaskManager.addCustomCategory(trimmed, root.tagModalColor)
                        if (TaskManager.selectedTaskId > 0) {
                            TaskManager.updateTaskCategory(TaskManager.selectedTaskId, trimmed)
                            root.refreshInspector(false)
                        }
                        tagNameField.text = ""
                    }
                }
            }

            // Custom Tags Management List (cleanly tucked inside the modal!)
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                visible: {
                    const cats = TaskManager.availableCategories
                    for (let i = 0; i < cats.length; ++i) {
                        if (!TaskManager.isDefaultCategory(cats[i])) return true
                    }
                    return false
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    color: Theme.border
                    opacity: 0.16
                }

                Text {
                    text: "CUSTOM TAGS"
                    font.family: Theme.fontHeading
                    font.pixelSize: 11
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: Theme.textSecondary
                }

                Repeater {
                    model: TaskManager.availableCategories
                    delegate: Rectangle {
                        id: customTagRow
                        required property string modelData
                        visible: !TaskManager.isDefaultCategory(modelData)
                        Layout.fillWidth: true
                        implicitHeight: 38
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
                                Layout.preferredWidth: 12
                                Layout.preferredHeight: 12
                                radius: 3
                                color: root.tagColor(customTagRow.modelData)
                                border.width: 1.5
                                border.color: Theme.border
                            }

                            Text {
                                Layout.fillWidth: true
                                text: customTagRow.modelData
                                elide: Text.ElideRight
                                font.family: Theme.fontBody
                                font.pixelSize: 13
                                font.bold: true
                                color: Theme.textPrimary
                            }

                            BIconButton {
                                iconName: "trash"
                                size: 26
                                iconSize: 13
                                buttonColor: Theme.surface
                                hoverButtonColor: Theme.danger
                                iconColor: Theme.dangerText
                                hoverIconColor: "#FFFFFF"
                                tooltipText: "Delete Tag"
                                onClicked: {
                                    if ((root.selectedTask.categoryTag || "").toLowerCase() === customTagRow.modelData.toLowerCase()) {
                                        TaskManager.updateTaskCategory(TaskManager.selectedTaskId, "General")
                                        root.refreshInspector(false)
                                    }
                                    TaskManager.removeCustomCategory(customTagRow.modelData)
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ============================================================
    // Create / Edit Smart View Modal
    // ============================================================
    Popup {
        id: customTabModal
        anchors.centerIn: parent
        width: 410
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        padding: 20

        readonly property bool hasAtLeastOneRule: root.customTabModalPriority >= 0
                                                  || root.customTabModalCategory.length > 0
                                                  || root.customTabModalProjectId > 0
                                                  || root.customTabModalOverdueOnly
        readonly property int previewMatchCount: (customTabModal.visible && hasAtLeastOneRule)
                                                 ? TaskManager.countTasksMatchingSmartView(
                                                       root.customTabModalPriority,
                                                       root.customTabModalCategory,
                                                       root.customTabModalProjectId,
                                                       root.customTabModalOverdueOnly)
                                                 : 0
        readonly property bool canSave: customTabNameField.text.trim().length > 0 && hasAtLeastOneRule

        enter: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
                NumberAnimation { property: "scale"; from: 0.95; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
            }
        }

        exit: Transition {
            ParallelAnimation {
                NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 150; easing.type: Easing.OutCubic }
                NumberAnimation { property: "scale"; from: 1.0; to: 0.97; duration: 150; easing.type: Easing.OutCubic }
            }
        }

        Overlay.modal: Rectangle {
            color: Qt.rgba(0, 0, 0, 0.45)
        }

        background: Item {
            Rectangle {
                x: 4; y: 4
                width: parent.width; height: parent.height
                radius: Theme.radius
                color: Theme.shadowInk
            }
            Rectangle {
                anchors.fill: parent
                radius: Theme.radius
                color: Theme.surface
                border.width: Theme.borderWidth
                border.color: Theme.border
            }
        }

        contentItem: ColumnLayout {
            spacing: 14

            RowLayout {
                Layout.fillWidth: true

                Text {
                    Layout.fillWidth: true
                    text: root.customTabModalEditId.length > 0 ? "Edit Smart View" : "New Smart View"
                    font.family: Theme.fontHeading
                    font.pixelSize: 16
                    font.bold: true
                    color: Theme.textPrimary
                }

                BIconButton {
                    iconName: "x"
                    size: 28
                    iconSize: 13
                    buttonColor: Theme.surfaceAlt
                    iconColor: Theme.textPrimary
                    onClicked: customTabModal.close()
                }
            }

            // View Name
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: "VIEW NAME"
                    font.family: Theme.fontHeading
                    font.pixelSize: 11
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: Theme.textSecondary
                }

                BTextInput {
                    id: customTabNameField
                    Layout.fillWidth: true
                    placeholderText: "e.g. High Priority, Work Focus, Fitness..."
                    onAccepted: if (customTabModal.canSave) saveCustomTabBtn.clicked()
                }
            }

            // Icon Picker
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: "ICON"
                    font.family: Theme.fontHeading
                    font.pixelSize: 11
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: Theme.textSecondary
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 8

                    Repeater {
                        model: root.customTabIcons
                        delegate: BIconButton {
                            required property string modelData
                            readonly property bool chosen: root.customTabModalIcon === modelData
                            iconName: modelData
                            size: 32
                            iconSize: 16
                            buttonColor: chosen ? root.customTabModalColor : Theme.surfaceAlt
                            iconColor: chosen ? "#FFFFFF" : Theme.textPrimary
                            onClicked: root.customTabModalIcon = modelData
                        }
                    }
                }
            }

            // Accent Color
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                Text {
                    text: "ACCENT COLOR"
                    font.family: Theme.fontHeading
                    font.pixelSize: 11
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: Theme.textSecondary
                }

                BExpandableList {
                    label: "Palette"
                    model: root.projectColorOptions
                    selectedIndex: root.findProjectColorIndex(root.customTabModalColor)
                    onItemSelected: function(idx, item) {
                        root.customTabModalColor = item.hex || "#2E8B82"
                    }
                }
            }

            // Filter Rules + Live Preview Count
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true

                    Text {
                        Layout.fillWidth: true
                        text: "FILTER RULES"
                        font.family: Theme.fontHeading
                        font.pixelSize: 11
                        font.bold: true
                        font.letterSpacing: 0.8
                        color: Theme.textSecondary
                    }

                    Text {
                        visible: !customTabModal.hasAtLeastOneRule
                        text: "Pick at least 1 rule"
                        font.family: Theme.fontBody
                        font.pixelSize: 11
                        font.bold: true
                        color: Theme.warningText
                    }

                    TaskBadge3D {
                        visible: customTabModal.hasAtLeastOneRule
                        label: "Matches " + customTabModal.previewMatchCount
                               + (customTabModal.previewMatchCount === 1 ? " task" : " tasks")
                        badgeColor: root.customTabModalColor
                        useMono: true
                        badgeHeight: 20
                    }
                }

                // Priority Rule
                Flow {
                    Layout.fillWidth: true
                    spacing: 5

                    FilterChip {
                        label: "Any Priority"
                        active: root.customTabModalPriority === -1
                        onClicked: root.customTabModalPriority = -1
                    }
                    FilterChip {
                        label: "High"
                        active: root.customTabModalPriority === 2
                        activeColor: Theme.danger
                        onClicked: root.customTabModalPriority = 2
                    }
                    FilterChip {
                        label: "Medium"
                        active: root.customTabModalPriority === 1
                        activeColor: Theme.warning
                        onClicked: root.customTabModalPriority = 1
                    }
                    FilterChip {
                        label: "Low"
                        active: root.customTabModalPriority === 0
                        activeColor: Theme.info
                        onClicked: root.customTabModalPriority = 0
                    }
                    FilterChip {
                        label: "Overdue Only"
                        active: root.customTabModalOverdueOnly
                        activeColor: Theme.danger
                        onClicked: root.customTabModalOverdueOnly = !root.customTabModalOverdueOnly
                    }
                }

                // Tag Rule
                Flow {
                    Layout.fillWidth: true
                    spacing: 5

                    FilterChip {
                        label: "Any Tag"
                        active: root.customTabModalCategory.length === 0
                        onClicked: root.customTabModalCategory = ""
                    }

                    Repeater {
                        model: TaskManager.availableCategories
                        delegate: FilterChip {
                            required property string modelData
                            label: modelData
                            active: root.customTabModalCategory.toLowerCase() === modelData.toLowerCase()
                            activeColor: root.tagColor(modelData)
                            onClicked: root.customTabModalCategory = modelData
                        }
                    }
                }

                // Project Rule
                Flow {
                    Layout.fillWidth: true
                    visible: modalProjectRepeater.count > 0
                    spacing: 5

                    FilterChip {
                        label: "Any Project"
                        active: root.customTabModalProjectId === 0
                        onClicked: root.customTabModalProjectId = 0
                    }

                    Repeater {
                        id: modalProjectRepeater
                        model: TaskManager.projectListModel
                        delegate: FilterChip {
                            required property int projectId
                            required property string name
                            required property string colorHex
                            label: name
                            dotColor: colorHex
                            active: root.customTabModalProjectId === projectId
                            activeColor: colorHex
                            onClicked: root.customTabModalProjectId = projectId
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 4
                spacing: 10

                Item { Layout.fillWidth: true }

                BButton {
                    text: "Cancel"
                    buttonColor: Theme.surfaceAlt
                    textColor: Theme.textPrimary
                    onClicked: customTabModal.close()
                }

                BButton {
                    id: saveCustomTabBtn
                    text: root.customTabModalEditId.length > 0 ? "Save View" : "Create View"
                    buttonColor: customTabModal.canSave ? root.customTabModalColor : Theme.surfaceAlt
                    textColor: customTabModal.canSave ? "#FFFFFF" : Theme.textSecondary
                    opacity: customTabModal.canSave ? 1.0 : 0.6
                    enabled: customTabModal.canSave
                    onClicked: {
                        const trimmed = customTabNameField.text.trim()
                        if (trimmed.length === 0 || !customTabModal.hasAtLeastOneRule) return

                        if (root.customTabModalEditId.length > 0) {
                            TaskManager.updateCustomTab(
                                root.customTabModalEditId,
                                trimmed,
                                root.customTabModalIcon,
                                root.customTabModalColor,
                                root.customTabModalPriority,
                                root.customTabModalCategory,
                                root.customTabModalProjectId,
                                root.customTabModalOverdueOnly)
                        } else {
                            const newTabId = TaskManager.createCustomTab(
                                trimmed,
                                root.customTabModalIcon,
                                root.customTabModalColor,
                                root.customTabModalPriority,
                                root.customTabModalCategory,
                                root.customTabModalProjectId,
                                root.customTabModalOverdueOnly)
                            if (newTabId.length > 0) {
                                TaskManager.selectCustomTab(newTabId)
                            }
                        }
                        customTabModal.close()
                    }
                }
            }
        }
    }
}
