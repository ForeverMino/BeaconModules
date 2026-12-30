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

    signal openLinkedTaskRequested(int taskId)

    // Active editor & collapsible toolbar state
    property int selectedNoteId: -1
    property var selectedNoteDetails: ({})
    property var linkedTasks: []
    property var unlinkedTasks: []
    property bool linkedTasksDirty: false
    property bool newLinkedTaskToday: true
    property var mentionMatches: []
    property int mentionSelectedIndex: 0
    property int notebookModelRevision: 0
    property int tagRevision: 0
    property var lastDeletedLinkedTaskIds: []
    property string statusBannerText: ""
    property var editorContextInfo: ({ kind: "text" })
    property real contextAnchorX: 0
    property real contextAnchorY: 0
    property bool searchOpen: false
    property bool filterOpen: false
    property bool formatBarOpen: false
    property bool findBarOpen: false
    property bool zenMode: false
    property int voiceOverlayTick: 0

    // Dynamic Rows x Columns Note Matrix state (single 1x1 untinted block = normal plain-HTML note)
    property var noteRows: []
    property var blockHtmlMap: ({})
    property var blockRefs: ({})
    property int blockIdSeq: 0
    property var activeBlock: null
    property int totalWords: 0
    property int totalChars: 0
    property int tintTargetRow: -1
    property int tintTargetCol: -1
    property string pendingFocusBlockId: ""

    Timer {
        id: blockFocusTimer
        interval: 25
        repeat: false
        onTriggered: {
            if (layoutPopover.visible || blockTintPopover.visible || newNoteModal.visible) return
            const bid = root.pendingFocusBlockId
            root.pendingFocusBlockId = ""
            if (bid.length > 0 && root.blockRefs[bid]) {
                root.activeBlock = root.blockRefs[bid]
                root.blockRefs[bid].focusEditor()
            } else if (root.activeBlock) {
                root.activeBlock.focusEditor()
            }
            root.recomputeTotalStats()
        }
    }

    function scheduleFocusBlock(bid) {
        root.pendingFocusBlockId = String(bid || "")
        if (!layoutPopover.visible && !blockTintPopover.visible && !newNoteModal.visible) {
            blockFocusTimer.restart()
        }
    }

    function resolveActiveBlockHelper() {
        if (root.activeBlock && root.activeBlock.helper) return root.activeBlock.helper
        if (root.noteRows && root.noteRows.length > 0 && root.noteRows[0].cols && root.noteRows[0].cols.length > 0) {
            const firstId = root.noteRows[0].cols[0].id
            const firstRef = root.blockRefs[firstId]
            if (firstRef && firstRef.helper) {
                root.activeBlock = firstRef
                return firstRef.helper
            }
        }
        return null
    }

    function closeAllPopupsAndModals() {
        if (newNoteModal.visible) newNoteModal.close()
        if (notebookModal.visible) notebookModal.close()
        if (organizeModal.visible) organizeModal.close()
        if (videoPlayerModal.visible) videoPlayerModal.close()
        if (linkedTasksPopover.visible) linkedTasksPopover.close()
        if (attachmentsPopover.visible) attachmentsPopover.close()
        if (noteMorePopover.visible) noteMorePopover.close()
        if (layoutPopover.visible) layoutPopover.close()
        if (blockTintPopover.visible) blockTintPopover.close()
        if (editorContextMenu.visible) editorContextMenu.close()
    }

    property bool externalModalOpen: false
    readonly property var editorHelper: (activeBlock && activeBlock.helper) ? activeBlock.helper : fallbackEditorHelper
    readonly property var noteEditor: (activeBlock && activeBlock.editor) ? activeBlock.editor : fallbackEditor
    readonly property bool isSplitNote: {
        if (!noteRows || noteRows.length === 0) return false
        if (noteRows.length > 1) return true
        const cols = noteRows[0].cols || []
        if (cols.length > 1) return true
        return cols.length === 1 && String(cols[0].color || "").length > 0
    }
    readonly property bool anyModalOpen: newNoteModal.opened || notebookModal.opened || organizeModal.opened || videoPlayerModal.opened || externalModalOpen
                                         || videoPlayerModal.opened || linkedTasksPopover.visible
                                         || attachmentsPopover.visible || noteMorePopover.visible
                                         || layoutPopover.visible || blockTintPopover.visible || editorContextMenu.visible

    function nextBlockId() {
        root.blockIdSeq += 1
        return "b" + root.blockIdSeq
    }

    function snapshotLiveBlocks() {
        const refs = root.blockRefs || {}
        const keys = Object.keys(refs)
        for (let i = 0; i < keys.length; ++i) {
            const bid = keys[i]
            const ref = refs[bid]
            if (ref && ref.editor) {
                root.blockHtmlMap[bid] = ref.editor.text
            }
        }
    }

    function recomputeTotalStats() {
        let w = 0
        let c = 0
        const refs = root.blockRefs || {}
        const keys = Object.keys(refs)
        for (let i = 0; i < keys.length; ++i) {
            const ref = refs[keys[i]]
            if (ref && ref.helper) {
                w += Number(ref.helper.wordCount || 0)
                c += Number(ref.helper.characterCount || 0)
            }
        }
        root.totalWords = w
        root.totalChars = c
    }

    function serializeNoteContent() {
        const rows = root.noteRows || []
        if (rows.length === 0) return ""
        if (rows.length === 1 && rows[0].cols.length === 1 && String(rows[0].cols[0].color || "").length === 0) {
            const onlyId = rows[0].cols[0].id
            return String(root.blockHtmlMap[onlyId] || "")
        }
        const payload = { rows: [] }
        for (let r = 0; r < rows.length; ++r) {
            const outCols = []
            const cols = rows[r].cols || []
            for (let c = 0; c < cols.length; ++c) {
                const col = cols[c]
                outCols.push({
                    id: col.id,
                    weight: Number(col.weight || 1.0),
                    color: String(col.color || ""),
                    html: String(root.blockHtmlMap[col.id] || "")
                })
            }
            payload.rows.push({ cols: outCols })
        }
        return "<!--BEACON_BLOCKS_V1:" + JSON.stringify(payload) + "-->"
    }

    function persistMatrixNote() {
        if (root.selectedNoteId <= 0) return
        NoteManager.updateNote(root.selectedNoteId, root.serializeNoteContent())
    }

    function loadNoteBlocksFromContent(content) {
        const raw = String(content || "")
        const prefix = "<!--BEACON_BLOCKS_V1:"
        const newHtmlMap = {}
        const newRows = []

        let parsedOk = false
        if (raw.startsWith(prefix) && raw.endsWith("-->")) {
            try {
                const jsonStr = raw.slice(prefix.length, raw.length - 3)
                const obj = JSON.parse(jsonStr)
                if (obj && Array.isArray(obj.rows) && obj.rows.length > 0) {
                    for (let r = 0; r < obj.rows.length; ++r) {
                        const srcCols = obj.rows[r].cols || []
                        const outCols = []
                        for (let c = 0; c < srcCols.length; ++c) {
                            const bid = root.nextBlockId()
                            newHtmlMap[bid] = String(srcCols[c].html || "")
                            outCols.push({
                                id: bid,
                                weight: Math.max(0.2, Number(srcCols[c].weight || 1.0)),
                                color: String(srcCols[c].color || "")
                            })
                        }
                        if (outCols.length > 0) {
                            newRows.push({ rowId: "r_" + root.nextBlockId(), cols: outCols })
                        }
                    }
                    parsedOk = newRows.length > 0
                }
            } catch (e) {
                parsedOk = false
            }
        }

        if (!parsedOk) {
            const bid = root.nextBlockId()
            newHtmlMap[bid] = raw
            newRows.push({
                rowId: "r_" + root.nextBlockId(),
                cols: [{ id: bid, weight: 1.0, color: "" }]
            })
        }

        root.activeBlock = null
        root.blockRefs = ({})
        root.blockHtmlMap = newHtmlMap
        root.noteRows = newRows
        Qt.callLater(() => {
            const firstId = newRows.length > 0 && newRows[0].cols.length > 0 ? newRows[0].cols[0].id : ""
            if (firstId && root.blockRefs[firstId]) {
                root.activeBlock = root.blockRefs[firstId]
            }
            root.recomputeTotalStats()
        })
    }

    function cloneNoteRows() {
        const out = []
        const src = root.noteRows || []
        for (let r = 0; r < src.length; ++r) {
            const cols = []
            for (let c = 0; c < src[r].cols.length; ++c) {
                const col = src[r].cols[c]
                cols.push({ id: col.id, weight: Number(col.weight || 1.0), color: String(col.color || "") })
            }
            out.push({ rowId: src[r].rowId, cols: cols })
        }
        return out
    }

    function splitColumn(rowIdx, colIdx, side, initialHtmlForNewCol) {
        if (root.selectedNoteId <= 0) return
        root.snapshotLiveBlocks()
        const rows = root.cloneNoteRows()
        if (rowIdx < 0 || rowIdx >= rows.length) return
        const row = rows[rowIdx]
        if (row.cols.length >= 3) {
            root.showStatusBanner("Maximum 3 columns per section row")
            return
        }
        const newId = root.nextBlockId()
        root.blockHtmlMap[newId] = String(initialHtmlForNewCol || "")
        const insertAt = side === "left" ? Math.max(0, colIdx) : Math.min(row.cols.length, colIdx + 1)
        row.cols.splice(insertAt, 0, { id: newId, weight: 1.0, color: "" })
        // Balance weights evenly on fresh split
        for (let i = 0; i < row.cols.length; ++i) row.cols[i].weight = 1.0

        root.noteRows = rows
        root.persistMatrixNote()
        root.scheduleFocusBlock(newId)
    }

    function addRowBelow(afterRowIdx, colCount) {
        if (root.selectedNoteId <= 0) return
        root.snapshotLiveBlocks()
        const rows = root.cloneNoteRows()
        const nCols = Math.max(1, Math.min(3, Number(colCount || 1)))
        const cols = []
        let firstNewId = ""
        for (let i = 0; i < nCols; ++i) {
            const bid = root.nextBlockId()
            if (i === 0) firstNewId = bid
            root.blockHtmlMap[bid] = ""
            cols.push({ id: bid, weight: 1.0, color: "" })
        }
        const insertAt = (afterRowIdx >= 0 && afterRowIdx < rows.length) ? (afterRowIdx + 1) : rows.length
        rows.splice(insertAt, 0, { rowId: "r_" + root.nextBlockId(), cols: cols })

        root.noteRows = rows
        root.persistMatrixNote()
        root.scheduleFocusBlock(firstNewId)
    }

    function setBlockColor(rowIdx, colIdx, colorHex) {
        if (root.selectedNoteId <= 0) return
        root.snapshotLiveBlocks()
        const rows = root.cloneNoteRows()
        if (rowIdx < 0 || rowIdx >= rows.length) return
        if (colIdx < 0 || colIdx >= rows[rowIdx].cols.length) return
        const targetBid = rows[rowIdx].cols[colIdx].id
        rows[rowIdx].cols[colIdx].color = String(colorHex || "")
        root.noteRows = rows
        root.persistMatrixNote()
        root.scheduleFocusBlock(targetBid)
    }

    function extractInnerBody(html) {
        const s = String(html || "")
        const bStart = s.search(/<body[^>]*>/i)
        if (bStart < 0) return s
        const gt = s.indexOf(">", bStart)
        const bEnd = s.search(/<\/body>/i)
        if (gt < 0) return s
        return bEnd > gt ? s.slice(gt + 1, bEnd) : s.slice(gt + 1)
    }

    function blockHasMeaningfulContent(blockId) {
        const ref = root.blockRefs[blockId]
        const html = String(root.blockHtmlMap[blockId] || "")
        if (html.indexOf("<img") >= 0) return true
        if (ref && ref.editor) {
            const plain = ref.editor.getText(0, ref.editor.length).trim()
            if (plain.length > 0) return true
        }
        const stripped = html.replace(/<style[\s\S]*?<\/style>/gi, "")
                             .replace(/<[^>]+>/g, "")
                             .replace(/&nbsp;/gi, " ")
                             .trim()
        return stripped.length > 0
    }

    function resetEditorScroll() {
        const flick = editorScroll.contentItem as Flickable
        if (flick) flick.contentY = 0
    }

    function ensureCaretVisible(blockRef) {
        const blk = blockRef || root.activeBlock
        const flick = editorScroll.contentItem as Flickable
        if (!blk || !blk.editor || !flick) return
        const cr = blk.editor.cursorRectangle
        if (cr.height <= 0) return
        const pt = blk.editor.mapToItem(matrixColumn, 0, cr.y)
        const margin = 28
        const topY = pt.y
        const bottomY = pt.y + cr.height
        const viewTop = flick.contentY
        const viewBottom = viewTop + flick.height
        const maxY = Math.max(0, flick.contentHeight - flick.height)
        if (topY - margin < viewTop) {
            flick.contentY = Math.max(0, topY - margin)
        } else if (bottomY + margin > viewBottom) {
            flick.contentY = Math.min(maxY, bottomY + margin - flick.height)
        }
    }

    function clearAllBlockFind() {
        const refs = root.blockRefs || {}
        const keys = Object.keys(refs)
        for (let i = 0; i < keys.length; ++i) {
            if (refs[keys[i]] && refs[keys[i]].helper) {
                refs[keys[i]].helper.clearFind()
            }
        }
    }

    function removeOrMergeBlock(rowIdx, colIdx) {
        if (root.selectedNoteId <= 0) return
        root.snapshotLiveBlocks()
        const rows = root.cloneNoteRows()
        if (rowIdx < 0 || rowIdx >= rows.length) return
        if (colIdx < 0 || colIdx >= rows[rowIdx].cols.length) return
        if (rows.length === 1 && rows[0].cols.length === 1) {
            // Only 1 block left -> just clear its tint to return to normal plain note
            rows[0].cols[0].color = ""
            root.noteRows = rows
            root.persistMatrixNote()
            return
        }

        const removedId = rows[rowIdx].cols[colIdx].id
        const removedHtml = String(root.blockHtmlMap[removedId] || "")
        const hasContent = root.blockHasMeaningfulContent(removedId)

        // Pick a neighbor cell to preserve any non-empty content safely
        let targetId = ""
        if (rows[rowIdx].cols.length > 1) {
            targetId = colIdx > 0 ? rows[rowIdx].cols[colIdx - 1].id : rows[rowIdx].cols[colIdx + 1].id
            rows[rowIdx].cols.splice(colIdx, 1)
        } else {
            const neighborRow = rowIdx > 0 ? rows[rowIdx - 1] : rows[rowIdx + 1]
            targetId = neighborRow.cols[neighborRow.cols.length - 1].id
            rows.splice(rowIdx, 1)
        }

        if (hasContent && targetId.length > 0) {
            if (root.blockHasMeaningfulContent(targetId)) {
                const existingTarget = String(root.blockHtmlMap[targetId] || "")
                const merged = root.extractInnerBody(existingTarget) + "<p></p>" + root.extractInnerBody(removedHtml)
                root.blockHtmlMap[targetId] = merged
            } else {
                root.blockHtmlMap[targetId] = removedHtml
            }
        }
        delete root.blockHtmlMap[removedId]

        // If back to 1x1, clear color so it returns seamlessly to normal single-page mode
        if (rows.length === 1 && rows[0].cols.length === 1) {
            rows[0].cols[0].color = ""
        }

        root.noteRows = rows
        root.persistMatrixNote()
        Qt.callLater(() => {
            if (targetId && root.blockRefs[targetId]) {
                root.activeBlock = root.blockRefs[targetId]
            }
            root.recomputeTotalStats()
        })
        root.scheduleFocusBlock(targetId)
    }

    function applyLayoutPreset(mode) {
        if (root.selectedNoteId <= 0) return
        root.snapshotLiveBlocks()
        const activeRow = (root.activeBlock && root.activeBlock.rowIndex !== undefined) ? root.activeBlock.rowIndex : 0
        const activeCol = (root.activeBlock && root.activeBlock.colIndex !== undefined) ? root.activeBlock.colIndex : 0

        if (mode === "split-col") {
            root.splitColumn(activeRow, activeCol, "right", "")
        } else if (mode === "add-row") {
            root.addRowBelow(activeRow, 1)
        } else if (mode === "2x2") {
            const rows = root.cloneNoteRows()
            if (rows.length === 0) {
                const b1 = root.nextBlockId(); const b2 = root.nextBlockId()
                const b3 = root.nextBlockId(); const b4 = root.nextBlockId()
                root.blockHtmlMap[b1] = ""; root.blockHtmlMap[b2] = ""
                root.blockHtmlMap[b3] = ""; root.blockHtmlMap[b4] = ""
                root.noteRows = [
                    { rowId: "r_" + root.nextBlockId(), cols: [{ id: b1, weight: 1, color: "" }, { id: b2, weight: 1, color: "" }] },
                    { rowId: "r_" + root.nextBlockId(), cols: [{ id: b3, weight: 1, color: "" }, { id: b4, weight: 1, color: "" }] }
                ]
            } else {
                while (rows[0].cols.length < 2) {
                    const bid = root.nextBlockId()
                    root.blockHtmlMap[bid] = ""
                    rows[0].cols.push({ id: bid, weight: 1.0, color: "" })
                }
                if (rows.length < 2) {
                    const b3 = root.nextBlockId(); const b4 = root.nextBlockId()
                    root.blockHtmlMap[b3] = ""; root.blockHtmlMap[b4] = ""
                    rows.push({
                        rowId: "r_" + root.nextBlockId(),
                        cols: [{ id: b3, weight: 1.0, color: "" }, { id: b4, weight: 1.0, color: "" }]
                    })
                } else {
                    while (rows[1].cols.length < 2) {
                        const bid = root.nextBlockId()
                        root.blockHtmlMap[bid] = ""
                        rows[1].cols.push({ id: bid, weight: 1.0, color: "" })
                    }
                }
                root.noteRows = rows
            }
            root.persistMatrixNote()
            if (root.noteRows.length > 0 && root.noteRows[0].cols.length > 0) {
                root.scheduleFocusBlock(root.noteRows[0].cols[0].id)
            }
        } else if (mode === "single") {
            // Merge all cells in reading order into a clean single-page note (zero data loss)
            const parts = []
            for (let r = 0; r < root.noteRows.length; ++r) {
                for (let c = 0; c < root.noteRows[r].cols.length; ++c) {
                    const bid = root.noteRows[r].cols[c].id
                    if (root.blockHasMeaningfulContent(bid)) {
                        parts.push(root.extractInnerBody(root.blockHtmlMap[bid] || ""))
                    }
                }
            }
            const mergedHtml = parts.join("<p></p>")
            const onlyId = root.nextBlockId()
            root.blockRefs = ({})
            root.blockHtmlMap = {}
            root.blockHtmlMap[onlyId] = mergedHtml
            root.noteRows = [{ rowId: "r_" + root.nextBlockId(), cols: [{ id: onlyId, weight: 1.0, color: "" }] }]
            root.persistMatrixNote()
            root.scheduleFocusBlock(onlyId)
        }
    }

    function scheduleVoiceOverlaySync() {
        Qt.callLater(() => {
            root.voiceOverlayTick += 1
            const refs = root.blockRefs || {}
            const keys = Object.keys(refs)
            for (let i = 0; i < keys.length; ++i) {
                if (refs[keys[i]]) refs[keys[i]].scheduleVoiceSync()
            }
        })
    }

    function formatVoiceMs(ms) {
        const totalSec = Math.max(0, Math.floor(Number(ms || 0) / 1000))
        const mins = Math.floor(totalSec / 60)
        const secs = totalSec % 60
        return mins + ":" + (secs < 10 ? "0" + secs : String(secs))
    }

    function toggleVoiceRecording() {
        if (root.selectedNoteId <= 0) return
        if (VoiceNoteController.isRecording) {
            const tempPath = VoiceNoteController.stopRecording()
            if (tempPath.length > 0) {
                const targetHelper = root.resolveActiveBlockHelper()
                if (!targetHelper) return
                const html = NoteManager.attachVoiceNote(root.selectedNoteId, tempPath)
                if (html.length > 0) {
                    targetHelper.insertCenteredAttachmentHtml(html)
                    root.scheduleVoiceOverlaySync()
                }
            }
        } else {
            if (!VoiceNoteController.startRecording()) {
                root.showStatusBanner(VoiceNoteController.lastError || "Unable to access microphone")
            }
        }
    }

    onVisibleChanged: {
        if (!visible) {
            VoiceNoteController.stopPlayback()
            if (VoiceNoteController.isRecording) VoiceNoteController.cancelRecording()
            if (videoPlayerModal.opened) videoPlayerModal.close()
            if (linkedTasksPopover.visible) linkedTasksPopover.close()
            if (attachmentsPopover.visible) attachmentsPopover.close()
            if (noteMorePopover.visible) noteMorePopover.close()
            if (layoutPopover.visible) layoutPopover.close()
            if (blockTintPopover.visible) blockTintPopover.close()
            if (editorContextMenu.visible) editorContextMenu.close()
        } else if (root.selectedNoteId > 0) {
            if (root.linkedTasksDirty || root.linkedTasks.length === 0) {
                root.refreshLinkedTasks(false)
            }
            root.scheduleVoiceOverlaySync()
        }
    }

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
                subtle: palettes[i].subtle || "",
                hex: String(palettes[i].color)
            })
        }
        return out
    }

    readonly property var paletteSubtleByHex: {
        const list = root.paletteColorOptions
        const map = {}
        for (let i = 0; i < list.length; ++i) {
            if (list[i].subtle) {
                map[list[i].hex.toLowerCase()] = list[i].subtle
            }
        }
        return map
    }

    function subtleNoteCardColor(hex) {
        if (!hex || hex.length === 0) return Theme.surfaceAlt
        if (Theme.isDarkMode) {
            return Qt.tint(Theme.surfaceAlt, Qt.alpha(hex, 0.24))
        }
        const subtle = root.paletteSubtleByHex[hex.toLowerCase()]
        if (subtle) return subtle
        return Qt.tint(Theme.surface, Qt.alpha(hex, 0.20))
    }

    // Default + 20 Beacon palette colors for per-note & attachment footer coloring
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

    // Default (Theme.accent) + 20 Beacon palette colors for attachment badge coloring
    readonly property var badgeColorOptions: {
        const out = [{ name: "Default", color: Theme.accent, hex: "", isDefault: true }]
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
        const rev = root.notebookModelRevision
        if (rev < 0 || !notebookId || notebookId <= 0) return null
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

    function tagColor(tagName) {
        const rev = root.tagRevision
        if (rev < 0) return Theme.plum
        return NoteManager.tagColorHex(tagName)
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

    function refreshLinkedTasks(includeUnlinked) {
        if (root.selectedNoteId > 0) {
            root.linkedTasksDirty = false
            root.linkedTasks = TaskManager.getTasksLinkedToNote(root.selectedNoteId)
            if (includeUnlinked || linkedTasksPopover.visible) {
                root.unlinkedTasks = TaskManager.getUnlinkedTasksForNote(root.selectedNoteId)
            }
        } else {
            root.linkedTasksDirty = false
            root.linkedTasks = []
            root.unlinkedTasks = []
        }
    }

    function todayIsoDate() {
        const d = new Date()
        const yyyy = d.getFullYear()
        const mm = String(d.getMonth() + 1).padStart(2, "0")
        const dd = String(d.getDate()).padStart(2, "0")
        return yyyy + "-" + mm + "-" + dd
    }

    function refreshMentionMatches() {
        if (!editorHelper.noteMentionActive || root.selectedNoteId <= 0) {
            root.mentionMatches = []
            root.mentionSelectedIndex = 0
            return
        }
        if (editorHelper.mentionTrigger === "@") {
            const taskHits = TaskManager.searchTasksForMention(editorHelper.noteMentionQuery || "", 6)
            root.mentionMatches = taskHits
            if (root.mentionSelectedIndex >= taskHits.length) {
                root.mentionSelectedIndex = 0
            }
            return
        }
        const query = (editorHelper.noteMentionQuery || "").toLowerCase()
        const model = NoteManager.noteListModel
        const count = model.rowCount()
        const prefixHits = []
        const containsHits = []
        for (let i = 0; i < count; ++i) {
            const idx = model.index(i, 0)
            const nid = Number(model.data(idx, Qt.UserRole + 1))
            if (nid <= 0 || nid === root.selectedNoteId) continue
            const title = String(model.data(idx, Qt.UserRole + 2) || "Untitled Note")
            const colorHex = String(model.data(idx, Qt.UserRole + 9) || "")
            const lower = title.toLowerCase()
            if (query.length === 0 || lower.startsWith(query)) {
                prefixHits.push({ noteId: nid, title: title, colorHex: colorHex })
            } else if (lower.includes(query)) {
                containsHits.push({ noteId: nid, title: title, colorHex: colorHex })
            }
        }
        const combined = prefixHits.concat(containsHits).slice(0, 6)
        root.mentionMatches = combined
        if (root.mentionSelectedIndex >= combined.length) {
            root.mentionSelectedIndex = 0
        }
    }

    function taskMentionColor(taskColorHex) {
        const defaultTaskColor = String(Theme.accent).toLowerCase() === String(Theme.plum).toLowerCase()
                                 ? "#3E6B89"
                                 : String(Theme.plum)
        const custom = String(taskColorHex || "").trim()
        if (custom.length > 0 && custom.toLowerCase() !== String(Theme.accent).toLowerCase()) {
            return custom
        }
        return defaultTaskColor
    }

    function commitSelectedNoteMention(index) {
        const dpr = Screen.devicePixelRatio || 1.0
        const isTask = editorHelper.mentionTrigger === "@"
        if (index >= 0 && index < root.mentionMatches.length) {
            const item = root.mentionMatches[index]
            if (isTask) {
                if (item && item.taskId > 0) {
                    const badgeColor = root.taskMentionColor(item.colorHex)
                    editorHelper.insertTaskLink(item.taskId, item.title, badgeColor, Theme.isDarkMode, dpr)
                    if (root.selectedNoteId > 0) {
                        TaskManager.addTaskLinkedNote(item.taskId, root.selectedNoteId)
                    }
                    return
                }
            } else if (item && item.noteId > 0) {
                const badgeColor = item.colorHex.length > 0 ? item.colorHex : Theme.accent
                editorHelper.insertNoteLink(item.noteId, item.title, badgeColor, Theme.isDarkMode, dpr)
                return
            }
        }
        const rawQuery = (editorHelper.noteMentionQuery || "").trim()
        if (rawQuery.length > 0) {
            if (isTask) {
                editorHelper.insertTaskLink(0, rawQuery, Theme.slate, Theme.isDarkMode, dpr)
            } else {
                editorHelper.insertNoteLink(0, rawQuery, Theme.slate, Theme.isDarkMode, dpr)
            }
        }
    }

    function tryCommitMentionOnSpace() {
        const query = (editorHelper.noteMentionQuery || "").trim()
        if (query.length === 0) return false
        const lower = query.toLowerCase()
        const dpr = Screen.devicePixelRatio || 1.0
        const isTask = editorHelper.mentionTrigger === "@"

        for (let i = 0; i < root.mentionMatches.length; ++i) {
            const item = root.mentionMatches[i]
            if (item.title.toLowerCase() === lower) {
                if (isTask) {
                    const badgeColor = root.taskMentionColor(item.colorHex)
                    editorHelper.insertTaskLink(item.taskId, item.title, badgeColor, Theme.isDarkMode, dpr)
                    if (root.selectedNoteId > 0) {
                        TaskManager.addTaskLinkedNote(item.taskId, root.selectedNoteId)
                    }
                } else {
                    const badgeColor = item.colorHex.length > 0 ? item.colorHex : Theme.accent
                    editorHelper.insertNoteLink(item.noteId, item.title, badgeColor, Theme.isDarkMode, dpr)
                }
                return true
            }
        }

        if (isTask) {
            editorHelper.insertTaskLink(0, query, Theme.slate, Theme.isDarkMode, dpr)
        } else {
            editorHelper.insertNoteLink(0, query, Theme.slate, Theme.isDarkMode, dpr)
        }
        return true
    }

    function openOrCreateTaskByTitle(targetTitle) {
        const trimmed = (targetTitle || "").trim()
        if (trimmed.length === 0) return
        const existingId = TaskManager.findTaskIdByTitle(trimmed)
        if (existingId > 0) {
            if (root.selectedNoteId > 0) {
                TaskManager.addTaskLinkedNote(existingId, root.selectedNoteId)
            }
            root.openLinkedTaskRequested(existingId)
            return
        }
        const newId = TaskManager.createTaskLinkedToNote(trimmed, root.selectedNoteId, "", 1)
        if (newId > 0) {
            root.openLinkedTaskRequested(newId)
        }
    }

    function openOrCreateNoteByTitle(targetTitle) {
        const trimmed = (targetTitle || "").trim()
        if (trimmed.length === 0) return
        const lower = trimmed.toLowerCase()
        const model = NoteManager.noteListModel
        const count = model.rowCount()
        for (let i = 0; i < count; ++i) {
            const idx = model.index(i, 0)
            const nid = Number(model.data(idx, Qt.UserRole + 1))
            const title = String(model.data(idx, Qt.UserRole + 2) || "")
            if (nid > 0 && title.toLowerCase() === lower) {
                root.openNoteById(nid)
                return
            }
        }
        const newId = NoteManager.createNoteAndReturnId(trimmed, "")
        if (newId > 0) {
            root.openNoteById(newId)
            noteEditor.forceActiveFocus()
        }
    }

    function openLinkedTasksPopover() {
        if (root.selectedNoteId <= 0) return
        root.refreshLinkedTasks(true)
        const selection = (noteEditor.selectedText || "").replace(/\s+/g, " ").trim()
        newLinkedTaskInput.text = selection.length > 0 ? selection : (titleField.text || "").trim()
        linkedTasksPopover.open()
    }

    function cleanAttachmentUrlToLocalPath(rawLink) {
        if (!rawLink || rawLink.length === 0) return ""
        let s = String(rawLink)
        const hashIdx = s.indexOf("#")
        if (hashIdx >= 0) s = s.slice(0, hashIdx)
        if (s.startsWith("file://")) s = decodeURIComponent(s.slice(7))
        return s
    }

    function displayNameFromPath(localPath) {
        if (!localPath) return ""
        const slash = localPath.lastIndexOf("/")
        let fname = slash >= 0 ? localPath.slice(slash + 1) : localPath
        if (fname.length > 37 && fname.charAt(36) === "_") fname = fname.slice(37)
        return fname
    }

    function activateEditorLink(link) {
        if (!link || link.length === 0) return
        if (link.startsWith("note://")) {
            const targetId = parseInt(link.slice(7), 10)
            if (targetId > 0) root.openNoteById(targetId)
        } else if (link.startsWith("note-new://")) {
            root.openOrCreateNoteByTitle(decodeURIComponent(link.slice(11)))
        } else if (link.startsWith("task://")) {
            const targetTaskId = parseInt(link.slice(7), 10)
            if (targetTaskId > 0) root.openLinkedTaskRequested(targetTaskId)
        } else if (link.startsWith("task-new://")) {
            root.openOrCreateTaskByTitle(decodeURIComponent(link.slice(11)))
        } else {
            const localPath = root.cleanAttachmentUrlToLocalPath(link)
            const lower = localPath.toLowerCase()
            // Play voice notes & videos directly inside the app (never launch external apps!)
            if (lower.endsWith(".wav") || lower.endsWith(".mp3") || lower.endsWith(".ogg")
                || lower.endsWith(".opus") || lower.endsWith(".m4a") || lower.endsWith(".aac")
                || lower.endsWith(".flac") || lower.endsWith(".oga")) {
                VoiceNoteController.togglePlay(localPath)
            } else if (lower.endsWith(".mp4") || lower.endsWith(".mkv")
                       || lower.endsWith(".webm") || lower.endsWith(".mov")) {
                videoPlayerModal.openVideo(localPath, root.displayNameFromPath(localPath))
            } else {
                NoteManager.openAttachment(link)
            }
        }
    }

    function resetEditorContextDropdowns() {
        attachColorList.expanded = false
        attachFooterColorList.expanded = false
    }

    function positionEditorContextMenu() {
        if (!editorContextMenu.visible) return
        const w = editorContextMenu.width
        const h = editorContextMenu.height
        editorContextMenu.x = Math.max(8, Math.min(root.contextAnchorX + 4, editorContainer.width - w - 8))
        editorContextMenu.y = Math.max(8, Math.min(root.contextAnchorY + 4, editorContainer.height - h - 8))
    }

    function preserveEditorScroll(fn) {
        const flick = editorScroll.contentItem as Flickable
        const savedY = flick ? flick.contentY : 0
        fn()
        if (flick) {
            const maxY = Math.max(0, flick.contentHeight - flick.height)
            flick.contentY = Math.min(savedY, maxY)
            Qt.callLater(() => {
                if (!flick) return
                const laterMaxY = Math.max(0, flick.contentHeight - flick.height)
                flick.contentY = Math.min(savedY, laterMaxY)
            })
        }
    }

    function openEditorContextMenu(ctx, mx, my) {
        root.resetEditorContextDropdowns()
        root.editorContextInfo = ctx || ({ kind: "text", alignment: 0 })
        root.contextAnchorX = mx
        root.contextAnchorY = my
        if (!editorContextMenu.visible || !editorContextMenu.opened) {
            editorContextMenu.open()
        }
        root.positionEditorContextMenu()
        Qt.callLater(root.positionEditorContextMenu)
    }

    function showStatusBanner(msg) {
        root.statusBannerText = msg
        statusBannerTimer.restart()
    }

    function triggerUndoDelete() {
        const taskIdsToRelink = (root.lastDeletedLinkedTaskIds || []).slice()
        const restoredId = NoteManager.undoDeleteNote()
        if (restoredId > 0) {
            root.lastDeletedLinkedTaskIds = []
            for (let i = 0; i < taskIdsToRelink.length; ++i) {
                if (taskIdsToRelink[i] > 0) {
                    TaskManager.addTaskLinkedNote(taskIdsToRelink[i], restoredId)
                }
            }
            root.openNoteById(restoredId)
        }
    }

    function selectAndLoadNote(id, name) {
        if (id <= 0 || id === root.selectedNoteId) return
        VoiceNoteController.stopPlayback()
        if (VoiceNoteController.isRecording) VoiceNoteController.cancelRecording()
        if (linkedTasksPopover.visible) linkedTasksPopover.close()
        if (attachmentsPopover.visible) attachmentsPopover.close()
        if (noteMorePopover.visible) noteMorePopover.close()
        if (layoutPopover.visible) layoutPopover.close()
        if (blockTintPopover.visible) blockTintPopover.close()
        if (editorContextMenu.visible) editorContextMenu.close()
        root.forceActiveFocus()
        NoteManager.selectNote(id)
        NoteManager.refreshThumbnails(id, Theme.isDarkMode, Theme.accent)
        const content = NoteManager.getNoteContent(id)
        root.selectedNoteId = id
        titleField.text = name
        root.loadNoteBlocksFromContent(content)
        root.resetEditorScroll()
        root.refreshSelectedDetails()
        root.refreshLinkedTasks(false)
        findInNoteInput.text = ""
        root.clearAllBlockFind()
    }

    function openNewNoteModal() {
        newNoteTitleInput.text = ""
        root.newNoteColorHex = ""
        newNoteModal.open()
        newNoteTitleInput.forceActiveFocus()
    }

    function openNotebookById(notebookId) {
        if (notebookId <= 0) return
        VoiceNoteController.stopPlayback()
        if (VoiceNoteController.isRecording) VoiceNoteController.cancelRecording()
        root.closeAllPopupsAndModals()
        root.zenMode = false
        searchInput.text = ""
        NoteManager.clearFilters()
        NoteManager.selectNotebook(notebookId)
    }

    function attachAtCursor(fileUrl) {
        if (root.selectedNoteId <= 0) return
        const targetNoteId = root.selectedNoteId
        const targetHelper = root.resolveActiveBlockHelper()
        if (!targetHelper) return
        const html = NoteManager.attachFile(targetNoteId, fileUrl, Theme.isDarkMode, Theme.accent)
        if (html.length > 0 && root.selectedNoteId === targetNoteId && targetHelper) {
            targetHelper.insertCenteredAttachmentHtml(html)
            root.scheduleVoiceOverlaySync()
        }
    }

    function openNoteById(targetNoteId) {
        if (targetNoteId <= 0) return false
        root.closeAllPopupsAndModals()
        const alreadyOpen = (root.selectedNoteId === targetNoteId)
        if (!alreadyOpen) {
            VoiceNoteController.stopPlayback()
            if (VoiceNoteController.isRecording) VoiceNoteController.cancelRecording()
        }
        const model = NoteManager.noteListModel
        const count = model.rowCount()
        for (let i = 0; i < count; ++i) {
            const idx = model.index(i, 0)
            const id = model.data(idx, Qt.UserRole + 1)
            if (id === targetNoteId) {
                if (!alreadyOpen) {
                    const name = model.data(idx, Qt.UserRole + 2) || ""
                    NoteManager.selectNote(id)
                    NoteManager.refreshThumbnails(id, Theme.isDarkMode, Theme.accent)
                    const content = NoteManager.getNoteContent(id)
                    root.selectedNoteId = id
                    titleField.text = name
                    root.loadNoteBlocksFromContent(content)
                    root.resetEditorScroll()
                    root.refreshSelectedDetails()
                    root.refreshLinkedTasks(false)
                    findInNoteInput.text = ""
                    root.clearAllBlockFind()
                }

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
                    searchInput.text = ""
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
                    const targetRow = proxyRow
                    Qt.callLater(() => noteList.positionViewAtIndex(targetRow, ListView.Contain))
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

            Behavior on color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }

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
                    color: editBtnMa.containsMouse
                           ? (navItem.active ? Qt.rgba(255, 255, 255, 0.22) : Theme.surface)
                           : "transparent"

                    BIcon {
                        anchors.centerIn: parent
                        name: "edit"
                        size: 11
                        color: navItem.active ? "#FFFFFF" : Theme.textSecondary
                    }

                    MouseArea {
                        id: editBtnMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: navItem.editClicked()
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
                   : (chipMa.containsMouse ? Theme.surfaceAlt : Theme.surface)
            border.width: 1.5
            border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

            Behavior on color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }

            transform: Translate {
                x: (chipMa.pressed || chip.active) ? chip.depthOffset : (chipMa.containsMouse ? -1 : 0)
                y: (chipMa.pressed || chip.active) ? chip.depthOffset : (chipMa.containsMouse ? -1 : 0)
                Behavior on x { NumberAnimation { duration: (chipMa.pressed || chip.active) ? 110 : 165; easing.type: Easing.OutCubic } }
                Behavior on y { NumberAnimation { duration: (chipMa.pressed || chip.active) ? 110 : 165; easing.type: Easing.OutCubic } }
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
        }

        MouseArea {
            id: chipMa
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: chip.clicked()
        }

        ToolTip {
            visible: chip.tooltipText.length > 0 && chipMa.containsMouse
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
        title: "Attach File or Voice Note"
        nameFilters: [
            "All files (*)",
            "Audio & Voice Notes (*.wav *.mp3 *.ogg *.opus *.m4a *.aac *.flac)",
            "Images (*.png *.jpg *.jpeg *.webp *.gif)",
            "Videos (*.mp4 *.mkv *.webm *.mov)",
            "Documents (*.pdf *.txt *.md)"
        ]
        onAccepted: root.attachAtCursor(selectedFile)
    }

    Connections {
        target: VoiceNoteController
        function onErrorOccurred(msg) {
            if (msg && msg.length > 0) root.showStatusBanner(msg)
        }
    }

    FileDialog {
        id: exportMarkdownDialog
        title: "Export Note as Markdown"
        fileMode: FileDialog.SaveFile
        nameFilters: ["Markdown files (*.md)"]
        onAccepted: {
            if (root.selectedNoteId > 0 && NoteManager.exportNoteToMarkdown(root.selectedNoteId, selectedFile)) {
                root.showStatusBanner("Exported note to Markdown")
            } else {
                root.showStatusBanner("Failed to export Markdown")
            }
        }
    }

    FileDialog {
        id: exportPdfDialog
        title: "Export Note as PDF"
        fileMode: FileDialog.SaveFile
        nameFilters: ["PDF documents (*.pdf)"]
        onAccepted: {
            if (root.selectedNoteId > 0 && NoteManager.exportNoteToPdf(root.selectedNoteId, selectedFile)) {
                root.showStatusBanner("Exported note to PDF")
            } else {
                root.showStatusBanner("Failed to export PDF")
            }
        }
    }

    Timer {
        id: statusBannerTimer
        interval: 3200
        onTriggered: root.statusBannerText = ""
    }

    Shortcut {
        sequences: [StandardKey.Undo]
        enabled: root.visible && !root.anyModalOpen && NoteManager.canUndo
                 && !noteEditor.activeFocus && !titleField.activeFocus
                 && !searchInput.activeFocus && !findInNoteInput.activeFocus
        onActivated: root.triggerUndoDelete()
    }

    // Theme & metadata change listeners
    Connections {
        target: Theme
        function onColorsChanged() {
            if (root.selectedNoteId > 0) {
                NoteManager.refreshThumbnails(root.selectedNoteId, Theme.isDarkMode, Theme.accent)
                const refs = root.blockRefs || {}
                const keys = Object.keys(refs)
                for (let i = 0; i < keys.length; ++i) {
                    if (refs[keys[i]]) refs[keys[i]].reloadThemeImages()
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
        function onTagsChanged() {
            root.tagRevision += 1
        }
    }

    Connections {
        target: NoteManager.notebookListModel
        function onDataChanged() { root.notebookModelRevision += 1 }
        function onRowsInserted() { root.notebookModelRevision += 1 }
        function onRowsRemoved() {
            root.notebookModelRevision += 1
            root.refreshSelectedDetails()
        }
        function onModelReset() {
            root.notebookModelRevision += 1
            root.refreshSelectedDetails()
        }
    }

    Connections {
        target: TaskManager
        function onTaskNoteLinksChanged() {
            if (root.selectedNoteId > 0) {
                if (root.visible) root.refreshLinkedTasks(false)
                else root.linkedTasksDirty = true
            }
        }
        function onCountsChanged() {
            if (root.selectedNoteId > 0) {
                if (root.visible) root.refreshLinkedTasks(false)
                else root.linkedTasksDirty = true
            }
        }
    }

    // Safe fallback editor & helper used only while no note block is mounted
    TextArea {
        id: fallbackEditor
        visible: false
    }

    NoteEditorHelper {
        id: fallbackEditorHelper
        document: fallbackEditor.textDocument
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
        sequence: "Ctrl+Shift+F"
        enabled: root.visible && !root.anyModalOpen
        onActivated: {
            root.zenMode = false
            root.searchOpen = true
            Qt.callLater(() => {
                searchInput.forceActiveFocus()
                searchInput.selectAll()
            })
        }
    }

    Shortcut {
        sequences: [StandardKey.Find]
        enabled: root.visible && root.selectedNoteId > 0 && !root.anyModalOpen
        onActivated: {
            root.findBarOpen = true
            Qt.callLater(() => {
                findInNoteInput.forceActiveFocus()
                findInNoteInput.selectAll()
            })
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
                    tooltipText: "Search Notes (Ctrl+Shift+F)"
                    onClicked: {
                        root.searchOpen = !root.searchOpen
                        if (root.searchOpen) {
                            Qt.callLater(() => searchInput.forceActiveFocus())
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

            // Collapsible Search Bar (smooth drawer)
            Item {
                readonly property bool isOpen: root.searchOpen || NoteManager.searchQuery.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: isOpen ? searchBarRow.implicitHeight : 0
                opacity: isOpen ? 1.0 : 0.0
                visible: isOpen || Layout.preferredHeight > 0.5 || opacity > 0.01
                enabled: isOpen
                clip: true

                Behavior on Layout.preferredHeight { NumberAnimation { duration: 210; easing.type: Easing.OutCubic } }
                Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

                RowLayout {
                    id: searchBarRow
                    anchors.left: parent.left
                    anchors.right: parent.right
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
            }

            // Collapsible Sort & Tag Filter Panel (smooth drawer)
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: root.filterOpen ? filterPanelCol.implicitHeight : 0
                opacity: root.filterOpen ? 1.0 : 0.0
                visible: Layout.preferredHeight > 0.5 || opacity > 0.01
                enabled: root.filterOpen
                clip: true

                Behavior on Layout.preferredHeight { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
                Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

                ColumnLayout {
                    id: filterPanelCol
                    anchors.left: parent.left
                    anchors.right: parent.right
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
                                activeColor: root.tagColor(modelData)
                                onClicked: {
                                    if (active) NoteManager.setTagFilter("")
                                    else NoteManager.setTagFilter(modelData)
                                }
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
                    ScrollBar.vertical: BScrollBar {
                        id: notebookListScrollBar
                    }

                    delegate: NavItemRow {
                        id: nbDelegate
                        required property int notebookId
                        required property string name
                        required property string colorHex
                        required property int noteCount

                        width: Math.max(0, ListView.view.width - (notebookListScrollBar.visible ? 16 : 0))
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
                    spacing: 9
                    bottomMargin: 4
                    ScrollBar.vertical: BScrollBar { id: noteListScrollBar }

                    delegate: Rectangle {
                        id: noteDelegate
                        required property int noteId
                        required property string noteName
                        required property var updatedDate
                        required property bool isPinned
                        required property string colorHex

                        readonly property bool isCurrent: root.selectedNoteId === noteDelegate.noteId
                        readonly property bool hasCustomColor: noteDelegate.colorHex.length > 0
                        readonly property color noteTone: noteDelegate.hasCustomColor ? noteDelegate.colorHex : Theme.accent
                        readonly property color baseCardColor: root.subtleNoteCardColor(noteDelegate.colorHex)
                        readonly property color hoverCardColor: Qt.darker(baseCardColor, Theme.isDarkMode ? 0.92 : 1.03)

                        width: Math.max(0, ListView.view.width - (noteListScrollBar.visible ? 16 : 0))
                        height: 54
                        radius: Theme.radius
                        color: noteDelegate.isCurrent
                               ? noteDelegate.noteTone
                               : (ma.containsMouse ? noteDelegate.hoverCardColor : noteDelegate.baseCardColor)
                        border.width: Theme.borderWidth
                        border.color: Theme.isDarkMode ? "#0B0C0E" : Theme.border

                        Behavior on color { ColorAnimation { duration: 160; easing.type: Easing.OutCubic } }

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
                            opacity: noteDelegate.isCurrent ? 0.24 : (ma.containsMouse ? 0.20 : 0.12)
                        }

                        Rectangle {
                            visible: Theme.isDarkMode && noteDelegate.isCurrent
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
                                    color: noteDelegate.isCurrent ? "#FFFFFF" : Theme.textPrimary
                                }

                                BIcon {
                                    visible: noteDelegate.isPinned
                                    name: "pin"
                                    size: 12
                                    color: noteDelegate.isCurrent ? "#FFFFFF" : Theme.warning
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: noteDelegate.updatedDate ? Qt.formatDateTime(noteDelegate.updatedDate, "MMM d · h:mm ap") : ""
                                elide: Text.ElideRight
                                font.family: Theme.fontBody
                                font.pixelSize: 11
                                color: noteDelegate.isCurrent ? "#E6FFFFFF" : Theme.textSecondary
                            }
                        }

                        MouseArea {
                            id: ma
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor

                            onClicked: root.selectAndLoadNote(
                                noteDelegate.noteId,
                                noteDelegate.noteName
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
                    id: editorHeaderRow
                    Layout.fillWidth: true
                    spacing: 8
                    z: 2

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

                    // Dynamic Sections / Split Matrix Layout Trigger + Dropdown
                    Item {
                        id: layoutTriggerBtn
                        Layout.alignment: Qt.AlignVCenter
                        implicitWidth: 40 + Theme.shadowOffset
                        implicitHeight: 40 + Theme.shadowOffset

                        BIconButton {
                            anchors.fill: parent
                            iconName: root.isSplitNote ? "grid" : "columns"
                            size: 40
                            iconSize: 16
                            isSelected: layoutPopover.visible || root.isSplitNote
                            buttonColor: (layoutPopover.visible || root.isSplitNote) ? Theme.accent : Theme.surfaceAlt
                            iconColor: (layoutPopover.visible || root.isSplitNote) ? "#FFFFFF" : Theme.textPrimary
                            tooltipText: "Note Layout & Sections (Split Side-by-Side)"
                            onClicked: {
                                if (layoutPopover.visible) layoutPopover.close()
                                else layoutPopover.open()
                            }
                        }

                        Popup {
                            id: layoutPopover
                            parent: layoutTriggerBtn
                            width: 248
                            x: Math.max(-layoutTriggerBtn.x, editorHeaderRow.width - layoutTriggerBtn.x - width)
                            y: layoutTriggerBtn.height + 8
                            modal: false
                            focus: true
                            dim: false
                            topPadding: 14
                            leftPadding: 14
                            rightPadding: 14 + Theme.shadowOffset + 1
                            bottomPadding: 14 + Theme.shadowOffset + 1
                            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
                            onClosed: {
                                if (root.pendingFocusBlockId.length > 0) {
                                    blockFocusTimer.restart()
                                }
                            }

                            enter: Transition {
                                ParallelAnimation {
                                    NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 180; easing.type: Easing.OutCubic }
                                    NumberAnimation { property: "scale"; from: 0.96; to: 1.0; duration: 180; easing.type: Easing.OutCubic }
                                }
                            }

                            exit: Transition {
                                ParallelAnimation {
                                    NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 140; easing.type: Easing.OutCubic }
                                    NumberAnimation { property: "scale"; from: 1.0; to: 0.97; duration: 140; easing.type: Easing.OutCubic }
                                }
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
                                spacing: 8

                                Text {
                                    text: "NOTE SECTIONS"
                                    font.family: Theme.fontHeading
                                    font.pixelSize: 11
                                    font.bold: true
                                    font.letterSpacing: 0.8
                                    color: Theme.textSecondary
                                }

                                BButton {
                                    fullWidth: true
                                    implicitHeight: 34 + 3
                                    iconName: "columns"
                                    iconSize: 13
                                    fontSize: 12
                                    text: "Split Side-by-Side"
                                    buttonColor: Theme.surfaceAlt
                                    textColor: Theme.textPrimary
                                    onClicked: {
                                        layoutPopover.close()
                                        root.applyLayoutPreset("split-col")
                                    }
                                }

                                BButton {
                                    fullWidth: true
                                    implicitHeight: 34 + 3
                                    iconName: "plus"
                                    iconSize: 13
                                    fontSize: 12
                                    text: "Add Section Below"
                                    buttonColor: Theme.surfaceAlt
                                    textColor: Theme.textPrimary
                                    onClicked: {
                                        layoutPopover.close()
                                        root.applyLayoutPreset("add-row")
                                    }
                                }

                                BButton {
                                    fullWidth: true
                                    implicitHeight: 34 + 3
                                    iconName: "grid"
                                    iconSize: 13
                                    fontSize: 12
                                    text: "2×2 Matrix"
                                    buttonColor: Theme.surfaceAlt
                                    textColor: Theme.textPrimary
                                    onClicked: {
                                        layoutPopover.close()
                                        root.applyLayoutPreset("2x2")
                                    }
                                }

                                Rectangle {
                                    visible: root.isSplitNote
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 1
                                    color: Theme.border
                                    opacity: 0.16
                                }

                                BButton {
                                    visible: root.isSplitNote
                                    fullWidth: true
                                    implicitHeight: 34 + 3
                                    iconName: "notes"
                                    iconSize: 13
                                    fontSize: 12
                                    text: "Merge to Single Page"
                                    buttonColor: Theme.accent
                                    textColor: "#FFFFFF"
                                    onClicked: {
                                        layoutPopover.close()
                                        root.applyLayoutPreset("single")
                                    }
                                }

                                Text {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    text: "Tip: Hover any section for quick split, tint, or merge controls, and drag column dividers to resize."
                                    font.family: Theme.fontBody
                                    font.pixelSize: 10
                                    color: Theme.textSecondary
                                }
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

                    // Top-Right Linked Tasks Button (40x40 square + attached corner count badge + anchored dropdown popover)
                    Item {
                        id: linkedTasksTriggerBtn
                        readonly property int depthOffset: Theme.shadowOffset
                        readonly property bool isActive: linkedTasksPopover.visible
                        readonly property int taskCount: root.linkedTasks.length
                        readonly property int faceWidth: 40
                        readonly property int faceHeight: 40
                        property double lastPopoverClosedMs: 0

                        Layout.alignment: Qt.AlignVCenter
                        implicitWidth: faceWidth + depthOffset
                        implicitHeight: faceHeight + depthOffset

                        Rectangle {
                            x: linkedTasksTriggerBtn.depthOffset
                            y: linkedTasksTriggerBtn.depthOffset
                            width: linkedTasksTriggerBtn.faceWidth
                            height: linkedTasksTriggerBtn.faceHeight
                            radius: Theme.radius
                            color: Theme.shadowInk
                        }

                        Rectangle {
                            id: linkedBtnFace
                            width: linkedTasksTriggerBtn.faceWidth
                            height: linkedTasksTriggerBtn.faceHeight
                            radius: Theme.radius
                            color: {
                                const base = linkedTasksTriggerBtn.isActive ? Theme.accent : Theme.surfaceAlt
                                if (linkedBtnMa.containsMouse) {
                                    return Theme.isDarkMode ? Qt.lighter(base, 1.12) : Qt.darker(base, 1.06)
                                }
                                return base
                            }
                            border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border
                            border.width: Theme.borderWidth
                            clip: true

                            Behavior on color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }

                            transform: Translate {
                                x: (linkedBtnMa.pressed || linkedTasksTriggerBtn.isActive) ? linkedTasksTriggerBtn.depthOffset : (linkedBtnMa.containsMouse ? -1 : 0)
                                y: (linkedBtnMa.pressed || linkedTasksTriggerBtn.isActive) ? linkedTasksTriggerBtn.depthOffset : (linkedBtnMa.containsMouse ? -1 : 0)
                                Behavior on x {
                                    NumberAnimation {
                                        duration: (linkedBtnMa.pressed || linkedTasksTriggerBtn.isActive) ? 110 : 170
                                        easing.type: Easing.OutCubic
                                    }
                                }
                                Behavior on y {
                                    NumberAnimation {
                                        duration: (linkedBtnMa.pressed || linkedTasksTriggerBtn.isActive) ? 110 : 170
                                        easing.type: Easing.OutCubic
                                    }
                                }
                            }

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
                                opacity: linkedTasksTriggerBtn.isActive ? 0.24 : 0.16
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
                                opacity: linkedTasksTriggerBtn.isActive ? 0.14 : 0.09
                            }

                            BIcon {
                                anchors.centerIn: parent
                                name: "check"
                                size: 16
                                color: linkedTasksTriggerBtn.isActive ? "#FFFFFF" : Theme.textPrimary
                            }

                            // Compact count badge tucked inside the bottom-right corner of the 40x40 face
                            Rectangle {
                                visible: linkedTasksTriggerBtn.taskCount > 0
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.rightMargin: 3
                                anchors.bottomMargin: 3
                                width: Math.max(14, countPillText.implicitWidth + 5)
                                height: 14
                                radius: 3
                                color: linkedTasksTriggerBtn.isActive
                                       ? Qt.rgba(255, 255, 255, 0.26)
                                       : root.taskMentionColor("")

                                Text {
                                    id: countPillText
                                    anchors.centerIn: parent
                                    text: String(linkedTasksTriggerBtn.taskCount)
                                    font.family: Theme.fontHeading
                                    font.pixelSize: 9
                                    font.bold: true
                                    color: "#FFFFFF"
                                }
                            }

                            MouseArea {
                                id: linkedBtnMa
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (linkedTasksPopover.visible) {
                                        linkedTasksPopover.close()
                                    } else if (Date.now() - linkedTasksTriggerBtn.lastPopoverClosedMs > 180) {
                                        root.openLinkedTasksPopover()
                                    }
                                }
                            }

                            ToolTip {
                                id: linkedTasksTooltip
                                visible: linkedBtnMa.containsMouse && !linkedTasksPopover.visible
                                delay: 350
                                text: linkedTasksTriggerBtn.taskCount > 0
                                      ? ("Linked Tasks (" + linkedTasksTriggerBtn.taskCount + ")")
                                      : "Link or Create Task"
                                font.family: Theme.fontBody
                                font.pixelSize: 12
                                contentItem: Text {
                                    text: linkedTasksTooltip.text
                                    font: linkedTasksTooltip.font
                                    color: Theme.textPrimary
                                }
                                background: Rectangle {
                                    color: Theme.surface
                                    border.color: Theme.border
                                    border.width: Theme.borderWidth
                                    radius: Theme.radius
                                }
                            }
                        }

                        // Anchored Top-Right Dropdown Popover: All Linked Tasks + Quick Create / Link
                        Popup {
                            id: linkedTasksPopover
                            parent: linkedTasksTriggerBtn
                            width: Math.min(410, Math.max(240, editorHeaderRow.width))
                            x: Math.max(-linkedTasksTriggerBtn.x, editorHeaderRow.width - linkedTasksTriggerBtn.x - width)
                            y: linkedTasksTriggerBtn.height + 8
                            modal: false
                            focus: true
                            dim: false
                            topPadding: 16
                            leftPadding: 16
                            rightPadding: 16 + Theme.shadowOffset + 1
                            bottomPadding: 16 + Theme.shadowOffset + 1
                            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
                            onClosed: linkedTasksTriggerBtn.lastPopoverClosedMs = Date.now()

                            enter: Transition {
                                ParallelAnimation {
                                    NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
                                    NumberAnimation { property: "scale"; from: 0.96; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
                                }
                            }

                            exit: Transition {
                                ParallelAnimation {
                                    NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 150; easing.type: Easing.OutCubic }
                                    NumberAnimation { property: "scale"; from: 1.0; to: 0.97; duration: 150; easing.type: Easing.OutCubic }
                                }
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

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Text {
                                        text: "Linked Tasks"
                                        font.family: Theme.fontHeading
                                        font.pixelSize: 15
                                        font.bold: true
                                        color: Theme.textPrimary
                                    }

                                    NoteInfoBadge {
                                        visible: root.linkedTasks.length > 0
                                        label: String(root.linkedTasks.length)
                                        badgeColor: root.taskMentionColor("")
                                    }

                                    Item { Layout.fillWidth: true }

                                    BIconButton {
                                        iconName: "x"
                                        size: 26
                                        iconSize: 11
                                        buttonColor: Theme.surfaceAlt
                                        iconColor: Theme.textPrimary
                                        onClicked: linkedTasksPopover.close()
                                    }
                                }

                                // Linked Tasks List
                                Text {
                                    visible: root.linkedTasks.length === 0
                                    text: "No tasks linked yet. Type @ in your note or link one below."
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                    font.family: Theme.fontBody
                                    font.pixelSize: 12
                                    color: Theme.textSecondary
                                }

                                Flickable {
                                    visible: root.linkedTasks.length > 0
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: Math.min(linkedTasksCol.implicitHeight, 220)
                                    contentWidth: width
                                    contentHeight: linkedTasksCol.implicitHeight
                                    interactive: contentHeight > height
                                    clip: true

                                    ScrollBar.vertical: BScrollBar {
                                        id: linkedTasksScrollBar
                                    }

                                    ColumnLayout {
                                        id: linkedTasksCol
                                        width: Math.max(0, parent.width - (linkedTasksScrollBar.visible ? 16 : 0))
                                        spacing: 8

                                        Repeater {
                                            model: linkedTasksPopover.visible ? root.linkedTasks : []

                                            delegate: Rectangle {
                                                id: linkedTaskRow
                                                required property var modelData
                                                readonly property int tId: Number(modelData.taskId || 0)
                                                readonly property bool done: Boolean(modelData.isCompleted)
                                                readonly property string dueText: String(modelData.dueDateDisplay || "")
                                                readonly property bool overdue: Boolean(modelData.isOverdue)
                                                readonly property string taskHex: String(modelData.colorHex || "")

                                                Layout.fillWidth: true
                                                implicitHeight: 44
                                                radius: Theme.radius
                                                color: linkedTaskRow.taskHex.length > 0
                                                       ? Qt.tint(Theme.surface, Qt.alpha(linkedTaskRow.taskHex, Theme.isDarkMode ? 0.22 : 0.14))
                                                       : Theme.surfaceAlt
                                                border.width: Theme.borderWidth
                                                border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

                                                RowLayout {
                                                    anchors.fill: parent
                                                    anchors.leftMargin: 10
                                                    anchors.rightMargin: 8
                                                    spacing: 8

                                                    Rectangle {
                                                        Layout.preferredWidth: 20
                                                        Layout.preferredHeight: 20
                                                        Layout.alignment: Qt.AlignVCenter
                                                        radius: 5
                                                        color: linkedTaskRow.done ? Theme.accent : Theme.surface
                                                        border.width: Theme.borderWidth
                                                        border.color: linkedTaskRow.done ? (Theme.isDarkMode ? "#0A0B0D" : Theme.border) : Theme.border

                                                        BIcon {
                                                            anchors.centerIn: parent
                                                            visible: linkedTaskRow.done
                                                            name: "check"
                                                            size: 11
                                                            color: "#FFFFFF"
                                                        }

                                                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                                                        TapHandler {
                                                            onTapped: TaskManager.toggleTaskCompleted(linkedTaskRow.tId)
                                                        }
                                                    }

                                                    Text {
                                                        Layout.fillWidth: true
                                                        Layout.alignment: Qt.AlignVCenter
                                                        text: String(linkedTaskRow.modelData.title || "Untitled Task")
                                                        elide: Text.ElideRight
                                                        font.family: Theme.fontBody
                                                        font.pixelSize: 13
                                                        font.bold: !linkedTaskRow.done
                                                        font.strikeout: linkedTaskRow.done
                                                        color: linkedTaskRow.done ? Theme.textSecondary : Theme.textPrimary
                                                    }

                                                    NoteInfoBadge {
                                                        Layout.alignment: Qt.AlignVCenter
                                                        visible: linkedTaskRow.dueText.length > 0 && !linkedTaskRow.done
                                                        label: linkedTaskRow.dueText
                                                        badgeColor: linkedTaskRow.overdue ? Theme.danger : Theme.slate
                                                    }

                                                    BIconButton {
                                                        iconName: "chevron-right"
                                                        size: 26
                                                        iconSize: 11
                                                        Layout.alignment: Qt.AlignVCenter
                                                        buttonColor: Theme.surface
                                                        iconColor: Theme.textPrimary
                                                        hoverButtonColor: Theme.accent
                                                        hoverIconColor: "#FFFFFF"
                                                        tooltipText: "Open in Tasks"
                                                        onClicked: {
                                                            linkedTasksPopover.close()
                                                            root.openLinkedTaskRequested(linkedTaskRow.tId)
                                                        }
                                                    }

                                                    BIconButton {
                                                        iconName: "x"
                                                        size: 26
                                                        iconSize: 10
                                                        Layout.alignment: Qt.AlignVCenter
                                                        buttonColor: Theme.surface
                                                        iconColor: Theme.textSecondary
                                                        hoverButtonColor: Theme.danger
                                                        hoverIconColor: "#FFFFFF"
                                                        tooltipText: "Unlink Task"
                                                        onClicked: TaskManager.removeTaskLinkedNote(linkedTaskRow.tId, root.selectedNoteId)
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 1
                                    color: Theme.border
                                    opacity: 0.16
                                }

                                // Create Task from Note / Selection
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Text {
                                            Layout.fillWidth: true
                                            text: "CREATE TASK FROM NOTE"
                                            font.family: Theme.fontHeading
                                            font.pixelSize: 10
                                            font.bold: true
                                            font.letterSpacing: 1
                                            color: Theme.textSecondary
                                        }

                                        TactileChip {
                                            label: "Today"
                                            active: root.newLinkedTaskToday
                                            onClicked: root.newLinkedTaskToday = true
                                        }

                                        TactileChip {
                                            label: "Inbox"
                                            active: !root.newLinkedTaskToday
                                            onClicked: root.newLinkedTaskToday = false
                                        }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        BTextInput {
                                            id: newLinkedTaskInput
                                            placeholderText: "Task title..."
                                            Layout.fillWidth: true
                                            Layout.alignment: Qt.AlignVCenter
                                            onAccepted: createLinkedTaskBtn.clicked()
                                        }

                                        BButton {
                                            id: createLinkedTaskBtn
                                            text: "Create"
                                            implicitHeight: 38 + Theme.shadowOffset
                                            Layout.alignment: Qt.AlignVCenter
                                            onClicked: {
                                                const title = newLinkedTaskInput.text.trim()
                                                if (title.length === 0 || root.selectedNoteId <= 0) return
                                                const sched = root.newLinkedTaskToday ? root.todayIsoDate() : ""
                                                const newTaskId = TaskManager.createTaskLinkedToNote(title, root.selectedNoteId, sched, 1)
                                                if (newTaskId > 0) {
                                                    newLinkedTaskInput.text = ""
                                                }
                                            }
                                        }
                                    }
                                }

                                Rectangle {
                                    visible: root.unlinkedTasks.length > 0
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 1
                                    color: Theme.border
                                    opacity: 0.16
                                }

                                // Link Existing Task
                                ColumnLayout {
                                    visible: root.unlinkedTasks.length > 0
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Text {
                                        text: "LINK EXISTING TASK"
                                        font.family: Theme.fontHeading
                                        font.pixelSize: 10
                                        font.bold: true
                                        font.letterSpacing: 1
                                        color: Theme.textSecondary
                                    }

                                    Flickable {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: Math.min(unlinkedTasksFlow.implicitHeight + 4, 108)
                                        contentWidth: width
                                        contentHeight: unlinkedTasksFlow.implicitHeight + 4
                                        interactive: contentHeight > height
                                        clip: true

                                        ScrollBar.vertical: BScrollBar {}

                                        Flow {
                                            id: unlinkedTasksFlow
                                            width: parent.width
                                            spacing: 6

                                            Repeater {
                                                model: linkedTasksPopover.visible ? root.unlinkedTasks : []

                                                delegate: TactileChip {
                                                    required property var modelData
                                                    label: "+ " + String(modelData.title || "Untitled Task")
                                                    dotColor: String(modelData.colorHex || "").length > 0
                                                              ? String(modelData.colorHex)
                                                              : "transparent"
                                                    onClicked: {
                                                        const tId = Number(modelData.taskId || 0)
                                                        if (tId > 0 && root.selectedNoteId > 0) {
                                                            TaskManager.addTaskLinkedNote(tId, root.selectedNoteId)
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

                    // Top-Right Attachments & Voice Note Manager Button (40x40 square + inner count badge + anchored popover)
                    Item {
                        id: attachmentsTriggerBtn
                        readonly property int depthOffset: Theme.shadowOffset
                        readonly property bool isActive: attachmentsPopover.visible || VoiceNoteController.isRecording
                        readonly property int attachCount: NoteManager.selectedAttachmentCount
                        readonly property int faceWidth: 40
                        readonly property int faceHeight: 40
                        property double lastPopoverClosedMs: 0

                        Layout.alignment: Qt.AlignVCenter
                        implicitWidth: faceWidth + depthOffset
                        implicitHeight: faceHeight + depthOffset

                        Rectangle {
                            x: attachmentsTriggerBtn.depthOffset
                            y: attachmentsTriggerBtn.depthOffset
                            width: attachmentsTriggerBtn.faceWidth
                            height: attachmentsTriggerBtn.faceHeight
                            radius: Theme.radius
                            color: Theme.shadowInk
                        }

                        Rectangle {
                            id: attachBtnFace
                            width: attachmentsTriggerBtn.faceWidth
                            height: attachmentsTriggerBtn.faceHeight
                            radius: Theme.radius
                            color: {
                                const base = VoiceNoteController.isRecording
                                             ? Theme.danger
                                             : (attachmentsPopover.visible ? Theme.accent : Theme.surfaceAlt)
                                if (attachBtnMa.containsMouse) {
                                    return Theme.isDarkMode ? Qt.lighter(base, 1.12) : Qt.darker(base, 1.06)
                                }
                                return base
                            }
                            border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border
                            border.width: Theme.borderWidth
                            clip: true

                            Behavior on color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }

                            transform: Translate {
                                x: (attachBtnMa.pressed || attachmentsTriggerBtn.isActive) ? attachmentsTriggerBtn.depthOffset : (attachBtnMa.containsMouse ? -1 : 0)
                                y: (attachBtnMa.pressed || attachmentsTriggerBtn.isActive) ? attachmentsTriggerBtn.depthOffset : (attachBtnMa.containsMouse ? -1 : 0)
                                Behavior on x {
                                    NumberAnimation {
                                        duration: (attachBtnMa.pressed || attachmentsTriggerBtn.isActive) ? 110 : 170
                                        easing.type: Easing.OutCubic
                                    }
                                }
                                Behavior on y {
                                    NumberAnimation {
                                        duration: (attachBtnMa.pressed || attachmentsTriggerBtn.isActive) ? 110 : 170
                                        easing.type: Easing.OutCubic
                                    }
                                }
                            }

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
                                opacity: attachmentsTriggerBtn.isActive ? 0.24 : 0.16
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
                                opacity: attachmentsTriggerBtn.isActive ? 0.14 : 0.09
                            }

                            BIcon {
                                anchors.centerIn: parent
                                name: VoiceNoteController.isRecording ? "mic" : "attach"
                                size: 17
                                color: attachmentsTriggerBtn.isActive ? "#FFFFFF" : Theme.textPrimary
                            }

                            Rectangle {
                                visible: attachmentsTriggerBtn.attachCount > 0
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                anchors.rightMargin: 3
                                anchors.bottomMargin: 3
                                width: Math.max(14, attachCountText.implicitWidth + 5)
                                height: 14
                                radius: 3
                                color: attachmentsTriggerBtn.isActive
                                       ? Qt.rgba(255, 255, 255, 0.26)
                                       : Theme.accent

                                Text {
                                    id: attachCountText
                                    anchors.centerIn: parent
                                    text: String(attachmentsTriggerBtn.attachCount)
                                    font.family: Theme.fontHeading
                                    font.pixelSize: 9
                                    font.bold: true
                                    color: "#FFFFFF"
                                }
                            }

                            MouseArea {
                                id: attachBtnMa
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (attachmentsPopover.visible) {
                                        attachmentsPopover.close()
                                    } else if (Date.now() - attachmentsTriggerBtn.lastPopoverClosedMs > 180) {
                                        attachmentsPopover.open()
                                    }
                                }
                            }

                            ToolTip {
                                id: attachTooltip
                                visible: attachBtnMa.containsMouse && !attachmentsPopover.visible
                                delay: 350
                                text: VoiceNoteController.isRecording
                                      ? "Recording Voice Note..."
                                      : (attachmentsTriggerBtn.attachCount > 0
                                         ? ("Attachments & Voice Notes (" + attachmentsTriggerBtn.attachCount + ")")
                                         : "Attachments & Voice Notes")
                                font.family: Theme.fontBody
                                font.pixelSize: 12
                                contentItem: Text {
                                    text: attachTooltip.text
                                    font: attachTooltip.font
                                    color: Theme.textPrimary
                                }
                                background: Rectangle {
                                    color: Theme.surface
                                    border.color: Theme.border
                                    border.width: Theme.borderWidth
                                    radius: Theme.radius
                                }
                            }
                        }

                        // Anchored Top-Right Dropdown Popover: Attachments Manager
                        Popup {
                            id: attachmentsPopover
                            parent: attachmentsTriggerBtn
                            width: Math.min(390, Math.max(240, editorHeaderRow.width))
                            x: Math.max(-attachmentsTriggerBtn.x, editorHeaderRow.width - attachmentsTriggerBtn.x - width)
                            y: attachmentsTriggerBtn.height + 8
                            modal: false
                            focus: true
                            dim: false
                            topPadding: 16
                            leftPadding: 16
                            rightPadding: 16 + Theme.shadowOffset + 1
                            bottomPadding: 16 + Theme.shadowOffset + 1
                            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
                            onClosed: attachmentsTriggerBtn.lastPopoverClosedMs = Date.now()

                            enter: Transition {
                                ParallelAnimation {
                                    NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
                                    NumberAnimation { property: "scale"; from: 0.96; to: 1.0; duration: 190; easing.type: Easing.OutCubic }
                                }
                            }

                            exit: Transition {
                                ParallelAnimation {
                                    NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 150; easing.type: Easing.OutCubic }
                                    NumberAnimation { property: "scale"; from: 1.0; to: 0.97; duration: 150; easing.type: Easing.OutCubic }
                                }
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

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Text {
                                        text: "Attachments"
                                        font.family: Theme.fontHeading
                                        font.pixelSize: 15
                                        font.bold: true
                                        color: Theme.textPrimary
                                    }

                                    NoteInfoBadge {
                                        visible: NoteManager.selectedAttachmentCount > 0
                                        label: String(NoteManager.selectedAttachmentCount)
                                        badgeColor: Theme.accent
                                    }

                                    Item { Layout.fillWidth: true }

                                    BIconButton {
                                        iconName: VoiceNoteController.isRecording ? "stop" : "mic"
                                        size: 30
                                        iconSize: 14
                                        buttonColor: VoiceNoteController.isRecording ? Theme.danger : Theme.surfaceAlt
                                        hoverButtonColor: VoiceNoteController.isRecording ? "#A93226" : Theme.accent
                                        iconColor: VoiceNoteController.isRecording ? "#FFFFFF" : Theme.textPrimary
                                        hoverIconColor: "#FFFFFF"
                                        tooltipText: VoiceNoteController.isRecording ? "Stop & Insert Voice Note" : "Record Voice Note"
                                        onClicked: {
                                            attachmentsPopover.close()
                                            root.toggleVoiceRecording()
                                        }
                                    }

                                    BButton {
                                        text: "+ Add"
                                        implicitHeight: 30 + 3
                                        onClicked: {
                                            attachmentsPopover.close()
                                            fileDialog.open()
                                        }
                                    }

                                    BIconButton {
                                        iconName: "x"
                                        size: 26
                                        iconSize: 11
                                        buttonColor: Theme.surfaceAlt
                                        iconColor: Theme.textPrimary
                                        onClicked: attachmentsPopover.close()
                                    }
                                }

                                Text {
                                    visible: NoteManager.selectedAttachmentCount === 0
                                    text: "No attachments yet. Drop files onto your note or click + Add."
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                    font.family: Theme.fontBody
                                    font.pixelSize: 12
                                    color: Theme.textSecondary
                                }

                                ListView {
                                    visible: NoteManager.selectedAttachmentCount > 0
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: Math.min(contentHeight, 240)
                                    clip: true
                                    spacing: 8
                                    model: attachmentsPopover.visible ? NoteManager.attachmentListModel : null
                                    ScrollBar.vertical: BScrollBar {
                                        id: attachmentsScrollBar
                                    }

                                    delegate: Rectangle {
                                        id: attachRow
                                        required property int attachmentId
                                        required property string fileName
                                        required property string filePath
                                        required property var addedDate
                                        required property string fileType

                                        width: Math.max(0, ListView.view.width - (attachmentsScrollBar.visible ? 16 : 0))
                                        height: 48
                                        radius: Theme.radius
                                        color: Theme.surfaceAlt
                                        border.width: Theme.borderWidth
                                        border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 10
                                            anchors.rightMargin: 8
                                            spacing: 8

                                            NoteInfoBadge {
                                                Layout.alignment: Qt.AlignVCenter
                                                label: attachRow.fileType === "Audio"
                                                       ? "VOICE"
                                                       : attachRow.fileType.toUpperCase().slice(0, 4)
                                                badgeColor: attachRow.fileType === "Pdf"
                                                            ? Theme.danger
                                                            : (attachRow.fileType === "Image"
                                                               ? Theme.accent
                                                               : (attachRow.fileType === "Audio"
                                                                  ? Theme.info
                                                                  : (attachRow.fileType === "Video" ? Theme.plum : Theme.slate)))
                                            }

                                            ColumnLayout {
                                                Layout.fillWidth: true
                                                spacing: 1

                                                Text {
                                                    Layout.fillWidth: true
                                                    text: attachRow.fileName
                                                    elide: Text.ElideMiddle
                                                    font.family: Theme.fontBody
                                                    font.pixelSize: 12
                                                    font.bold: true
                                                    color: Theme.textPrimary
                                                }

                                                Text {
                                                    Layout.fillWidth: true
                                                    text: attachRow.addedDate ? Qt.formatDateTime(attachRow.addedDate, "MMM d · h:mm ap") : ""
                                                    font.family: Theme.fontBody
                                                    font.pixelSize: 10
                                                    color: Theme.textSecondary
                                                }
                                            }

                                            BIconButton {
                                                readonly property bool isAudioRow: attachRow.fileType === "Audio"
                                                readonly property bool isVideoRow: attachRow.fileType === "Video"
                                                readonly property bool isRowPlaying: isAudioRow
                                                                                     && VoiceNoteController.activeFilePath === attachRow.filePath
                                                                                     && VoiceNoteController.isPlaying
                                                iconName: isAudioRow ? (isRowPlaying ? "pause" : "play") : (isVideoRow ? "play" : "chevron-right")
                                                size: 26
                                                iconSize: 11
                                                Layout.alignment: Qt.AlignVCenter
                                                buttonColor: isRowPlaying ? Theme.accent : Theme.surface
                                                iconColor: isRowPlaying ? "#FFFFFF" : Theme.textPrimary
                                                hoverButtonColor: Theme.accent
                                                hoverIconColor: "#FFFFFF"
                                                tooltipText: isAudioRow
                                                             ? (isRowPlaying ? "Pause Voice Note" : "Play Voice Note")
                                                             : (isVideoRow ? "Play Video" : "Open Attachment")
                                                onClicked: {
                                                    if (isAudioRow) {
                                                        VoiceNoteController.togglePlay(attachRow.filePath)
                                                    } else if (isVideoRow) {
                                                        attachmentsPopover.close()
                                                        videoPlayerModal.openVideo(attachRow.filePath, attachRow.fileName)
                                                    } else {
                                                        NoteManager.openAttachment(attachRow.filePath)
                                                    }
                                                }
                                            }

                                            BIconButton {
                                                iconName: "x"
                                                size: 26
                                                iconSize: 10
                                                Layout.alignment: Qt.AlignVCenter
                                                buttonColor: Theme.surface
                                                iconColor: Theme.textSecondary
                                                hoverButtonColor: Theme.danger
                                                hoverIconColor: "#FFFFFF"
                                                tooltipText: "Remove Attachment"
                                                onClicked: {
                                                    if (VoiceNoteController.activeFilePath === attachRow.filePath) {
                                                        VoiceNoteController.stopPlayback()
                                                    }
                                                    const refs = root.blockRefs || {}
                                                    const keys = Object.keys(refs)
                                                    for (let i = 0; i < keys.length; ++i) {
                                                        if (refs[keys[i]]) refs[keys[i]].removeAttachmentByPath(attachRow.filePath)
                                                    }
                                                    NoteManager.removeAttachment(attachRow.attachmentId)
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Top-Right Note Options Overflow Menu (Find, Pin, Organize, Export MD/PDF, Delete)
                    Item {
                        id: noteMoreTriggerBtn
                        readonly property int depthOffset: Theme.shadowOffset
                        readonly property bool isActive: noteMorePopover.visible
                        readonly property bool isPinned: Boolean(root.selectedNoteDetails.isPinned)
                        readonly property int faceWidth: 40
                        readonly property int faceHeight: 40
                        property double lastPopoverClosedMs: 0

                        Layout.alignment: Qt.AlignVCenter
                        implicitWidth: faceWidth + depthOffset
                        implicitHeight: faceHeight + depthOffset

                        Rectangle {
                            x: noteMoreTriggerBtn.depthOffset
                            y: noteMoreTriggerBtn.depthOffset
                            width: noteMoreTriggerBtn.faceWidth
                            height: noteMoreTriggerBtn.faceHeight
                            radius: Theme.radius
                            color: Theme.shadowInk
                        }

                        Rectangle {
                            width: noteMoreTriggerBtn.faceWidth
                            height: noteMoreTriggerBtn.faceHeight
                            radius: Theme.radius
                            color: {
                                const base = noteMoreTriggerBtn.isActive ? Theme.accent : Theme.surfaceAlt
                                if (moreBtnMa.containsMouse) {
                                    return Theme.isDarkMode ? Qt.lighter(base, 1.12) : Qt.darker(base, 1.06)
                                }
                                return base
                            }
                            border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border
                            border.width: Theme.borderWidth
                            clip: true

                            Behavior on color { ColorAnimation { duration: 170; easing.type: Easing.OutCubic } }

                            transform: Translate {
                                x: (moreBtnMa.pressed || noteMoreTriggerBtn.isActive) ? noteMoreTriggerBtn.depthOffset : (moreBtnMa.containsMouse ? -1 : 0)
                                y: (moreBtnMa.pressed || noteMoreTriggerBtn.isActive) ? noteMoreTriggerBtn.depthOffset : (moreBtnMa.containsMouse ? -1 : 0)
                                Behavior on x {
                                    NumberAnimation {
                                        duration: (moreBtnMa.pressed || noteMoreTriggerBtn.isActive) ? 110 : 170
                                        easing.type: Easing.OutCubic
                                    }
                                }
                                Behavior on y {
                                    NumberAnimation {
                                        duration: (moreBtnMa.pressed || noteMoreTriggerBtn.isActive) ? 110 : 170
                                        easing.type: Easing.OutCubic
                                    }
                                }
                            }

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
                                opacity: noteMoreTriggerBtn.isActive ? 0.24 : 0.16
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
                                opacity: noteMoreTriggerBtn.isActive ? 0.14 : 0.09
                            }

                            BIcon {
                                anchors.centerIn: parent
                                name: "more"
                                size: 18
                                color: noteMoreTriggerBtn.isActive ? "#FFFFFF" : Theme.textPrimary
                            }

                            // Subtle top-right corner dot when the note is pinned
                            Rectangle {
                                visible: noteMoreTriggerBtn.isPinned && !noteMoreTriggerBtn.isActive
                                anchors.top: parent.top
                                anchors.right: parent.right
                                anchors.topMargin: 5
                                anchors.rightMargin: 5
                                width: 6
                                height: 6
                                radius: 3
                                color: Theme.warning
                            }

                            MouseArea {
                                id: moreBtnMa
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    if (noteMorePopover.visible) {
                                        noteMorePopover.close()
                                    } else if (Date.now() - noteMoreTriggerBtn.lastPopoverClosedMs > 180) {
                                        noteMorePopover.open()
                                    }
                                }
                            }

                            ToolTip {
                                id: moreTooltip
                                visible: moreBtnMa.containsMouse && !noteMorePopover.visible
                                delay: 350
                                text: "Note Options (Find, Pin, Organize, Export, Delete)"
                                font.family: Theme.fontBody
                                font.pixelSize: 12
                                contentItem: Text {
                                    text: moreTooltip.text
                                    font: moreTooltip.font
                                    color: Theme.textPrimary
                                }
                                background: Rectangle {
                                    color: Theme.surface
                                    border.color: Theme.border
                                    border.width: Theme.borderWidth
                                    radius: Theme.radius
                                }
                            }
                        }

                        Popup {
                            id: noteMorePopover
                            parent: noteMoreTriggerBtn
                            width: 248
                            x: Math.max(-noteMoreTriggerBtn.x, editorHeaderRow.width - noteMoreTriggerBtn.x - width)
                            y: noteMoreTriggerBtn.height + 8
                            modal: false
                            focus: true
                            dim: false
                            topPadding: 14
                            leftPadding: 14
                            rightPadding: 14 + Theme.shadowOffset + 1
                            bottomPadding: 14 + Theme.shadowOffset + 1
                            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
                            onClosed: noteMoreTriggerBtn.lastPopoverClosedMs = Date.now()

                            enter: Transition {
                                ParallelAnimation {
                                    NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 180; easing.type: Easing.OutCubic }
                                    NumberAnimation { property: "scale"; from: 0.96; to: 1.0; duration: 180; easing.type: Easing.OutCubic }
                                }
                            }

                            exit: Transition {
                                ParallelAnimation {
                                    NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 140; easing.type: Easing.OutCubic }
                                    NumberAnimation { property: "scale"; from: 1.0; to: 0.97; duration: 140; easing.type: Easing.OutCubic }
                                }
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
                                spacing: 8

                                Text {
                                    text: "NOTE OPTIONS"
                                    font.family: Theme.fontHeading
                                    font.pixelSize: 10
                                    font.bold: true
                                    font.letterSpacing: 0.8
                                    color: Theme.textSecondary
                                }

                                BButton {
                                    fullWidth: true
                                    implicitHeight: 34 + 3
                                    iconName: "search"
                                    iconSize: 13
                                    fontSize: 12
                                    text: root.findBarOpen ? "Close Find (Ctrl+F)" : "Find in Note (Ctrl+F)"
                                    buttonColor: root.findBarOpen ? Theme.accent : Theme.surfaceAlt
                                    textColor: root.findBarOpen ? "#FFFFFF" : Theme.textPrimary
                                    onClicked: {
                                        noteMorePopover.close()
                                        root.findBarOpen = !root.findBarOpen
                                        if (root.findBarOpen) {
                                            Qt.callLater(() => {
                                                findInNoteInput.forceActiveFocus()
                                                findInNoteInput.selectAll()
                                            })
                                        } else {
                                            findInNoteInput.text = ""
                                            root.clearAllBlockFind()
                                        }
                                    }
                                }

                                BButton {
                                    fullWidth: true
                                    implicitHeight: 34 + 3
                                    iconName: "pin"
                                    iconSize: 13
                                    fontSize: 12
                                    text: noteMoreTriggerBtn.isPinned ? "Unpin Note" : "Pin Note"
                                    buttonColor: noteMoreTriggerBtn.isPinned ? Theme.warning : Theme.surfaceAlt
                                    textColor: noteMoreTriggerBtn.isPinned ? "#FFFFFF" : Theme.textPrimary
                                    onClicked: {
                                        noteMorePopover.close()
                                        NoteManager.toggleNotePinned(root.selectedNoteId)
                                    }
                                }

                                BButton {
                                    fullWidth: true
                                    implicitHeight: 34 + 3
                                    iconName: "settings"
                                    iconSize: 13
                                    fontSize: 12
                                    text: "Organize (Color & Tags)"
                                    buttonColor: Theme.surfaceAlt
                                    textColor: Theme.textPrimary
                                    onClicked: {
                                        noteMorePopover.close()
                                        root.refreshSelectedDetails()
                                        newTagInput.text = ""
                                        organizeModal.open()
                                    }
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 1
                                    color: Theme.border
                                    opacity: 0.16
                                }

                                Text {
                                    text: "EXPORT"
                                    font.family: Theme.fontHeading
                                    font.pixelSize: 10
                                    font.bold: true
                                    font.letterSpacing: 0.8
                                    color: Theme.textSecondary
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    BButton {
                                        Layout.fillWidth: true
                                        implicitHeight: 34 + 3
                                        iconName: "export"
                                        iconSize: 12
                                        fontSize: 12
                                        text: "Markdown"
                                        buttonColor: Theme.surfaceAlt
                                        textColor: Theme.textPrimary
                                        onClicked: {
                                            noteMorePopover.close()
                                            exportMarkdownDialog.open()
                                        }
                                    }

                                    BButton {
                                        Layout.fillWidth: true
                                        implicitHeight: 34 + 3
                                        iconName: "notes"
                                        iconSize: 12
                                        fontSize: 12
                                        text: "PDF"
                                        buttonColor: Theme.surfaceAlt
                                        textColor: Theme.textPrimary
                                        onClicked: {
                                            noteMorePopover.close()
                                            exportPdfDialog.open()
                                        }
                                    }
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 1
                                    color: Theme.border
                                    opacity: 0.16
                                }

                                BButton {
                                    fullWidth: true
                                    implicitHeight: 34 + 3
                                    iconName: "trash"
                                    iconSize: 13
                                    fontSize: 12
                                    text: "Delete Note"
                                    buttonColor: "#C0392B"
                                    textColor: "#FFFFFF"
                                    onClicked: {
                                        const deletedId = root.selectedNoteId
                                        const linkedIds = []
                                        for (let i = 0; i < root.linkedTasks.length; ++i) {
                                            const tid = Number(root.linkedTasks[i].taskId || 0)
                                            if (tid > 0) linkedIds.push(tid)
                                        }
                                        if (NoteManager.deleteNote(deletedId)) {
                                            VoiceNoteController.stopPlayback()
                                            if (VoiceNoteController.isRecording) VoiceNoteController.cancelRecording()
                                            root.lastDeletedLinkedTaskIds = linkedIds
                                            if (linkedTasksPopover.visible) linkedTasksPopover.close()
                                            if (attachmentsPopover.visible) attachmentsPopover.close()
                                            if (noteMorePopover.visible) noteMorePopover.close()
                                            if (layoutPopover.visible) layoutPopover.close()
                                            if (blockTintPopover.visible) blockTintPopover.close()
                                            if (editorContextMenu.visible) editorContextMenu.close()
                                            TaskManager.unlinkNoteFromAllTasks(deletedId)
                                            root.selectedNoteId = -1
                                            root.selectedNoteDetails = ({})
                                            root.linkedTasks = []
                                            root.unlinkedTasks = []
                                            root.zenMode = false
                                            root.findBarOpen = false
                                            findInNoteInput.text = ""
                                            titleField.text = ""
                                            root.activeBlock = null
                                            root.blockRefs = ({})
                                            root.blockHtmlMap = ({})
                                            root.noteRows = []
                                            root.totalWords = 0
                                            root.totalChars = 0
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Collapsible Formatting Bar (smooth drawer)
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: root.formatBarOpen ? formatBarFlow.implicitHeight : 0
                    opacity: root.formatBarOpen ? 1.0 : 0.0
                    visible: Layout.preferredHeight > 0.5 || opacity > 0.01
                    enabled: root.formatBarOpen
                    clip: true

                    Behavior on Layout.preferredHeight { NumberAnimation { duration: 210; easing.type: Easing.OutCubic } }
                    Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

                    Flow {
                        id: formatBarFlow
                        anchors.left: parent.left
                        anchors.right: parent.right
                        spacing: 6

                        Repeater {
                            model: [1, 2, 3, 4, 5]

                            TactileChip {
                                required property int modelData
                                label: "H" + modelData
                                tooltipText: "Heading " + modelData
                                active: root.editorHelper.headingLevel === modelData
                                onClicked: root.editorHelper.setHeadingLevel(root.editorHelper.headingLevel === modelData ? 0 : modelData)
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
                }

                // Collapsible Find-in-Note Bar (Ctrl+F, smooth drawer)
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: root.findBarOpen ? findBarRow.implicitHeight : 0
                    opacity: root.findBarOpen ? 1.0 : 0.0
                    visible: root.findBarOpen || Layout.preferredHeight > 0.5 || opacity > 0.01
                    enabled: root.findBarOpen
                    clip: true

                    Behavior on Layout.preferredHeight { NumberAnimation { duration: 210; easing.type: Easing.OutCubic } }
                    Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }

                    RowLayout {
                        id: findBarRow
                        anchors.left: parent.left
                        anchors.right: parent.right
                        spacing: 8

                        BTextInput {
                            id: findInNoteInput
                            placeholderText: "Find in note..."
                            Layout.fillWidth: true
                            implicitHeight: 34 + Theme.shadowOffset
                            onTextEdited: {
                                editorHelper.setFindQuery(text)
                                Qt.callLater(() => root.ensureCaretVisible(root.activeBlock))
                            }
                            onAccepted: {
                                editorHelper.findNext()
                                Qt.callLater(() => root.ensureCaretVisible(root.activeBlock))
                            }
                            Keys.onEscapePressed: {
                                root.findBarOpen = false
                                findInNoteInput.text = ""
                                root.clearAllBlockFind()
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
                            onClicked: {
                                editorHelper.findPrevious()
                                Qt.callLater(() => root.ensureCaretVisible(root.activeBlock))
                            }
                        }

                        BIconButton {
                            iconName: "chevron-right"
                            size: 32
                            iconSize: 13
                            buttonColor: Theme.surfaceAlt
                            iconColor: Theme.textPrimary
                            tooltipText: "Next Match"
                            onClicked: {
                                editorHelper.findNext()
                                Qt.callLater(() => root.ensureCaretVisible(root.activeBlock))
                            }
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
                                root.clearAllBlockFind()
                                noteEditor.forceActiveFocus()
                            }
                        }
                    }
                }

                // Live WhatsApp-Style Voice Recording Drawer (slides open while recording)
                Item {
                    Layout.fillWidth: true
                    Layout.preferredHeight: VoiceNoteController.isRecording ? 52 : 0
                    opacity: VoiceNoteController.isRecording ? 1.0 : 0.0
                    visible: Layout.preferredHeight > 0.5 || opacity > 0.01
                    enabled: VoiceNoteController.isRecording
                    clip: true

                    Behavior on Layout.preferredHeight { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
                    Behavior on opacity { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        height: 48
                        radius: Theme.radius
                        color: Qt.tint(Theme.surface, Qt.alpha(Theme.danger, Theme.isDarkMode ? 0.18 : 0.10))
                        border.width: Theme.borderWidth
                        border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 10
                            spacing: 10

                            // Pulsing live recording dot
                            Rectangle {
                                id: recPulseDot
                                Layout.preferredWidth: 10
                                Layout.preferredHeight: 10
                                radius: 5
                                color: Theme.danger

                                SequentialAnimation on opacity {
                                    running: VoiceNoteController.isRecording
                                    loops: Animation.Infinite
                                    NumberAnimation { from: 1.0; to: 0.25; duration: 550; easing.type: Easing.OutCubic }
                                    NumberAnimation { from: 0.25; to: 1.0; duration: 550; easing.type: Easing.OutCubic }
                                }
                            }

                            Text {
                                text: root.formatVoiceMs(VoiceNoteController.recordingMs)
                                font.family: Theme.fontMono
                                font.pixelSize: 13
                                font.bold: true
                                color: Theme.dangerText
                                Layout.minimumWidth: 40
                            }

                            // Live scrolling microphone waveform bars
                            Row {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 28
                                spacing: 3
                                clip: true

                                Repeater {
                                    model: VoiceNoteController.isRecording ? 32 : 0
                                    delegate: Rectangle {
                                        required property int index
                                        readonly property real lvl: (index < VoiceNoteController.liveLevels.length)
                                                                    ? Number(VoiceNoteController.liveLevels[index] || 0.1)
                                                                    : 0.1
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 3
                                        height: Math.max(4, Math.min(26, Math.round(lvl * 26)))
                                        radius: 1.5
                                        color: Theme.danger

                                        Behavior on height { NumberAnimation { duration: 60; easing.type: Easing.OutCubic } }
                                    }
                                }
                            }

                            BIconButton {
                                iconName: "trash"
                                size: 32
                                iconSize: 14
                                buttonColor: Theme.surfaceAlt
                                hoverButtonColor: Theme.danger
                                iconColor: Theme.textPrimary
                                hoverIconColor: "#FFFFFF"
                                tooltipText: "Cancel Recording"
                                onClicked: VoiceNoteController.cancelRecording()
                            }

                            BButton {
                                text: "Insert"
                                iconName: "check"
                                iconSize: 12
                                fontSize: 12
                                implicitHeight: 32 + 3
                                buttonColor: Theme.accent
                                textColor: "#FFFFFF"
                                onClicked: root.toggleVoiceRecording()
                            }
                        }
                    }
                }

                // Non-clickable info badges for assigned notebook & tags (linked tasks live in the top-right dropdown)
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
                            badgeColor: root.tagColor(modelData)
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
                    id: editorContainer
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    ScrollView {
                        id: editorScroll
                        anchors.fill: parent
                        contentWidth: availableWidth
                        clip: true

                        ScrollBar.vertical: BScrollBar { id: editorScrollBar }

                        Column {
                            id: matrixColumn
                            width: Math.max(0, editorScroll.availableWidth - (editorScrollBar.visible ? 16 : 0))
                            spacing: root.isSplitNote ? 12 : 0
                            bottomPadding: root.isSplitNote ? 24 : 12

                            Repeater {
                                id: rowsRepeater
                                model: root.noteRows

                                delegate: Item {
                                    id: rowDelegate
                                    required property var modelData
                                    required property int index
                                    readonly property int rIdx: index
                                    readonly property var rowCols: modelData.cols || []
                                    readonly property int colCount: rowCols.length
                                    readonly property real dividerWidth: 12
                                    property int weightTick: 0
                                    property real rowNaturalHeight: 130

                                    function recomputeRowHeight() {
                                        let maxH = root.isSplitNote ? 130 : Math.max(260, editorScroll.availableHeight - 16)
                                        for (let i = 0; i < rowCols.length; ++i) {
                                            const ref = root.blockRefs[String(rowCols[i].id || "")]
                                            if (ref && ref.implicitHeight > maxH) {
                                                maxH = ref.implicitHeight
                                            }
                                        }
                                        if (Math.abs(rowDelegate.rowNaturalHeight - maxH) > 0.5) {
                                            rowDelegate.rowNaturalHeight = maxH
                                        }
                                    }

                                    readonly property real totalWeight: {
                                        const _tick = weightTick
                                        let sum = 0.0
                                        for (let i = 0; i < rowCols.length; ++i) sum += Math.max(0.2, Number(rowCols[i].weight || 1.0))
                                        return Math.max(0.2, sum)
                                    }
                                    readonly property real usableRowWidth: Math.max(0, width - Math.max(0, colCount - 1) * dividerWidth)

                                    width: matrixColumn.width
                                    height: rowDelegate.rowNaturalHeight

                                    Row {
                                        id: rowContent
                                        width: parent.width
                                        height: rowDelegate.rowNaturalHeight
                                        spacing: 0

                                        Repeater {
                                            model: rowDelegate.rowCols

                                            delegate: Row {
                                                id: colSlot
                                                required property var modelData
                                                required property int index
                                                readonly property int cIdx: index
                                                readonly property string bid: String(modelData.id || "")
                                                readonly property real colWeight: {
                                                    const _tick = rowDelegate.weightTick
                                                    return Math.max(0.2, Number(modelData.weight || 1.0))
                                                }
                                                readonly property real computedW: Math.max(120, (colWeight / rowDelegate.totalWeight) * rowDelegate.usableRowWidth)

                                                // Subtle draggable vertical column divider between adjacent columns
                                                Item {
                                                    visible: colSlot.cIdx > 0
                                                    width: visible ? rowDelegate.dividerWidth : 0
                                                    height: Math.max(rowDelegate.rowNaturalHeight, 80)

                                                    Rectangle {
                                                        anchors.horizontalCenter: parent.horizontalCenter
                                                        anchors.top: parent.top
                                                        anchors.bottom: parent.bottom
                                                        anchors.topMargin: 6
                                                        anchors.bottomMargin: 6
                                                        width: (divMa.containsMouse || divMa.pressed) ? 3 : 1
                                                        radius: 1.5
                                                        color: (divMa.containsMouse || divMa.pressed)
                                                               ? Theme.accent
                                                               : Qt.alpha(Theme.border, Theme.isDarkMode ? 0.22 : 0.16)

                                                        Behavior on color { ColorAnimation { duration: 140; easing.type: Easing.OutCubic } }
                                                        Behavior on width { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                                                    }

                                                    MouseArea {
                                                        id: divMa
                                                        anchors.fill: parent
                                                        hoverEnabled: true
                                                        cursorShape: Qt.SplitHCursor
                                                        preventStealing: true

                                                        property real startSceneX: 0
                                                        property real startLeftW: 1.0
                                                        property real startRightW: 1.0

                                                        onPressed: function(mouse) {
                                                            startSceneX = divMa.mapToItem(null, mouse.x, 0).x
                                                            startLeftW = Math.max(0.2, Number(rowDelegate.rowCols[colSlot.cIdx - 1].weight || 1.0))
                                                            startRightW = Math.max(0.2, Number(rowDelegate.rowCols[colSlot.cIdx].weight || 1.0))
                                                            mouse.accepted = true
                                                        }

                                                        onPositionChanged: function(mouse) {
                                                            if (!(mouse.buttons & Qt.LeftButton)) return
                                                            const curX = divMa.mapToItem(null, mouse.x, 0).x
                                                            const rtlSign = root.LayoutMirroring.enabled ? -1 : 1
                                                            const dx = (curX - startSceneX) * rtlSign
                                                            const pairW = startLeftW + startRightW
                                                            const deltaWeight = (dx / Math.max(120, rowDelegate.usableRowWidth)) * rowDelegate.totalWeight
                                                            const minW = Math.max(0.25, pairW * 0.22)
                                                            const nextLeft = Math.max(minW, Math.min(pairW - minW, startLeftW + deltaWeight))
                                                            const nextRight = pairW - nextLeft

                                                            rowDelegate.rowCols[colSlot.cIdx - 1].weight = nextLeft
                                                            rowDelegate.rowCols[colSlot.cIdx].weight = nextRight
                                                            rowDelegate.weightTick += 1
                                                        }

                                                        onReleased: {
                                                            root.snapshotLiveBlocks()
                                                            root.persistMatrixNote()
                                                            root.scheduleVoiceOverlaySync()
                                                        }
                                                    }
                                                }

                                                NoteBlockEditor {
                                                    id: blockCell
                                                    width: colSlot.computedW
                                                    height: rowDelegate.colCount > 1 ? Math.max(implicitHeight, rowDelegate.rowNaturalHeight) : implicitHeight
                                                    minBlockHeight: root.isSplitNote ? 130 : Math.max(260, editorScroll.availableHeight - 16)
                                                    onImplicitHeightChanged: rowDelegate.recomputeRowHeight()

                                                    blockId: colSlot.bid
                                                    rowIndex: rowDelegate.rIdx
                                                    colIndex: colSlot.cIdx
                                                    rowColCount: rowDelegate.colCount
                                                    totalRowCount: root.noteRows.length
                                                    blockColorHex: String(colSlot.modelData.color || "")
                                                    tintedFill: blockColorHex.length > 0 ? root.subtleNoteCardColor(blockColorHex) : "transparent"
                                                    isSplitMode: root.isSplitNote
                                                    isActiveBlock: root.activeBlock === blockCell
                                                    initialHtml: String(root.blockHtmlMap[colSlot.bid] || "")
                                                    mentionPopupShowing: noteMentionPopup.shouldShow

                                                    Component.onCompleted: {
                                                        root.blockRefs[blockId] = blockCell
                                                        if (!root.activeBlock) root.activeBlock = blockCell
                                                        Qt.callLater(rowDelegate.recomputeRowHeight)
                                                        Qt.callLater(root.recomputeTotalStats)
                                                    }

                                                    Component.onDestruction: {
                                                        if (root.blockRefs[blockId] === blockCell) {
                                                            delete root.blockRefs[blockId]
                                                        }
                                                        if (root.activeBlock === blockCell) {
                                                            root.activeBlock = null
                                                        }
                                                    }

                                                    onActivated: function(ref) {
                                                        const changed = root.activeBlock !== ref
                                                        root.activeBlock = ref
                                                        if (changed && root.findBarOpen && findInNoteInput.text.length > 0 && ref && ref.helper) {
                                                            ref.helper.setFindQuery(findInNoteInput.text)
                                                        }
                                                    }

                                                    onCaretRectMoved: function(ref) {
                                                        if (root.activeBlock === ref) {
                                                            root.ensureCaretVisible(ref)
                                                        }
                                                    }

                                                    onHtmlEdited: function(bid, html) {
                                                        root.blockHtmlMap[bid] = html
                                                        root.persistMatrixNote()
                                                        // If user deleted a currently playing voice note via Backspace/Delete/Cut, stop playback
                                                        const playingPath = VoiceNoteController.activeFilePath
                                                        if (playingPath && playingPath.length > 0) {
                                                            let stillPresent = false
                                                            for (let r = 0; r < root.noteRows.length && !stillPresent; ++r) {
                                                                const cols = root.noteRows[r].cols || []
                                                                for (let c = 0; c < cols.length && !stillPresent; ++c) {
                                                                    const bRef = root.blockRefs[cols[c].id]
                                                                    const vList = (bRef && bRef.helper) ? (bRef.helper.voiceNotes || []) : []
                                                                    for (let v = 0; v < vList.length; ++v) {
                                                                        if (String(vList[v].filePath || "") === playingPath) {
                                                                            stillPresent = true
                                                                            break
                                                                        }
                                                                    }
                                                                }
                                                            }
                                                            if (!stillPresent) {
                                                                VoiceNoteController.stopPlayback()
                                                            }
                                                        }
                                                    }

                                                    onStatsUpdated: root.recomputeTotalStats()

                                                    onMentionStateChanged: function(ref) {
                                                        if (root.activeBlock !== ref) root.activeBlock = ref
                                                        root.mentionSelectedIndex = 0
                                                        root.refreshMentionMatches()
                                                    }

                                                    onMentionKeyAction: function(action) {
                                                        if (action === "space") {
                                                            root.tryCommitMentionOnSpace()
                                                        } else if (action === "down" && root.mentionMatches.length > 0) {
                                                            root.mentionSelectedIndex = (root.mentionSelectedIndex + 1) % root.mentionMatches.length
                                                        } else if (action === "up" && root.mentionMatches.length > 0) {
                                                            root.mentionSelectedIndex = (root.mentionSelectedIndex - 1 + root.mentionMatches.length) % root.mentionMatches.length
                                                        } else if (action === "commit") {
                                                            root.commitSelectedNoteMention(root.mentionSelectedIndex)
                                                        }
                                                    }

                                                    onLinkActivated: function(link) { root.activateEditorLink(link) }
                                                    onVideoRequested: function(fp, title) { videoPlayerModal.openVideo(fp, title) }

                                                    onContextMenuRequested: function(ref, ctx, sx, sy) {
                                                        root.activeBlock = ref
                                                        const pt = editorContainer.mapFromItem(null, sx, sy)
                                                        root.openEditorContextMenu(ctx, pt.x, pt.y)
                                                    }

                                                    onSplitRightRequested: function(ri, ci) { root.splitColumn(ri, ci, "right", "") }
                                                    onAddRowBelowRequested: function(ri) { root.addRowBelow(ri, 1) }
                                                    onRemoveBlockRequested: function(ri, ci) { root.removeOrMergeBlock(ri, ci) }

                                                    onTintClicked: function(ri, ci, sx, sy) {
                                                        root.tintTargetRow = ri
                                                        root.tintTargetCol = ci
                                                        const pt = editorContainer.mapFromItem(null, sx, sy)
                                                        const clampTint = () => {
                                                            const pw = Math.max(180, blockTintPopover.width)
                                                            const ph = Math.max(120, blockTintPopover.height)
                                                            blockTintPopover.x = Math.max(8, Math.min(editorContainer.width - pw - 8, pt.x - pw + 24))
                                                            blockTintPopover.y = Math.max(8, Math.min(editorContainer.height - ph - 8, pt.y + 6))
                                                        }
                                                        clampTint()
                                                        blockTintPopover.open()
                                                        Qt.callLater(clampTint)
                                                    }

                                                    onOsFilesDropped: function(ref, urls) {
                                                        root.activeBlock = ref
                                                        for (let i = 0; i < urls.length; ++i) {
                                                            root.attachAtCursor(urls[i])
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            // Subtle bottom "+ Add Section" button shown only in Split Mode
                            Item {
                                visible: root.isSplitNote
                                width: matrixColumn.width
                                height: 34

                                Rectangle {
                                    anchors.centerIn: parent
                                    implicitWidth: addSecRow.implicitWidth + 20
                                    implicitHeight: 26
                                    radius: Theme.radius
                                    color: addSecHover.hovered ? Theme.surfaceAlt : "transparent"
                                    border.width: 1
                                    border.color: addSecHover.hovered ? Theme.border : Qt.alpha(Theme.border, 0.20)

                                    Behavior on color { ColorAnimation { duration: 150; easing.type: Easing.OutCubic } }

                                    RowLayout {
                                        id: addSecRow
                                        anchors.centerIn: parent
                                        spacing: 6

                                        BIcon {
                                            name: "plus"
                                            size: 11
                                            color: addSecHover.hovered ? Theme.accent : Theme.textSecondary
                                        }

                                        Text {
                                            text: "Add Section Below"
                                            font.family: Theme.fontHeading
                                            font.pixelSize: 11
                                            font.bold: true
                                            color: addSecHover.hovered ? Theme.textPrimary : Theme.textSecondary
                                        }
                                    }

                                    HoverHandler { id: addSecHover; cursorShape: Qt.PointingHandCursor }
                                    TapHandler { onTapped: root.addRowBelow(root.noteRows.length - 1, 1) }
                                }
                            }
                        }
                    }

                    // Compact Per-Block Tint Color Picker Popover
                    Popup {
                        id: blockTintPopover
                        parent: editorContainer
                        width: 210
                        modal: false
                        focus: true
                        dim: false
                        padding: 12
                        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                        onClosed: {
                            if (root.pendingFocusBlockId.length > 0) {
                                blockFocusTimer.restart()
                            }
                        }

                        background: Item {
                            Rectangle {
                                x: 3
                                y: 3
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
                                border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border
                            }
                        }

                        contentItem: ColumnLayout {
                            spacing: 8

                            Text {
                                text: "SECTION TINT"
                                font.family: Theme.fontHeading
                                font.pixelSize: 10
                                font.bold: true
                                font.letterSpacing: 0.8
                                color: Theme.textSecondary
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 5
                                columnSpacing: 6
                                rowSpacing: 6

                                Repeater {
                                    model: root.noteColorOptions.slice(0, 15)
                                    delegate: Rectangle {
                                        id: tintSwatch
                                        required property var modelData
                                        readonly property string swHex: String(modelData.hex || "")

                                        Layout.preferredWidth: 30
                                        Layout.preferredHeight: 26
                                        radius: 4
                                        color: swHex.length > 0 ? swHex : Theme.surfaceAlt
                                        border.width: tintSwHover.hovered ? 2 : 1.5
                                        border.color: tintSwHover.hovered ? Theme.accent : (Theme.isDarkMode ? "#0A0B0D" : Theme.border)

                                        BIcon {
                                            visible: tintSwatch.swHex.length === 0
                                            anchors.centerIn: parent
                                            name: "x"
                                            size: 10
                                            color: Theme.textSecondary
                                        }

                                        HoverHandler { id: tintSwHover; cursorShape: Qt.PointingHandCursor }
                                        TapHandler {
                                            onTapped: {
                                                root.setBlockColor(root.tintTargetRow, root.tintTargetCol, tintSwatch.swHex)
                                                blockTintPopover.close()
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // 3D Paper & Ink Right-Click Context Menu (adapts to Attachments, #/@ Tags, and Text)
                    Popup {
                        id: editorContextMenu
                        parent: editorContainer
                        readonly property string ctxKind: String(root.editorContextInfo.kind || "text")
                        readonly property bool hasSelection: noteEditor.selectionStart !== noteEditor.selectionEnd

                        width: ctxKind === "text" ? 296 : 236
                        modal: false
                        focus: true
                        dim: false
                        topPadding: 12
                        leftPadding: 12
                        rightPadding: 12 + Theme.shadowOffset + 1
                        bottomPadding: 12 + Theme.shadowOffset + 1
                        closePolicy: (attachColorList.expanded || attachFooterColorList.expanded)
                                     ? Popup.NoAutoClose
                                     : (Popup.CloseOnEscape | Popup.CloseOnPressOutside)
                        onAboutToHide: root.resetEditorContextDropdowns()
                        onClosed: root.resetEditorContextDropdowns()

                        enter: Transition {
                            ParallelAnimation {
                                NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 170; easing.type: Easing.OutCubic }
                                NumberAnimation { property: "scale"; from: 0.96; to: 1.0; duration: 170; easing.type: Easing.OutCubic }
                            }
                        }

                        exit: Transition {
                            ParallelAnimation {
                                NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 130; easing.type: Easing.OutCubic }
                                NumberAnimation { property: "scale"; from: 1.0; to: 0.97; duration: 130; easing.type: Easing.OutCubic }
                            }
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
                            spacing: 10

                            // ---- ATTACHMENT MENU ----
                            ColumnLayout {
                                visible: editorContextMenu.ctxKind === "attachment"
                                Layout.fillWidth: true
                                spacing: 10

                                Text {
                                    Layout.fillWidth: true
                                    Layout.leftMargin: 4
                                    Layout.rightMargin: 4
                                    text: String(root.editorContextInfo.label || "Attachment")
                                    horizontalAlignment: Text.AlignHCenter
                                    elide: Text.ElideMiddle
                                    font.family: Theme.fontHeading
                                    font.pixelSize: 13
                                    font.bold: true
                                    color: Theme.textPrimary
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 1
                                    color: Theme.border
                                    opacity: 0.16
                                }

                                BButton {
                                    fullWidth: true
                                    implicitHeight: 34 + 3
                                    iconName: Boolean(root.editorContextInfo.isAudio)
                                              ? (VoiceNoteController.activeFilePath === String(root.editorContextInfo.filePath || "") && VoiceNoteController.isPlaying ? "pause" : "play")
                                              : (Boolean(root.editorContextInfo.isVideo) ? "play" : "export")
                                    iconSize: 13
                                    fontSize: 12
                                    text: Boolean(root.editorContextInfo.isAudio)
                                          ? (VoiceNoteController.activeFilePath === String(root.editorContextInfo.filePath || "") && VoiceNoteController.isPlaying ? "Pause Voice Note" : "Play Voice Note")
                                          : (Boolean(root.editorContextInfo.isVideo) ? "Play Video" : "Open File")
                                    buttonColor: Theme.surfaceAlt
                                    textColor: Theme.textPrimary
                                    onClicked: {
                                        const isAud = Boolean(root.editorContextInfo.isAudio)
                                        const isVid = Boolean(root.editorContextInfo.isVideo)
                                        const fp = String(root.editorContextInfo.filePath || "")
                                        const lbl = String(root.editorContextInfo.label || "Video")
                                        const href = String(root.editorContextInfo.href || "")
                                        editorContextMenu.close()
                                        if (isAud && fp.length > 0) {
                                            VoiceNoteController.togglePlay(fp)
                                        } else if (isVid && fp.length > 0) {
                                            videoPlayerModal.openVideo(fp, lbl)
                                        } else if (href.length > 0) {
                                            NoteManager.openAttachment(href)
                                        }
                                    }
                                }

                                BExpandableList {
                                    id: attachColorList
                                    visible: Boolean(root.editorContextInfo.isCardThumb)
                                    label: Boolean(root.editorContextInfo.isAudio) ? "Accent" : "Badge"
                                    model: root.badgeColorOptions
                                    selectedIndex: root.noteColorIndexForHex(root.editorContextInfo.badgeColor || "")
                                    onExpandedChanged: {
                                        if (expanded) {
                                            attachFooterColorList.expanded = false
                                        }
                                    }
                                    onItemSelected: function(idx, item) {
                                        const hex = item && item.hex ? String(item.hex) : ""
                                        const prevHex = String(root.editorContextInfo.badgeColor || "")
                                        const fp = String(root.editorContextInfo.filePath || "")
                                        const blockPos = Number(root.editorContextInfo.blockPos || 0)
                                        const footerHex = String(root.editorContextInfo.footerColor || "")
                                        const isAud = Boolean(root.editorContextInfo.isAudio)
                                        editorContextMenu.close()
                                        if (hex.toLowerCase() === prevHex.toLowerCase() || fp.length === 0) return
                                        const resolvedBadge = hex.length > 0 ? hex : Theme.accent
                                        root.preserveEditorScroll(() => {
                                            if (isAud || NoteManager.recolorAttachmentThumbnail(fp, Theme.isDarkMode, resolvedBadge, footerHex)) {
                                                editorHelper.setAttachmentColors(blockPos, fp, hex, footerHex)
                                            }
                                        })
                                        root.editorContextInfo = Object.assign({}, root.editorContextInfo, { badgeColor: hex })
                                    }
                                }

                                BExpandableList {
                                    id: attachFooterColorList
                                    visible: Boolean(root.editorContextInfo.isCardThumb)
                                    label: "Card"
                                    model: root.noteColorOptions
                                    selectedIndex: root.noteColorIndexForHex(root.editorContextInfo.footerColor || "")
                                    onExpandedChanged: {
                                        if (expanded) {
                                            attachColorList.expanded = false
                                        }
                                    }
                                    onItemSelected: function(idx, item) {
                                        const hex = item && item.hex ? String(item.hex) : ""
                                        const prevHex = String(root.editorContextInfo.footerColor || "")
                                        const fp = String(root.editorContextInfo.filePath || "")
                                        const blockPos = Number(root.editorContextInfo.blockPos || 0)
                                        const badgeHex = String(root.editorContextInfo.badgeColor || "")
                                        const isAud = Boolean(root.editorContextInfo.isAudio)
                                        editorContextMenu.close()
                                        if (hex.toLowerCase() === prevHex.toLowerCase() || fp.length === 0) return
                                        const resolvedBadge = badgeHex.length > 0 ? badgeHex : Theme.accent
                                        root.preserveEditorScroll(() => {
                                            if (isAud || NoteManager.recolorAttachmentThumbnail(fp, Theme.isDarkMode, resolvedBadge, hex)) {
                                                editorHelper.setAttachmentColors(blockPos, fp, badgeHex, hex)
                                            }
                                        })
                                        root.editorContextInfo = Object.assign({}, root.editorContextInfo, { footerColor: hex })
                                    }
                                }

                                BButton {
                                    fullWidth: true
                                    implicitHeight: 34 + 3
                                    iconName: "trash"
                                    iconSize: 13
                                    fontSize: 12
                                    text: "Remove Attachment"
                                    buttonColor: "#C0392B"
                                    textColor: "#FFFFFF"
                                    onClicked: {
                                        const fp = String(root.editorContextInfo.filePath || "")
                                        editorContextMenu.close()
                                        if (fp.length > 0) {
                                            if (VoiceNoteController.activeFilePath === fp) {
                                                VoiceNoteController.stopPlayback()
                                            }
                                            editorHelper.removeAttachmentFromDocument(fp)
                                            NoteManager.removeAttachmentByPath(fp)
                                        }
                                    }
                                }
                            }

                            // ---- INLINE #NOTE / @TASK TAG MENU ----
                            ColumnLayout {
                                visible: editorContextMenu.ctxKind === "noteLink" || editorContextMenu.ctxKind === "taskLink"
                                Layout.fillWidth: true
                                spacing: 10

                                Text {
                                    Layout.fillWidth: true
                                    Layout.leftMargin: 4
                                    Layout.rightMargin: 4
                                    text: String(root.editorContextInfo.label || "")
                                    horizontalAlignment: Text.AlignHCenter
                                    elide: Text.ElideRight
                                    font.family: Theme.fontHeading
                                    font.pixelSize: 13
                                    font.bold: true
                                    color: Theme.textPrimary
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 1
                                    color: Theme.border
                                    opacity: 0.16
                                }

                                BButton {
                                    fullWidth: true
                                    implicitHeight: 34 + 3
                                    iconName: editorContextMenu.ctxKind === "taskLink" ? "check" : "notes"
                                    iconSize: 13
                                    fontSize: 12
                                    text: editorContextMenu.ctxKind === "taskLink" ? "Open Task" : "Open Note"
                                    buttonColor: Theme.surfaceAlt
                                    textColor: Theme.textPrimary
                                    onClicked: {
                                        const href = String(root.editorContextInfo.href || "")
                                        editorContextMenu.close()
                                        root.activateEditorLink(href)
                                    }
                                }

                                BButton {
                                    fullWidth: true
                                    implicitHeight: 34 + 3
                                    iconName: "trash"
                                    iconSize: 13
                                    fontSize: 12
                                    text: "Remove Tag"
                                    buttonColor: "#C0392B"
                                    textColor: "#FFFFFF"
                                    onClicked: {
                                        const s = Number(root.editorContextInfo.fragStart || 0)
                                        const e = Number(root.editorContextInfo.fragEnd || 0)
                                        editorContextMenu.close()
                                        editorHelper.removeFragmentAt(s, e)
                                    }
                                }
                            }

                            // ---- TEXT & PARAGRAPH MENU ----
                            ColumnLayout {
                                visible: editorContextMenu.ctxKind === "text"
                                Layout.fillWidth: true
                                spacing: 8

                                // Cut / Copy / Paste row
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6

                                    TactileChip {
                                        Layout.fillWidth: true
                                        label: "Cut"
                                        opacity: editorContextMenu.hasSelection ? 1.0 : 0.45
                                        enabled: editorContextMenu.hasSelection
                                        onClicked: {
                                            noteEditor.cut()
                                            editorContextMenu.close()
                                        }
                                    }
                                    TactileChip {
                                        Layout.fillWidth: true
                                        label: "Copy"
                                        opacity: editorContextMenu.hasSelection ? 1.0 : 0.45
                                        enabled: editorContextMenu.hasSelection
                                        onClicked: {
                                            noteEditor.copy()
                                            editorContextMenu.close()
                                        }
                                    }
                                    TactileChip {
                                        Layout.fillWidth: true
                                        label: "Paste"
                                        onClicked: {
                                            noteEditor.paste()
                                            editorContextMenu.close()
                                        }
                                    }
                                }

                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 1
                                    color: Theme.border
                                    opacity: 0.14
                                }

                                Text {
                                    Layout.leftMargin: 4
                                    text: "STYLE"
                                    font.family: Theme.fontHeading
                                    font.pixelSize: 10
                                    font.bold: true
                                    font.letterSpacing: 0.9
                                    color: Theme.textSecondary
                                }

                                Flow {
                                    Layout.fillWidth: true
                                    spacing: 6

                                    TactileChip {
                                        label: "B"
                                        active: editorHelper.bold
                                        onClicked: editorHelper.toggleBold()
                                    }
                                    TactileChip {
                                        label: "I"
                                        active: editorHelper.italic
                                        onClicked: editorHelper.toggleItalic()
                                    }
                                    TactileChip {
                                        label: "U"
                                        active: editorHelper.underline
                                        onClicked: editorHelper.toggleUnderline()
                                    }
                                    TactileChip {
                                        label: "S"
                                        active: editorHelper.strikeout
                                        onClicked: editorHelper.toggleStrikeout()
                                    }
                                    TactileChip {
                                        label: "</>"
                                        active: editorHelper.inlineCode
                                        activeColor: Theme.slate
                                        onClicked: editorHelper.toggleInlineCode(Theme.isDarkMode ? "#2E323A" : "#E6DFD1")
                                    }
                                    TactileChip {
                                        label: "Highlight"
                                        active: editorHelper.highlighted
                                        activeColor: Theme.warning
                                        onClicked: editorHelper.toggleHighlight(
                                            Theme.isDarkMode
                                            ? Qt.rgba(0.87, 0.59, 0.23, 0.35)
                                            : Qt.rgba(0.95, 0.84, 0.42, 0.55)
                                        )
                                    }
                                }

                                Text {
                                    Layout.leftMargin: 4
                                    text: "HEADING"
                                    font.family: Theme.fontHeading
                                    font.pixelSize: 10
                                    font.bold: true
                                    font.letterSpacing: 0.9
                                    color: Theme.textSecondary
                                }

                                Flow {
                                    Layout.fillWidth: true
                                    spacing: 6

                                    TactileChip {
                                        label: "Body"
                                        active: root.editorHelper.headingLevel === 0
                                        onClicked: root.editorHelper.setHeadingLevel(0)
                                    }
                                    Repeater {
                                        model: [1, 2, 3, 4, 5]
                                        delegate: TactileChip {
                                            required property int modelData
                                            label: "H" + modelData
                                            active: root.editorHelper.headingLevel === modelData
                                            onClicked: root.editorHelper.setHeadingLevel(root.editorHelper.headingLevel === modelData ? 0 : modelData)
                                        }
                                    }
                                }

                                Text {
                                    Layout.leftMargin: 4
                                    text: "LIST"
                                    font.family: Theme.fontHeading
                                    font.pixelSize: 10
                                    font.bold: true
                                    font.letterSpacing: 0.9
                                    color: Theme.textSecondary
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6

                                    TactileChip {
                                        Layout.fillWidth: true
                                        label: "• Bullet"
                                        active: editorHelper.listStyle === 1
                                        onClicked: editorHelper.toggleList(1)
                                    }
                                    TactileChip {
                                        Layout.fillWidth: true
                                        label: "1. Numbered"
                                        active: editorHelper.listStyle === 2
                                        onClicked: editorHelper.toggleList(2)
                                    }
                                }

                                BButton {
                                    visible: editorContextMenu.hasSelection
                                    fullWidth: true
                                    implicitHeight: 34 + 3
                                    iconName: "check"
                                    iconSize: 13
                                    fontSize: 12
                                    text: "Create Task from Selection"
                                    buttonColor: Theme.accent
                                    textColor: "#FFFFFF"
                                    onClicked: {
                                        const sel = (noteEditor.selectedText || "").replace(/\s+/g, " ").trim()
                                        editorContextMenu.close()
                                        if (sel.length > 0 && root.selectedNoteId > 0) {
                                            const tid = TaskManager.createTaskLinkedToNote(sel, root.selectedNoteId, root.todayIsoDate(), 1)
                                            if (tid > 0) {
                                                root.showStatusBanner("Created linked task: " + sel)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Floating #NoteLink & @TaskLink Autocomplete Picker (non-focus-stealing, smooth fade + scale)
                    Item {
                        id: noteMentionPopup
                        z: 50
                        readonly property bool isTaskMention: editorHelper.mentionTrigger === "@"
                        readonly property bool hasCustomBadge: root.mentionMatches.length === 0 && editorHelper.noteMentionQuery.trim().length > 0
                        readonly property bool shouldShow: editorHelper.noteMentionActive
                                                           && (root.mentionMatches.length > 0 || hasCustomBadge)
                                                           && noteEditor.activeFocus
                        opacity: shouldShow ? 1.0 : 0.0
                        scale: shouldShow ? 1.0 : 0.96
                        visible: opacity > 0.01
                        enabled: shouldShow
                        transformOrigin: Item.TopLeft

                        Behavior on opacity { NumberAnimation { duration: 165; easing.type: Easing.OutCubic } }
                        Behavior on scale { NumberAnimation { duration: 175; easing.type: Easing.OutCubic } }
                        readonly property point mappedCaret: noteEditor.mapToItem(editorContainer, noteEditor.cursorRectangle.x, noteEditor.cursorRectangle.y)
                        readonly property real caretX: mappedCaret.x
                        readonly property real caretTopY: mappedCaret.y
                        readonly property real caretBottomY: caretTopY + noteEditor.cursorRectangle.height

                        width: Math.min(270, Math.max(180, editorContainer.width - 16))
                        height: mentionCol.implicitHeight + 16 + Theme.shadowOffset
                        x: Math.max(8, Math.min(caretX, editorContainer.width - width - 8))
                        y: (caretBottomY + 6 + height <= editorContainer.height - 8)
                           ? (caretBottomY + 6)
                           : Math.max(8, caretTopY - height - 6)

                        Rectangle {
                            x: Theme.shadowOffset
                            y: Theme.shadowOffset
                            width: Math.max(0, parent.width - Theme.shadowOffset)
                            height: Math.max(0, parent.height - Theme.shadowOffset)
                            radius: Theme.radius
                            color: Theme.shadowInk
                        }

                        Rectangle {
                            width: Math.max(0, parent.width - Theme.shadowOffset)
                            height: Math.max(0, parent.height - Theme.shadowOffset)
                            radius: Theme.radius
                            color: Theme.surface
                            border.width: Theme.borderWidth
                            border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border
                            clip: true

                            ColumnLayout {
                                id: mentionCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 8
                                spacing: 4

                                Text {
                                    text: noteMentionPopup.isTaskMention
                                          ? (noteMentionPopup.hasCustomBadge ? "INSERT TASK BADGE" : "LINK TASK")
                                          : (noteMentionPopup.hasCustomBadge ? "INSERT BADGE" : "LINK NOTE")
                                    font.family: Theme.fontHeading
                                    font.pixelSize: 10
                                    font.bold: true
                                    font.letterSpacing: 1
                                    color: Theme.textSecondary
                                    Layout.leftMargin: 6
                                    Layout.bottomMargin: 2
                                }

                                // Fallback custom/uncreated badge option when no existing note/task matches
                                Rectangle {
                                    visible: noteMentionPopup.hasCustomBadge
                                    Layout.fillWidth: true
                                    implicitHeight: 34
                                    radius: Math.max(4, Theme.radius - 1)
                                    color: Theme.slate
                                    border.width: 1.5
                                    border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 8
                                        spacing: 8

                                        BIcon {
                                            name: "plus"
                                            size: 12
                                            color: "#FFFFFF"
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: (editorHelper.mentionTrigger || "#") + editorHelper.noteMentionQuery.trim()
                                            elide: Text.ElideRight
                                            font.family: Theme.fontBody
                                            font.pixelSize: 13
                                            font.bold: true
                                            color: "#FFFFFF"
                                        }
                                    }

                                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                                    TapHandler {
                                        onTapped: root.commitSelectedNoteMention(-1)
                                    }
                                }

                                Repeater {
                                    model: root.mentionMatches

                                    delegate: Rectangle {
                                        id: mentionRow
                                        required property var modelData
                                        required property int index
                                        readonly property bool isCurrent: index === root.mentionSelectedIndex
                                        readonly property string itemHex: String(modelData.colorHex || "")
                                        readonly property bool itemDone: noteMentionPopup.isTaskMention && Boolean(modelData.isCompleted)

                                        Layout.fillWidth: true
                                        implicitHeight: 34
                                        radius: Math.max(4, Theme.radius - 1)
                                        color: isCurrent
                                               ? (noteMentionPopup.isTaskMention
                                                  ? root.taskMentionColor(itemHex)
                                                  : (itemHex.length > 0 ? itemHex : Theme.accent))
                                               : (mentionHover.hovered ? Theme.surfaceAlt : "transparent")
                                        border.width: isCurrent ? 1.5 : 0
                                        border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

                                        Behavior on color { ColorAnimation { duration: 150; easing.type: Easing.OutCubic } }

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 8
                                            anchors.rightMargin: 8
                                            spacing: 8

                                            BIcon {
                                                name: noteMentionPopup.isTaskMention ? "check" : "notes"
                                                size: 13
                                                color: mentionRow.isCurrent
                                                       ? "#FFFFFF"
                                                       : (mentionRow.itemHex.length > 0 ? mentionRow.itemHex : Theme.textSecondary)
                                            }

                                            Text {
                                                Layout.fillWidth: true
                                                text: String(mentionRow.modelData.title || (noteMentionPopup.isTaskMention ? "Untitled Task" : "Untitled Note"))
                                                elide: Text.ElideRight
                                                font.family: Theme.fontBody
                                                font.pixelSize: 13
                                                font.bold: mentionRow.isCurrent
                                                font.strikeout: mentionRow.itemDone
                                                color: mentionRow.isCurrent ? "#FFFFFF" : (mentionRow.itemDone ? Theme.textSecondary : Theme.textPrimary)
                                            }
                                        }

                                        HoverHandler {
                                            id: mentionHover
                                            cursorShape: Qt.PointingHandCursor
                                            onHoveredChanged: {
                                                if (hovered) root.mentionSelectedIndex = mentionRow.index
                                            }
                                        }

                                        TapHandler {
                                            onTapped: root.commitSelectedNoteMention(mentionRow.index)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Subtle grouped word/char/reading-time stats badge (aggregated across all note sections)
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
                                const w = root.totalWords
                                const c = root.totalChars
                                const wLabel = w + (w === 1 ? " word" : " words")
                                const cLabel = c + (c === 1 ? " char" : " chars")
                                const mins = Math.max(1, Math.ceil(w / 200))
                                if (w === 0) return wLabel + "  ·  " + cLabel
                                return wLabel + "  ·  " + cLabel + "  ·  " + mins + " min read"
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
        focus: true
        topPadding: 20
        leftPadding: 20
        rightPadding: 20 + Theme.shadowOffset + 1
        bottomPadding: 20 + Theme.shadowOffset + 1
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        onClosed: {
            if (root.pendingFocusBlockId.length > 0) {
                blockFocusTimer.restart()
            }
        }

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
                        if (newId > 0) {
                            root.openNoteById(newId)
                            const firstId = (root.noteRows.length > 0 && root.noteRows[0].cols && root.noteRows[0].cols.length > 0)
                                            ? root.noteRows[0].cols[0].id
                                            : ""
                            root.scheduleFocusBlock(firstId)
                        }
                        newNoteModal.close()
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
        focus: true
        topPadding: 20
        leftPadding: 20
        rightPadding: 20 + Theme.shadowOffset + 1
        bottomPadding: 20 + Theme.shadowOffset + 1
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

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
        focus: true
        topPadding: 20
        leftPadding: 20
        rightPadding: 20 + Theme.shadowOffset + 1
        bottomPadding: 20 + Theme.shadowOffset + 1
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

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
                        activeColor: root.tagColor(modelData)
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
                    ScrollBar.vertical: BScrollBar {
                        id: organizeTagsScrollBar
                    }

                    delegate: Rectangle {
                        id: tagManageRow
                        required property string modelData
                        width: Math.max(0, ListView.view.width - (organizeTagsScrollBar.visible ? 16 : 0))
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
                                color: root.tagColor(tagManageRow.modelData)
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

    // ============================================================
    // In-App Video Player Modal (replaces external video app launch)
    // ============================================================
    VideoPlayerModal {
        id: videoPlayerModal
    }

    // ============================================================
    // Floating 3D Undo-Delete & Export Status Toast (bottom-center)
    // ============================================================
    Item {
        id: notesToastContainer
        readonly property bool showingUndo: NoteManager.canUndo
        readonly property bool showingStatus: !showingUndo && root.statusBannerText.length > 0
        readonly property bool active: showingUndo || showingStatus

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: active ? 22 : -60
        z: 60
        opacity: active ? 1.0 : 0.0
        visible: opacity > 0.01
        implicitWidth: Math.min(root.width - 48, Math.max(300, notesToastRow.implicitWidth + 32))
        implicitHeight: 48 + Theme.shadowOffset

        Behavior on anchors.bottomMargin { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
        Behavior on opacity { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }

        Rectangle {
            x: Theme.shadowOffset
            y: Theme.shadowOffset
            width: Math.max(0, notesToastContainer.width - Theme.shadowOffset)
            height: Math.max(0, notesToastContainer.height - Theme.shadowOffset)
            radius: Theme.radius
            color: Theme.shadowInk
        }

        Rectangle {
            width: Math.max(0, notesToastContainer.width - Theme.shadowOffset)
            height: Math.max(0, notesToastContainer.height - Theme.shadowOffset)
            radius: Theme.radius
            color: Theme.surface
            border.width: Theme.borderWidth
            border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

            RowLayout {
                id: notesToastRow
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 10
                spacing: 12

                BIcon {
                    name: notesToastContainer.showingUndo ? "undo" : "check"
                    size: 16
                    color: Theme.accent
                }

                Text {
                    Layout.fillWidth: true
                    text: notesToastContainer.showingUndo ? NoteManager.undoMessage : root.statusBannerText
                    elide: Text.ElideRight
                    font.family: Theme.fontBody
                    font.pixelSize: 13
                    font.bold: true
                    color: Theme.textPrimary
                }

                BButton {
                    visible: notesToastContainer.showingUndo
                    text: "Undo"
                    implicitHeight: 32 + 3
                    onClicked: root.triggerUndoDelete()
                }

                BIconButton {
                    iconName: "x"
                    size: 28
                    iconSize: 11
                    buttonColor: Theme.surfaceAlt
                    iconColor: Theme.textSecondary
                    tooltipText: "Dismiss"
                    onClicked: {
                        if (notesToastContainer.showingUndo) {
                            root.lastDeletedLinkedTaskIds = []
                            NoteManager.dismissUndo()
                        } else {
                            root.statusBannerText = ""
                        }
                    }
                }
            }
        }
    }
}
