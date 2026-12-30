pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import BeaconModules
import "../components"

// Full mini-note section cell supporting rich text, attachments, voice notes, and #/@ tags
Rectangle {
    id: cellRoot
    clip: true

    required property string blockId
    required property int rowIndex
    required property int colIndex
    required property int rowColCount
    required property int totalRowCount
    property string blockColorHex: ""
    property color tintedFill: "transparent"
    property bool isSplitMode: false
    property bool isActiveBlock: false
    property string initialHtml: ""
    property bool mentionPopupShowing: false
    property real minBlockHeight: 110

    readonly property alias helper: blockHelper
    readonly property alias editor: blockEditor

    property int voiceOverlayTick: 0
    property bool initialized: false

    signal activated(var blockRef)
    signal caretRectMoved(var blockRef)
    signal htmlEdited(string blockId, string html)
    signal statsUpdated()
    signal mentionStateChanged(var blockRef)
    signal mentionKeyAction(string action)
    signal linkActivated(string link)
    signal videoRequested(string filePath, string title)
    signal contextMenuRequested(var blockRef, var ctx, real sceneX, real sceneY)
    signal splitRightRequested(int rowIndex, int colIndex)
    signal addRowBelowRequested(int rowIndex)
    signal tintClicked(int rowIndex, int colIndex, real sceneX, real sceneY)
    signal removeBlockRequested(int rowIndex, int colIndex)
    signal osFilesDropped(var blockRef, var urls)

    function scheduleVoiceSync() {
        Qt.callLater(() => {
            if (cellRoot) cellRoot.voiceOverlayTick += 1
        })
    }

    function loadHtml(html) {
        const safeHtml = html || ""
        blockHelper.loading = true
        blockHelper.prepareHtmlImages(safeHtml, Theme.isDarkMode, Screen.devicePixelRatio || 1.0)
        blockEditor.text = safeHtml
        blockHelper.loading = false
        blockHelper.preloadDocumentImages(Theme.isDarkMode, Screen.devicePixelRatio || 1.0)
        cellRoot.scheduleVoiceSync()
    }

    function reloadThemeImages() {
        blockHelper.reloadDocumentImages(Theme.isDarkMode, Screen.devicePixelRatio || 1.0)
        cellRoot.scheduleVoiceSync()
    }

    function insertAttachmentHtml(html) {
        if (!html || html.length === 0) return
        blockHelper.insertCenteredAttachmentHtml(html)
        cellRoot.scheduleVoiceSync()
    }

    function removeAttachmentByPath(fp) {
        if (!fp || fp.length === 0) return
        blockHelper.removeAttachmentFromDocument(fp)
        cellRoot.scheduleVoiceSync()
    }

    function focusEditor() {
        blockEditor.forceActiveFocus()
        if (blockEditor.cursorPosition < 0) {
            blockEditor.cursorPosition = blockEditor.length
        }
    }

    function handlePointerPress(mouse) {
        cellRoot.activated(cellRoot)
        const link = blockEditor.linkAt(mouse.x, mouse.y)
        const pos = blockEditor.positionAt(mouse.x, mouse.y)
        const rawCtx = blockHelper.inspectContextAt(pos, link)

        let insideAttach = false
        if (rawCtx.kind === "attachment") {
            const fragPos = (rawCtx.fragStart !== undefined && rawCtx.fragStart !== null)
                            ? Number(rawCtx.fragStart)
                            : pos
            const attachAnchor = blockEditor.positionToRectangle(fragPos)
            const aw = Number(rawCtx.width || 320)
            const ah = Number(rawCtx.height || 120)
            insideAttach = mouse.x >= attachAnchor.x && mouse.x <= (attachAnchor.x + aw)
                           && mouse.y >= attachAnchor.y && mouse.y <= (attachAnchor.y + ah)
        }

        const isHitAttach = rawCtx.kind === "attachment" && insideAttach
        const ctx = (rawCtx.kind === "attachment" && !insideAttach) ? ({ kind: "text" }) : rawCtx

        if (mouse.button === Qt.RightButton) {
            blockEditor.forceActiveFocus()
            if (ctx.kind === "text") {
                const hasSel = blockEditor.selectionStart !== blockEditor.selectionEnd
                const selMin = Math.min(blockEditor.selectionStart, blockEditor.selectionEnd)
                const selMax = Math.max(blockEditor.selectionStart, blockEditor.selectionEnd)
                if (!hasSel || pos < selMin || pos > selMax) {
                    blockEditor.cursorPosition = pos
                }
            }
            const sp = blockPointerArea.mapToItem(null, mouse.x, mouse.y)
            cellRoot.contextMenuRequested(cellRoot, ctx, sp.x, sp.y)
            mouse.accepted = true
        } else if (isHitAttach && !Boolean(rawCtx.isAudio)) {
            blockEditor.forceActiveFocus()
            if (Boolean(rawCtx.isVideo)) {
                cellRoot.videoRequested(String(rawCtx.filePath || ""), String(rawCtx.label || "Video"))
            } else {
                cellRoot.linkActivated(String(rawCtx.href || ""))
            }
            mouse.accepted = true
        } else {
            mouse.accepted = false
        }
    }

    Component.onCompleted: {
        cellRoot.initialized = true
        cellRoot.loadHtml(cellRoot.initialHtml)
    }

    implicitHeight: Math.max(
        cellRoot.isSplitMode ? cellRoot.minBlockHeight : Math.max(cellRoot.minBlockHeight, 260),
        blockEditor.contentHeight + blockEditor.topPadding + blockEditor.bottomPadding + 8
    )
    radius: cellRoot.isSplitMode ? Theme.radius : 0
    color: {
        if (!cellRoot.isSplitMode) return "transparent"
        if (cellRoot.blockColorHex.length > 0) return cellRoot.tintedFill
        return cellHover.hovered ? Qt.alpha(Theme.surfaceAlt, Theme.isDarkMode ? 0.30 : 0.32) : "transparent"
    }
    border.width: cellRoot.isSplitMode ? 1.5 : 0
    border.color: {
        if (!cellRoot.isSplitMode) return "transparent"
        if (blockEditor.activeFocus) return Qt.alpha(Theme.accent, 0.65)
        if (cellRoot.isActiveBlock) return Qt.alpha(Theme.accent, 0.35)
        if (cellHover.hovered) return Qt.alpha(Theme.border, Theme.isDarkMode ? 0.34 : 0.24)
        return cellRoot.blockColorHex.length > 0
               ? Qt.alpha(Theme.border, Theme.isDarkMode ? 0.22 : 0.16)
               : Qt.alpha(Theme.border, Theme.isDarkMode ? 0.12 : 0.08)
    }

    Behavior on color { ColorAnimation { duration: 165; easing.type: Easing.OutCubic } }
    Behavior on border.color { ColorAnimation { duration: 165; easing.type: Easing.OutCubic } }

    HoverHandler {
        id: cellHover
    }

    NoteEditorHelper {
        id: blockHelper
        document: blockEditor.textDocument
        cursorPosition: blockEditor.cursorPosition
        selectionStart: blockEditor.selectionStart
        selectionEnd: blockEditor.selectionEnd
        hoveredLink: blockEditor.hoveredLink
        viewportWidth: Math.max(0, blockEditor.width - blockEditor.leftPadding - blockEditor.rightPadding)

        onContentEdited: {
            if (!cellRoot.initialized) return
            cellRoot.htmlEdited(cellRoot.blockId, blockEditor.text)
            cellRoot.scheduleVoiceSync()
        }

        onStatsChanged: cellRoot.statsUpdated()
        onVoiceNotesChanged: cellRoot.scheduleVoiceSync()
        onFocusEditorRequested: blockEditor.forceActiveFocus()
        onNoteMentionChanged: cellRoot.mentionStateChanged(cellRoot)

        onSelectRangeRequested: function(start, end) {
            if (start === end) {
                blockEditor.cursorPosition = start
                return
            }
            blockEditor.select(start, end)
        }
    }

    TextArea {
        id: blockEditor
        anchors.fill: parent
        topPadding: cellRoot.isSplitMode ? 12 : 4
        bottomPadding: cellRoot.isSplitMode ? 12 : 8
        leftPadding: cellRoot.isSplitMode ? 12 : 2
        rightPadding: cellRoot.isSplitMode ? 12 : 2
        wrapMode: TextArea.Wrap
        hoverEnabled: true
        cursorVisible: activeFocus
        ContextMenu.menu: null
        textFormat: TextEdit.RichText
        persistentSelection: true

        color: Theme.textPrimary
        font.family: Theme.fontBody
        font.pixelSize: 15
        selectionColor: Theme.accent
        selectedTextColor: "#FFFFFF"
        background: null
        placeholderText: ""
        cursorDelegate: Component { Item { width: 0; height: 0; visible: false } }

        // Smoothly fading placeholder text (replaces abrupt TextArea placeholder snap)
        Text {
            readonly property bool showHint: blockEditor.length === 0 && !blockEditor.inputMethodComposing
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: blockEditor.leftPadding
            anchors.rightMargin: blockEditor.rightPadding
            anchors.topMargin: blockEditor.topPadding
            text: cellRoot.isSplitMode
                  ? (cellRoot.colIndex === 0 && cellRoot.rowIndex === 0 ? "Start writing..." : "Write or drop files here...")
                  : "Start writing..."
            font: blockEditor.font
            color: Theme.textSecondary
            opacity: showHint ? (blockEditor.activeFocus ? 0.50 : 0.78) : 0.0
            visible: opacity > 0.01
            enabled: false
            elide: Text.ElideRight

            Behavior on opacity { NumberAnimation { duration: 155; easing.type: Easing.OutCubic } }
        }

        // Silky gliding caret with breathing fade blink (adapts height across Body & H1-H5)
        BSmoothCaret {
            target: blockEditor
        }

        onActiveFocusChanged: {
            if (activeFocus) {
                cellRoot.activated(cellRoot)
                cellRoot.caretRectMoved(cellRoot)
            }
        }
        onCursorRectangleChanged: {
            if (activeFocus) cellRoot.caretRectMoved(cellRoot)
        }
        onTextEdited: {
            if (!cellRoot.initialized) return
            cellRoot.htmlEdited(cellRoot.blockId, text)
            cellRoot.scheduleVoiceSync()
        }
        onWidthChanged: cellRoot.scheduleVoiceSync()
        onContentHeightChanged: cellRoot.scheduleVoiceSync()
        onLinkActivated: function(link) { cellRoot.linkActivated(link) }

        Keys.onSpacePressed: function(event) {
            if (blockHelper.noteMentionActive && blockHelper.noteMentionQuery.length > 0) {
                cellRoot.mentionKeyAction("space")
                event.accepted = true
                return
            }
            event.accepted = false
        }
        Keys.onDownPressed: function(event) {
            if (cellRoot.mentionPopupShowing && blockHelper.noteMentionActive) {
                cellRoot.mentionKeyAction("down")
                event.accepted = true
            } else {
                event.accepted = false
            }
        }
        Keys.onUpPressed: function(event) {
            if (cellRoot.mentionPopupShowing && blockHelper.noteMentionActive) {
                cellRoot.mentionKeyAction("up")
                event.accepted = true
            } else {
                event.accepted = false
            }
        }
        Keys.onReturnPressed: function(event) {
            if (cellRoot.mentionPopupShowing && blockHelper.noteMentionActive) {
                cellRoot.mentionKeyAction("commit")
                event.accepted = true
            } else {
                event.accepted = false
            }
        }
        Keys.onEnterPressed: function(event) {
            if (cellRoot.mentionPopupShowing && blockHelper.noteMentionActive) {
                cellRoot.mentionKeyAction("commit")
                event.accepted = true
            } else {
                event.accepted = false
            }
        }
        Keys.onTabPressed: function(event) {
            if (cellRoot.mentionPopupShowing && blockHelper.noteMentionActive) {
                cellRoot.mentionKeyAction("commit")
            } else {
                blockHelper.indentSelection(false)
            }
            event.accepted = true
        }
        Keys.onBacktabPressed: function(event) {
            blockHelper.indentSelection(true)
            event.accepted = true
        }
        Keys.onEscapePressed: function(event) {
            if (blockHelper.noteMentionActive) {
                blockHelper.dismissNoteMention()
                event.accepted = true
            } else {
                event.accepted = false
            }
        }

        HoverHandler {
            enabled: blockEditor.hoveredLink.length > 0
            cursorShape: Qt.PointingHandCursor
        }

        // Inline WhatsApp-style Interactive Voice Note Cards (indexed model keeps cards alive across text edits above them)
        Repeater {
            model: blockHelper.voiceNotes.length

            delegate: VoiceNotePlayerCard {
                id: blockVoiceCard
                required property int index
                readonly property var vData: (index >= 0 && index < blockHelper.voiceNotes.length)
                                             ? blockHelper.voiceNotes[index]
                                             : ({})
                readonly property rect anchorRect: {
                    const t = cellRoot.voiceOverlayTick
                    const w = blockEditor.width
                    const h = blockEditor.contentHeight
                    if (t < 0 || w < 0 || h < 0) return Qt.rect(0, 0, 0, 0)
                    return blockEditor.positionToRectangle(Number(vData.pos || 0))
                }

                filePath: String(vData.filePath || "")
                fileName: String(vData.fileName || "Voice Note")
                badgeColorHex: String(vData.badgeColor || "")
                footerColorHex: String(vData.footerColor || "")
                flipTooltipBelow: y < 34

                width: Math.min(Number(vData.width || 356), Math.max(190, blockEditor.width - blockEditor.leftPadding - blockEditor.rightPadding - 6))
                height: Number(vData.height || 74)
                x: Math.max(blockEditor.leftPadding + 2, Math.min(anchorRect.x + 2, Math.max(blockEditor.leftPadding + 2, blockEditor.width - width - blockEditor.rightPadding)))
                y: anchorRect.y + 2
                z: 20

                onContextMenuRequested: function(mx, my) {
                    cellRoot.activated(cellRoot)
                    const sp = blockVoiceCard.mapToItem(null, mx, my)
                    const ctx = blockHelper.inspectContextAt(Number(blockVoiceCard.vData.pos || 0),
                                                             String(blockVoiceCard.vData.href || ""))
                    cellRoot.contextMenuRequested(cellRoot, ctx, sp.x, sp.y)
                }
            }
        }

        // Clean Attachment Click + Right-Click Context Menu (never blocks TextArea cursor focus)
        MouseArea {
            id: blockPointerArea
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onPressed: function(mouse) { cellRoot.handlePointerPress(mouse) }
        }
    }

    // OS File Drag-and-Drop directly into this specific block cell
    DropArea {
        id: cellDropArea
        anchors.fill: parent
        onDropped: function(drop) {
            if (drop.hasUrls) {
                cellRoot.activated(cellRoot)
                cellRoot.osFilesDropped(cellRoot, drop.urls)
            }
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: Theme.radius
        color: Qt.alpha(Theme.accent, 0.08)
        border.color: Theme.accent
        border.width: 2
        visible: cellDropArea.containsDrag
    }

    // Unobtrusive Floating Corner Controls (appear smoothly ONLY on hover in Split Mode)
    Rectangle {
        id: cellHoverBar
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: 6
        anchors.rightMargin: 6
        z: 35
        implicitWidth: hoverBarRow.implicitWidth + 8
        implicitHeight: 26
        radius: Math.max(4, Theme.radius - 1)
        color: Qt.alpha(Theme.surface, Theme.isDarkMode ? 0.92 : 0.95)
        border.width: 1
        border.color: Theme.isDarkMode ? "#0A0B0D" : Qt.alpha(Theme.border, 0.55)
        opacity: (cellRoot.isSplitMode && (cellHover.hovered || barHover.hovered)) ? 1.0 : 0.0
        visible: opacity > 0.01

        Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

        HoverHandler { id: barHover }

        RowLayout {
            id: hoverBarRow
            anchors.centerIn: parent
            spacing: 4

            // Split column right (up to 3 columns per row)
            Rectangle {
                visible: cellRoot.rowColCount < 3
                Layout.preferredWidth: 20
                Layout.preferredHeight: 20
                radius: 4
                color: splitColHover.hovered ? Theme.accent : "transparent"

                Behavior on color { ColorAnimation { duration: 140; easing.type: Easing.OutCubic } }

                BIcon {
                    anchors.centerIn: parent
                    name: "columns"
                    size: 11
                    color: splitColHover.hovered ? "#FFFFFF" : Theme.textSecondary
                }

                HoverHandler { id: splitColHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: cellRoot.splitRightRequested(cellRoot.rowIndex, cellRoot.colIndex) }
            }

            // Pick subtle block tint color
            Rectangle {
                Layout.preferredWidth: 20
                Layout.preferredHeight: 20
                radius: 4
                color: tintBtnHover.hovered ? Theme.surfaceAlt : "transparent"

                Rectangle {
                    anchors.centerIn: parent
                    width: 11
                    height: 11
                    radius: 3
                    color: cellRoot.blockColorHex.length > 0 ? cellRoot.blockColorHex : Theme.surfaceAlt
                    border.width: 1.5
                    border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border
                }

                HoverHandler { id: tintBtnHover; cursorShape: Qt.PointingHandCursor }
                TapHandler {
                    onTapped: {
                        const sp = parent.mapToItem(null, parent.width * 0.5, parent.height)
                        cellRoot.tintClicked(cellRoot.rowIndex, cellRoot.colIndex, sp.x, sp.y)
                    }
                }
            }

            // Remove / merge block back cleanly
            Rectangle {
                visible: cellRoot.rowColCount > 1 || cellRoot.totalRowCount > 1
                Layout.preferredWidth: 20
                Layout.preferredHeight: 20
                radius: 4
                color: delBlockHover.hovered ? Theme.danger : "transparent"

                Behavior on color { ColorAnimation { duration: 140; easing.type: Easing.OutCubic } }

                BIcon {
                    anchors.centerIn: parent
                    name: "x"
                    size: 9
                    color: delBlockHover.hovered ? "#FFFFFF" : Theme.textSecondary
                }

                HoverHandler { id: delBlockHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: cellRoot.removeBlockRequested(cellRoot.rowIndex, cellRoot.colIndex) }
            }
        }
    }
}
