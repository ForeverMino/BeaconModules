pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import BeaconModules
import "../components"

Item {
    id: root

    // 0 = Today, 1 = 7 Days, 2 = 30 Days, 3 = All Time
    property int rangeMode: 1
    property int filterTaskId: 0
    property int chartStyle: 0        // 0 = Bars, 1 = Line
    property int breakdownTab: 0      // 0 = Tasks, 1 = Projects, 2 = Categories
    property int hoveredBarIndex: -1
    property int hoveredSliceIndex: -1
    property bool historyExpanded: false

    signal openTaskRequested(int taskId)

    // Reactive snapshot recomputed only while visible so hidden Analytics does zero work
    readonly property var analytics: {
        if (!root.visible) return ({})
        const rev = TaskManager.analyticsRevision
        if (rev < 0) return ({})
        return TaskManager.getFocusAnalytics(root.rangeMode, root.filterTaskId)
    }

    readonly property int totalSeconds: Number(analytics.totalSeconds || 0)
    readonly property int sessionCount: Number(analytics.sessionCount || 0)
    readonly property int avgSessionSeconds: Number(analytics.avgSessionSeconds || 0)
    readonly property int currentStreakDays: Number(analytics.currentStreakDays || 0)
    readonly property int longestStreakDays: Number(analytics.longestStreakDays || 0)
    readonly property int maxTrendSeconds: Number(analytics.maxTrendSeconds || 0)
    readonly property string filterTaskTitle: String(analytics.filterTaskTitle || "")
    readonly property var dailyTrend: analytics.dailyTrend || []
    readonly property var taskBreakdown: analytics.taskBreakdown || []
    readonly property var projectBreakdown: analytics.projectBreakdown || []
    readonly property var categoryBreakdown: analytics.categoryBreakdown || []
    readonly property var sessions: analytics.sessions || []

    readonly property var activeDonutItems: {
        let src = root.taskBreakdown
        if (root.breakdownTab === 1) src = root.projectBreakdown
        else if (root.breakdownTab === 2) src = root.categoryBreakdown
        const out = []
        const maxSlices = 8
        let otherSecs = 0
        let otherShare = 0
        for (let i = 0; i < src.length; ++i) {
            const it = src[i]
            if (i < maxSlices) {
                out.push({
                    label: String(it.title !== undefined ? it.title : (it.name || "Other")),
                    colorHex: String(it.colorHex || Theme.accent),
                    seconds: Number(it.totalSeconds || 0),
                    shareRatio: Number(it.shareRatio || 0),
                    taskId: Number(it.taskId || 0),
                    exists: Boolean(it.exists),
                    isCompleted: Boolean(it.isCompleted),
                    projectName: String(it.projectName || ""),
                    projectColor: String(it.projectColor || "")
                })
            } else {
                otherSecs += Number(it.totalSeconds || 0)
                otherShare += Number(it.shareRatio || 0)
            }
        }
        if (otherSecs > 0) {
            out.push({
                label: "Other",
                colorHex: "#8C857B",
                seconds: otherSecs,
                shareRatio: otherShare,
                taskId: 0,
                exists: false,
                isCompleted: false,
                projectName: "",
                projectColor: ""
            })
        }
        return out
    }

    readonly property bool isWide: width >= 760

    onAnalyticsChanged: {
        root.hoveredBarIndex = -1
        root.hoveredSliceIndex = -1
        if (root.visible) {
            trendCanvas.requestPaint()
            donutCanvas.requestPaint()
        }
    }

    onChartStyleChanged: if (root.visible) trendCanvas.requestPaint()
    onBreakdownTabChanged: {
        root.hoveredSliceIndex = -1
        if (root.visible) donutCanvas.requestPaint()
    }
    onHoveredBarIndexChanged: if (root.visible) trendCanvas.requestPaint()
    onHoveredSliceIndexChanged: if (root.visible) donutCanvas.requestPaint()

    Connections {
        target: Theme
        function onColorsChanged() {
            if (root.visible) {
                trendCanvas.requestPaint()
                donutCanvas.requestPaint()
            }
        }
    }

    function formatDuration(totalSecs) {
        const s = Math.max(0, Math.floor(Number(totalSecs || 0)))
        if (s === 0) return "0m"
        if (s < 60) return s + "s"
        const h = Math.floor(s / 3600)
        const m = Math.floor((s % 3600) / 60)
        const remS = s % 60
        if (h > 0) return m > 0 ? (h + "h " + m + "m") : (h + "h")
        return (m < 10 && remS > 0) ? (m + "m " + remS + "s") : (m + "m")
    }

    function formatDurationCompact(totalSecs) {
        const s = Math.max(0, Math.floor(Number(totalSecs || 0)))
        if (s === 0) return "0m"
        if (s < 60) return s + "s"
        const totalMins = Math.round(s / 60)
        const h = Math.floor(totalMins / 60)
        const m = totalMins % 60
        if (h > 0) return m > 0 ? (h + "h " + m + "m") : (h + "h")
        return m + "m"
    }

    // Compact Segmented Toggle Pill (for Bars/Line and Tasks/Projects/Categories)
    component MiniSegmentSwitch: Rectangle {
        id: segRoot
        property var options: []
        property int currentIndex: 0
        signal selected(int idx)

        implicitWidth: segRow.implicitWidth + 6
        implicitHeight: 26
        radius: Math.max(4, Theme.radius - 1)
        color: Theme.surfaceAlt
        border.width: 1.5
        border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border

        Row {
            id: segRow
            anchors.centerIn: parent
            spacing: 2

            Repeater {
                model: segRoot.options
                delegate: Rectangle {
                    id: segBtn
                    required property string modelData
                    required property int index
                    readonly property bool active: segRoot.currentIndex === index

                    implicitWidth: segText.implicitWidth + 14
                    implicitHeight: 20
                    radius: Math.max(3, Theme.radius - 2)
                    color: active ? Theme.accent : (segHover.hovered ? Qt.alpha(Theme.border, 0.10) : "transparent")

                    Behavior on color { ColorAnimation { duration: 150; easing.type: Easing.OutCubic } }

                    Text {
                        id: segText
                        anchors.centerIn: parent
                        text: segBtn.modelData
                        font.family: Theme.fontHeading
                        font.pixelSize: 10
                        font.bold: true
                        color: segBtn.active ? "#FFFFFF" : Theme.textSecondary
                    }

                    HoverHandler {
                        id: segHover
                        cursorShape: Qt.PointingHandCursor
                    }

                    TapHandler {
                        onTapped: segRoot.selected(segBtn.index)
                    }
                }
            }
        }
    }

    // Reusable Clean 2D Paper & Ink Section Card (matches flat Task & Note cards inside outer 3D BCard)
    component AnalyticsCard: Rectangle {
        id: cardRoot
        property string heading: ""
        property string trailingText: ""
        property string iconName: "chart"
        property color iconColor: Theme.accent
        property alias headerExtra: headerExtraHost.data
        default property alias bodyContent: bodyCol.data

        Layout.fillWidth: true
        implicitHeight: cardInner.implicitHeight + 28
        radius: Theme.radius
        color: Theme.surface
        border.width: Theme.borderWidth
        border.color: Theme.isDarkMode ? "#0B0C0E" : Theme.border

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

        ColumnLayout {
            id: cardInner
            anchors.fill: parent
            anchors.margins: 14
            spacing: 12

            RowLayout {
                visible: cardRoot.heading.length > 0
                Layout.fillWidth: true
                spacing: 8

                BIcon {
                    name: cardRoot.iconName
                    size: 14
                    color: cardRoot.iconColor
                }

                Text {
                    Layout.fillWidth: true
                    text: cardRoot.heading
                    elide: Text.ElideRight
                    font.family: Theme.fontHeading
                    font.pixelSize: 11
                    font.bold: true
                    font.letterSpacing: 0.8
                    color: Theme.textSecondary
                }

                Text {
                    visible: cardRoot.trailingText.length > 0
                    text: cardRoot.trailingText
                    font.family: Theme.fontMono
                    font.pixelSize: 11
                    font.bold: true
                    color: Theme.textSecondary
                }

                Row {
                    id: headerExtraHost
                    spacing: 6
                }
            }

            ColumnLayout {
                id: bodyCol
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 8
            }
        }
    }

    // Minimal Flat 2D KPI Metric Tile
    component KpiTile: Rectangle {
        id: kpiRoot
        property string label: ""
        property string value: ""
        property string subtext: ""
        property color accentColor: Theme.accent

        Layout.fillWidth: true
        implicitHeight: 78
        radius: Theme.radius
        color: Qt.tint(Theme.surface, Qt.alpha(kpiRoot.accentColor, Theme.isDarkMode ? 0.12 : 0.06))
        border.width: Theme.borderWidth
        border.color: Theme.isDarkMode ? "#0B0C0E" : Theme.border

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

        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            anchors.topMargin: 11
            anchors.bottomMargin: 11
            spacing: 2

            Text {
                Layout.fillWidth: true
                text: kpiRoot.label
                elide: Text.ElideRight
                font.family: Theme.fontHeading
                font.pixelSize: 10
                font.bold: true
                font.letterSpacing: 0.8
                color: Theme.textSecondary
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Text {
                    text: kpiRoot.value
                    font.family: Theme.fontHeading
                    font.pixelSize: 22
                    font.bold: true
                    color: Theme.textPrimary
                }

                Text {
                    Layout.fillWidth: true
                    visible: kpiRoot.subtext.length > 0
                    text: kpiRoot.subtext
                    elide: Text.ElideRight
                    font.family: Theme.fontBody
                    font.pixelSize: 11
                    color: Theme.textSecondary
                }
            }
        }
    }

    // Main Scrollable Dashboard Body
    ScrollView {
        id: analyticsScroll
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true

        ScrollBar.vertical: BScrollBar { id: analyticsScrollBar }

        ColumnLayout {
            width: Math.max(0, analyticsScroll.availableWidth - (analyticsScrollBar.visible ? 18 : 2))
            spacing: 12

            Item { Layout.preferredHeight: 2 }

            // ============================================================
            // Row 1: Minimal KPI Strip (3 Cards)
            // ============================================================
            GridLayout {
                Layout.fillWidth: true
                columns: root.isWide ? 3 : 1
                columnSpacing: 10
                rowSpacing: 10

                KpiTile {
                    label: "TOTAL FOCUS"
                    value: root.formatDuration(root.totalSeconds)
                    subtext: root.sessionCount > 0
                             ? ("· " + root.sessionCount + (root.sessionCount === 1 ? " session" : " sessions"))
                             : ""
                    accentColor: Theme.accent
                }

                KpiTile {
                    label: "AVG SESSION"
                    value: root.sessionCount > 0 ? root.formatDuration(root.avgSessionSeconds) : "0m"
                    subtext: ""
                    accentColor: "#3E6B89"
                }

                KpiTile {
                    label: "STREAK"
                    value: root.currentStreakDays + (root.currentStreakDays === 1 ? " day" : " days")
                    subtext: root.longestStreakDays > 0 ? ("· best " + root.longestStreakDays + "d") : ""
                    accentColor: "#D96B52"
                }
            }

            // ============================================================
            // Row 2: Full-Width Focus Trend Graph
            // ============================================================
            AnalyticsCard {
                Layout.fillWidth: true
                heading: root.rangeMode === 0
                         ? "HOURLY FOCUS GRAPH (TODAY)"
                         : (root.rangeMode === 3
                            ? "WEEKLY FOCUS GRAPH (12 WEEKS)"
                            : (root.rangeMode === 2 ? "DAILY FOCUS GRAPH (30 DAYS)" : "DAILY FOCUS GRAPH (7 DAYS)"))
                iconName: "chart"
                iconColor: Theme.accent
                trailingText: {
                    if (root.hoveredBarIndex >= 0 && root.hoveredBarIndex < root.dailyTrend.length) {
                        const b = root.dailyTrend[root.hoveredBarIndex]
                        return b.fullLabel + " · " + root.formatDuration(b.seconds)
                    }
                    return root.maxTrendSeconds > 0
                           ? ("Peak " + root.formatDurationCompact(root.maxTrendSeconds))
                           : ""
                }
                headerExtra: [
                    MiniSegmentSwitch {
                        options: ["Bars", "Line"]
                        currentIndex: root.chartStyle
                        onSelected: function(idx) { root.chartStyle = idx }
                    }
                ]

                Item {
                    Layout.fillWidth: true
                    Layout.minimumHeight: 250
                    implicitHeight: 250

                        Canvas {
                            id: trendCanvas
                            anchors.fill: parent
                            renderStrategy: Canvas.Cooperative

                            onWidthChanged: if (width > 0 && height > 0) Qt.callLater(requestPaint)
                            onHeightChanged: if (width > 0 && height > 0) Qt.callLater(requestPaint)
                            onVisibleChanged: if (visible && width > 0 && height > 0) Qt.callLater(requestPaint)

                            onPaint: {
                                if (width <= 20 || height <= 20) return
                                const ctx = getContext("2d")
                                if (!ctx) return
                                ctx.clearRect(0, 0, width, height)

                                const data = root.dailyTrend || []
                                const n = data.length
                                if (n === 0) return

                                const padL = 52
                                const padR = 14
                                const padT = 14
                                const padB = 26
                                const plotW = Math.max(10, width - padL - padR)
                                const plotH = Math.max(10, height - padT - padB)

                                const maxSecs = root.maxTrendSeconds > 0 ? root.maxTrendSeconds : 1800
                                const borderCol = Theme.isDarkMode ? "#0B0C0E" : String(Theme.border)
                                const inkCol = String(Theme.textPrimary)
                                const mutedCol = String(Theme.textSecondary)
                                const accentCol = String(Theme.accent)
                                const surfCol = String(Theme.surface)

                                // 1. Horizontal dashed gridlines & Y-axis labels (0%, 50%, 100%)
                                ctx.save()
                                ctx.font = "600 10px monospace"
                                ctx.textBaseline = "middle"
                                ctx.textAlign = "right"
                                const ticks = [0.0, 0.5, 1.0]
                                for (let ti = 0; ti < ticks.length; ++ti) {
                                    const frac = ticks[ti]
                                    const y = padT + plotH * (1.0 - frac)

                                    ctx.beginPath()
                                    if (frac === 0.0) {
                                        ctx.setLineDash([])
                                        ctx.strokeStyle = Theme.isDarkMode ? "rgba(242,239,234,0.28)" : "rgba(38,36,34,0.34)"
                                        ctx.lineWidth = 1.5
                                    } else {
                                        ctx.setLineDash([3, 4])
                                        ctx.strokeStyle = Theme.isDarkMode ? "rgba(242,239,234,0.14)" : "rgba(38,36,34,0.14)"
                                        ctx.lineWidth = 1.0
                                    }
                                    ctx.moveTo(padL, y)
                                    ctx.lineTo(padL + plotW, y)
                                    ctx.stroke()

                                    ctx.fillStyle = mutedCol
                                    const labelText = frac === 0.0 ? "0m" : root.formatDurationCompact(Math.round(maxSecs * frac))
                                    ctx.fillText(labelText, padL - 7, y)
                                }
                                ctx.restore()

                                const slotW = plotW / n

                                // Helper to draw rounded rect
                                function drawRoundRect(x, y, w, h, r) {
                                    const rr = Math.min(r, w / 2, h / 2)
                                    ctx.beginPath()
                                    ctx.moveTo(x + rr, y)
                                    ctx.lineTo(x + w - rr, y)
                                    ctx.arcTo(x + w, y, x + w, y + rr, rr)
                                    ctx.lineTo(x + w, y + h - rr)
                                    ctx.arcTo(x + w, y + h, x + w - rr, y + h, rr)
                                    ctx.lineTo(x + rr, y + h)
                                    ctx.arcTo(x, y + h, x, y + h - rr, rr)
                                    ctx.lineTo(x, y + rr)
                                    ctx.arcTo(x, y, x + rr, y, rr)
                                    ctx.closePath()
                                }

                                // 2. Plot Clean 2D Bars or Smooth Area + Line Graph
                                if (root.chartStyle === 0) {
                                    const barMaxW = n > 14 ? 14 : 34
                                    const barW = Math.max(5, Math.min(barMaxW, slotW * 0.62))
                                    const r = n > 14 ? 2 : 4

                                    for (let i = 0; i < n; ++i) {
                                        const item = data[i]
                                        const secs = Number(item.seconds || 0)
                                        const cx = padL + slotW * (i + 0.5)
                                        const bx = Math.round(cx - barW / 2)
                                        const isHi = Boolean(item.isHighlight)
                                        const isHov = (root.hoveredBarIndex === i)

                                        if (secs > 0) {
                                            const bh = Math.max(8, Math.round((secs / maxSecs) * (plotH - 4)))
                                            const by = padT + plotH - bh

                                            if (isHi || isHov) {
                                                ctx.fillStyle = accentCol
                                            } else {
                                                ctx.fillStyle = Qt.alpha(Theme.accent, Theme.isDarkMode ? 0.52 : 0.48)
                                            }
                                            drawRoundRect(bx, by, barW, bh, r)
                                            ctx.fill()

                                            ctx.strokeStyle = borderCol
                                            ctx.lineWidth = 1.5
                                            ctx.stroke()
                                        } else {
                                            // Subtle baseline tick for zero-activity slots
                                            ctx.fillStyle = Theme.isDarkMode ? "rgba(242,239,234,0.12)" : "rgba(38,36,34,0.10)"
                                            drawRoundRect(bx, padT + plotH - 3, barW, 3, 1.5)
                                            ctx.fill()
                                        }
                                    }
                                } else {
                                    // Smooth Area + Line Graph
                                    const pts = []
                                    for (let i = 0; i < n; ++i) {
                                        const secs = Number(data[i].seconds || 0)
                                        const px = padL + slotW * (i + 0.5)
                                        const py = padT + plotH - (secs > 0 ? Math.max(4, (secs / maxSecs) * (plotH - 6)) : 0)
                                        pts.push({ x: px, y: py, secs: secs, isHi: Boolean(data[i].isHighlight) })
                                    }

                                    // Hover vertical guide line
                                    if (root.hoveredBarIndex >= 0 && root.hoveredBarIndex < pts.length) {
                                        const hp = pts[root.hoveredBarIndex]
                                        ctx.save()
                                        ctx.setLineDash([3, 3])
                                        ctx.strokeStyle = accentCol
                                        ctx.lineWidth = 1.2
                                        ctx.beginPath()
                                        ctx.moveTo(hp.x, padT)
                                        ctx.lineTo(hp.x, padT + plotH)
                                        ctx.stroke()
                                        ctx.restore()
                                    }

                                    // Area fill under curve (derived from active Theme.accent)
                                    if (pts.length >= 2 && root.maxTrendSeconds > 0) {
                                        const grad = ctx.createLinearGradient(0, padT, 0, padT + plotH)
                                        grad.addColorStop(0.0, Qt.alpha(Theme.accent, Theme.isDarkMode ? 0.34 : 0.24))
                                        grad.addColorStop(1.0, Qt.alpha(Theme.accent, 0.02))

                                        ctx.beginPath()
                                        ctx.moveTo(pts[0].x, padT + plotH)
                                        ctx.lineTo(pts[0].x, pts[0].y)
                                        for (let i = 1; i < pts.length; ++i) {
                                            const prev = pts[i - 1]
                                            const cur = pts[i]
                                            const midX = (prev.x + cur.x) * 0.5
                                            ctx.bezierCurveTo(midX, prev.y, midX, cur.y, cur.x, cur.y)
                                        }
                                        ctx.lineTo(pts[pts.length - 1].x, padT + plotH)
                                        ctx.closePath()
                                        ctx.fillStyle = grad
                                        ctx.fill()
                                    }

                                    // Crisp curve stroke
                                    if (pts.length >= 2) {
                                        ctx.beginPath()
                                        ctx.moveTo(pts[0].x, pts[0].y)
                                        for (let i = 1; i < pts.length; ++i) {
                                            const prev = pts[i - 1]
                                            const cur = pts[i]
                                            const midX = (prev.x + cur.x) * 0.5
                                            ctx.bezierCurveTo(midX, prev.y, midX, cur.y, cur.x, cur.y)
                                        }
                                        ctx.strokeStyle = root.maxTrendSeconds > 0
                                            ? accentCol
                                            : (Theme.isDarkMode ? "rgba(242,239,234,0.22)" : "rgba(38,36,34,0.22)")
                                        ctx.lineWidth = 2.5
                                        ctx.lineCap = "round"
                                        ctx.lineJoin = "round"
                                        ctx.stroke()
                                    }

                                    // Data point nodes
                                    for (let i = 0; i < pts.length; ++i) {
                                        const p = pts[i]
                                        const isHov = (root.hoveredBarIndex === i)
                                        if (n > 15 && !isHov && !p.isHi && p.secs === 0) continue

                                        const nodeR = isHov ? 5.5 : (p.isHi ? 4.5 : 3.5)
                                        ctx.beginPath()
                                        ctx.arc(p.x, p.y, nodeR, 0, Math.PI * 2)
                                        ctx.fillStyle = (p.secs > 0 || isHov) ? accentCol : surfCol
                                        ctx.fill()
                                        ctx.strokeStyle = borderCol
                                        ctx.lineWidth = 1.5
                                        ctx.stroke()

                                        if (isHov || p.isHi) {
                                            ctx.beginPath()
                                            ctx.arc(p.x, p.y, 1.8, 0, Math.PI * 2)
                                            ctx.fillStyle = "#FFFFFF"
                                            ctx.fill()
                                        }
                                    }
                                }

                                // 3. X-Axis Day/Week Labels
                                ctx.font = "600 10px monospace"
                                ctx.textAlign = "center"
                                ctx.textBaseline = "top"
                                for (let i = 0; i < n; ++i) {
                                    const lbl = String(data[i].label || "")
                                    if (lbl.length === 0) continue
                                    const cx = padL + slotW * (i + 0.5)
                                    const active = Boolean(data[i].isHighlight) || (root.hoveredBarIndex === i)
                                    ctx.fillStyle = active ? inkCol : mutedCol
                                    ctx.fillText(lbl, cx, padT + plotH + 8)
                                }
                            }
                        }

                        // Subtle centered hint overlaid only when all bars are 0
                        Rectangle {
                            visible: root.maxTrendSeconds === 0
                            anchors.centerIn: parent
                            anchors.verticalCenterOffset: -12
                            width: Math.min(parent.width - 24, emptyGraphHint.implicitWidth + 20)
                            implicitHeight: emptyGraphHint.implicitHeight + 12
                            radius: Theme.radius
                            color: Qt.alpha(Theme.surfaceAlt, Theme.isDarkMode ? 0.85 : 0.90)
                            border.width: 1
                            border.color: Qt.alpha(Theme.border, 0.25)

                            Text {
                                id: emptyGraphHint
                                anchors.centerIn: parent
                                width: Math.min(implicitWidth, parent.width - 16)
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                text: "Start a Pomodoro from any task to populate this graph"
                                font.family: Theme.fontBody
                                font.pixelSize: 11
                                color: Theme.textSecondary
                            }
                        }

                        // Hover tracking across columns
                        MouseArea {
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.NoButton
                            onPositionChanged: function(mouse) {
                                const n = root.dailyTrend.length
                                if (n <= 0) {
                                    root.hoveredBarIndex = -1
                                    return
                                }
                                const padL = 52
                                const padR = 14
                                const plotW = Math.max(1, width - padL - padR)
                                const relX = mouse.x - padL
                                if (relX < 0 || relX > plotW) {
                                    root.hoveredBarIndex = -1
                                    return
                                }
                                const idx = Math.min(n - 1, Math.max(0, Math.floor((relX / plotW) * n)))
                                root.hoveredBarIndex = idx
                            }
                            onExited: root.hoveredBarIndex = -1
                        }
                    }
                }

                // ============================================================
                // Row 3: Full-Width Focus Distribution Donut Chart (Tasks / Projects / Tags)
                // ============================================================
            AnalyticsCard {
                Layout.fillWidth: true
                heading: "BREAKDOWN"
                iconName: "target"
                iconColor: "#704264"
                trailingText: {
                    if (root.breakdownTab === 0 && root.taskBreakdown.length > 0) {
                        return root.taskBreakdown.length + (root.taskBreakdown.length === 1 ? " task" : " tasks")
                    }
                    return ""
                }
                headerExtra: [
                    MiniSegmentSwitch {
                        options: ["Tasks", "Projects", "Tags"]
                        currentIndex: root.breakdownTab
                        onSelected: function(idx) { root.breakdownTab = idx }
                    }
                ]

                RowLayout {
                    Layout.fillWidth: true
                    Layout.minimumHeight: 235
                    implicitHeight: Math.max(235, donutLegendCol.implicitHeight + 12)
                    spacing: 24

                    // Larger Donut Ring Canvas
                    Item {
                        Layout.preferredWidth: 224
                        Layout.preferredHeight: 224
                        Layout.alignment: Qt.AlignVCenter

                            Canvas {
                                id: donutCanvas
                                anchors.fill: parent
                                renderStrategy: Canvas.Cooperative

                                onWidthChanged: if (width > 0 && height > 0) Qt.callLater(requestPaint)
                                onHeightChanged: if (width > 0 && height > 0) Qt.callLater(requestPaint)
                                onVisibleChanged: if (visible && width > 0 && height > 0) Qt.callLater(requestPaint)

                                onPaint: {
                                    if (width <= 20 || height <= 20) return
                                    const ctx = getContext("2d")
                                    if (!ctx) return
                                    ctx.clearRect(0, 0, width, height)

                                    const cx = width * 0.5
                                    const cy = height * 0.5
                                    const outerR = Math.min(width, height) * 0.44
                                    const innerR = outerR * 0.57
                                    const borderCol = Theme.isDarkMode ? "#0B0C0E" : String(Theme.border)
                                    const surfAlt = String(Theme.surfaceAlt)
                                    const items = root.activeDonutItems || []

                                    const surfCol = String(Theme.surface)

                                    if (items.length === 0 || root.totalSeconds <= 0) {
                                        ctx.beginPath()
                                        ctx.arc(cx, cy, outerR, 0, Math.PI * 2)
                                        ctx.fillStyle = surfAlt
                                        ctx.fill()

                                        ctx.beginPath()
                                        ctx.arc(cx, cy, innerR, 0, Math.PI * 2)
                                        ctx.fillStyle = surfCol
                                        ctx.fill()

                                        ctx.strokeStyle = Theme.isDarkMode ? "rgba(242,239,234,0.22)" : "rgba(38,36,34,0.28)"
                                        ctx.lineWidth = 1.5
                                        ctx.beginPath()
                                        ctx.arc(cx, cy, outerR, 0, Math.PI * 2)
                                        ctx.stroke()
                                        ctx.beginPath()
                                        ctx.arc(cx, cy, innerR, 0, Math.PI * 2)
                                        ctx.stroke()
                                        return
                                    }

                                    // Single 100% slice: draw seamless ring without a radial 12-o'clock divider
                                    if (items.length === 1 || Number(items[0].shareRatio || 0) >= 0.999) {
                                        const rOut = (root.hoveredSliceIndex === 0) ? (outerR + 3) : outerR
                                        ctx.beginPath()
                                        ctx.arc(cx, cy, rOut, 0, Math.PI * 2)
                                        ctx.fillStyle = String(items[0].colorHex || Theme.accent)
                                        ctx.fill()

                                        ctx.beginPath()
                                        ctx.arc(cx, cy, innerR, 0, Math.PI * 2)
                                        ctx.fillStyle = surfCol
                                        ctx.fill()

                                        ctx.strokeStyle = borderCol
                                        ctx.lineWidth = 1.5
                                        ctx.beginPath()
                                        ctx.arc(cx, cy, rOut, 0, Math.PI * 2)
                                        ctx.stroke()
                                        ctx.beginPath()
                                        ctx.arc(cx, cy, innerR, 0, Math.PI * 2)
                                        ctx.stroke()
                                        return
                                    }

                                    let angle = -Math.PI * 0.5
                                    for (let i = 0; i < items.length; ++i) {
                                        const share = Math.max(0, Number(items[i].shareRatio || 0))
                                        if (share <= 0) continue
                                        const sweep = share * Math.PI * 2
                                        const isHov = (root.hoveredSliceIndex === i)
                                        const rOut = isHov ? (outerR + 3.5) : outerR

                                        ctx.beginPath()
                                        ctx.arc(cx, cy, rOut, angle, angle + sweep)
                                        ctx.arc(cx, cy, innerR, angle + sweep, angle, true)
                                        ctx.closePath()
                                        ctx.fillStyle = String(items[i].colorHex || Theme.accent)
                                        ctx.fill()
                                        ctx.strokeStyle = borderCol
                                        ctx.lineWidth = 1.5
                                        ctx.stroke()

                                        angle += sweep
                                    }
                                }
                            }

                            // Direct polar hit-testing on the Donut ring (hover & click-to-filter)
                            MouseArea {
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: (root.hoveredSliceIndex >= 0
                                              && root.hoveredSliceIndex < root.activeDonutItems.length
                                              && root.breakdownTab === 0
                                              && Number(root.activeDonutItems[root.hoveredSliceIndex].taskId || 0) > 0)
                                             ? Qt.PointingHandCursor
                                             : Qt.ArrowCursor

                                function sliceAt(mx, my) {
                                    const items = root.activeDonutItems || []
                                    if (items.length === 0 || root.totalSeconds <= 0) return -1
                                    const cx = width * 0.5
                                    const cy = height * 0.5
                                    const dx = mx - cx
                                    const dy = my - cy
                                    const dist = Math.sqrt(dx * dx + dy * dy)
                                    const outerR = Math.min(width, height) * 0.44 + 4
                                    const innerR = Math.min(width, height) * 0.44 * 0.57
                                    if (dist < innerR || dist > outerR) return -1
                                    let angle = Math.atan2(dy, dx) + Math.PI * 0.5
                                    if (angle < 0) angle += Math.PI * 2
                                    const frac = angle / (Math.PI * 2)
                                    let acc = 0
                                    for (let i = 0; i < items.length; ++i) {
                                        acc += Math.max(0, Number(items[i].shareRatio || 0))
                                        if (frac <= acc) return i
                                    }
                                    return items.length - 1
                                }

                                onPositionChanged: function(mouse) {
                                    root.hoveredSliceIndex = sliceAt(mouse.x, mouse.y)
                                }
                                onExited: root.hoveredSliceIndex = -1
                                onClicked: function(mouse) {
                                    const idx = sliceAt(mouse.x, mouse.y)
                                    if (idx >= 0 && root.breakdownTab === 0) {
                                        const tid = Number(root.activeDonutItems[idx].taskId || 0)
                                        if (tid > 0) {
                                            root.filterTaskId = (root.filterTaskId === tid) ? 0 : tid
                                        }
                                    }
                                }
                            }

                            // Center Readout inside the Donut Hole
                            Column {
                                anchors.centerIn: parent
                                width: 102
                                spacing: 2

                                Text {
                                    width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    elide: Text.ElideRight
                                    text: {
                                        if (root.hoveredSliceIndex >= 0 && root.hoveredSliceIndex < root.activeDonutItems.length) {
                                            return root.formatDurationCompact(root.activeDonutItems[root.hoveredSliceIndex].seconds)
                                        }
                                        return root.formatDurationCompact(root.totalSeconds)
                                    }
                                    font.family: Theme.fontHeading
                                    font.pixelSize: 19
                                    font.bold: true
                                    color: Theme.textPrimary
                                }

                                Text {
                                    width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    elide: Text.ElideRight
                                    text: {
                                        if (root.hoveredSliceIndex >= 0 && root.hoveredSliceIndex < root.activeDonutItems.length) {
                                            return Math.round(root.activeDonutItems[root.hoveredSliceIndex].shareRatio * 100) + "%"
                                        }
                                        return root.totalSeconds > 0 ? "total" : "no data"
                                    }
                                    font.family: Theme.fontMono
                                    font.pixelSize: 11
                                    color: Theme.textSecondary
                                }
                            }
                        }

                        // Interactive Donut Legend (replaces separate Time by Task list)
                        ColumnLayout {
                            id: donutLegendCol
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 6

                            Text {
                                visible: root.activeDonutItems.length === 0
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                text: "No focus breakdown yet for this time range. Open any task and click its play icon to start a Pomodoro."
                                font.family: Theme.fontBody
                                font.pixelSize: 12
                                color: Theme.textSecondary
                            }

                            Repeater {
                                model: root.activeDonutItems
                                delegate: Rectangle {
                                    id: legRow
                                    required property var modelData
                                    required property int index
                                    readonly property int tid: Number(modelData.taskId || 0)
                                    readonly property bool isHov: root.hoveredSliceIndex === index
                                    readonly property bool isSelectedFilter: root.breakdownTab === 0 && tid > 0 && root.filterTaskId === tid
                                    readonly property color sliceTone: String(modelData.colorHex || Theme.accent)

                                    Layout.fillWidth: true
                                    implicitHeight: 32
                                    radius: Math.max(4, Theme.radius - 1)
                                    color: isSelectedFilter
                                           ? Qt.tint(Theme.surface, Qt.alpha(sliceTone, Theme.isDarkMode ? 0.22 : 0.12))
                                           : (isHov ? Theme.surfaceAlt : "transparent")
                                    border.width: isSelectedFilter ? 1.5 : 0
                                    border.color: Qt.alpha(sliceTone, 0.78)

                                    Behavior on color { ColorAnimation { duration: 150; easing.type: Easing.OutCubic } }

                                    HoverHandler {
                                        id: legHover
                                        cursorShape: (root.breakdownTab === 0 && legRow.tid > 0)
                                                     ? Qt.PointingHandCursor
                                                     : Qt.ArrowCursor
                                        onHoveredChanged: {
                                            if (hovered) root.hoveredSliceIndex = legRow.index
                                            else if (root.hoveredSliceIndex === legRow.index) root.hoveredSliceIndex = -1
                                        }
                                    }

                                    TapHandler {
                                        enabled: root.breakdownTab === 0 && legRow.tid > 0
                                        onTapped: {
                                            root.filterTaskId = (root.filterTaskId === legRow.tid) ? 0 : legRow.tid
                                        }
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 8
                                        spacing: 8

                                        Rectangle {
                                            Layout.preferredWidth: 11
                                            Layout.preferredHeight: 11
                                            radius: 3
                                            color: legRow.sliceTone
                                            border.width: 1
                                            border.color: Theme.isDarkMode ? "#0A0B0D" : Theme.border
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: String(legRow.modelData.label || "")
                                            elide: Text.ElideRight
                                            font.family: Theme.fontBody
                                            font.pixelSize: 13
                                            font.bold: legRow.isHov || legRow.isSelectedFilter
                                            font.strikeout: root.breakdownTab === 0 && Boolean(legRow.modelData.isCompleted)
                                            color: Theme.textPrimary
                                        }

                                        Rectangle {
                                            visible: root.breakdownTab === 0 && String(legRow.modelData.projectName || "").length > 0
                                            implicitWidth: legProjText.implicitWidth + 10
                                            implicitHeight: 18
                                            radius: 4
                                            color: Qt.alpha(legRow.modelData.projectColor || Theme.slate, Theme.isDarkMode ? 0.25 : 0.14)

                                            Text {
                                                id: legProjText
                                                anchors.centerIn: parent
                                                text: String(legRow.modelData.projectName || "")
                                                font.family: Theme.fontBody
                                                font.pixelSize: 10
                                                font.bold: true
                                                color: Theme.textSecondary
                                            }
                                        }

                                        BIconButton {
                                            readonly property bool canShow: root.breakdownTab === 0
                                                                            && legHover.hovered
                                                                            && Boolean(legRow.modelData.exists)
                                                                            && legRow.tid > 0
                                            opacity: canShow ? 1.0 : 0.0
                                            enabled: canShow
                                            iconName: "edit"
                                            size: 24
                                            iconSize: 11
                                            buttonColor: Theme.surface
                                            iconColor: Theme.textPrimary
                                            tooltipText: "Open Task Details"
                                            onClicked: root.openTaskRequested(legRow.tid)

                                            Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                                        }

                                        Text {
                                            text: root.formatDurationCompact(legRow.modelData.seconds)
                                            font.family: Theme.fontMono
                                            font.pixelSize: 12
                                            font.bold: true
                                            color: Theme.textPrimary
                                        }

                                        Text {
                                            Layout.preferredWidth: 36
                                            horizontalAlignment: Text.AlignRight
                                            text: Math.round(Number(legRow.modelData.shareRatio || 0) * 100) + "%"
                                            font.family: Theme.fontMono
                                            font.pixelSize: 11
                                            color: Theme.textSecondary
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

            // ============================================================
            // Row 4: Collapsible Session History Log (collapsed by default for minimal view)
            // ============================================================
            AnalyticsCard {
                heading: "SESSION HISTORY"
                iconName: "timer"
                iconColor: Theme.textPrimary
                trailingText: root.sessions.length > 0
                              ? (root.sessions.length + (root.sessions.length === 1 ? " session" : " sessions"))
                              : ""
                headerExtra: [
                    Rectangle {
                        implicitWidth: histToggleRow.implicitWidth + 14
                        implicitHeight: 24
                        radius: Math.max(4, Theme.radius - 1)
                        color: histToggleHover.hovered ? Theme.surfaceAlt : Theme.surface
                        border.width: 1.5
                        border.color: Theme.isDarkMode ? "#0B0C0E" : Theme.border

                        Behavior on color { ColorAnimation { duration: 150; easing.type: Easing.OutCubic } }

                        Row {
                            id: histToggleRow
                            anchors.centerIn: parent
                            spacing: 5

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: root.historyExpanded ? "Hide" : "Show"
                                font.family: Theme.fontHeading
                                font.pixelSize: 10
                                font.bold: true
                                color: Theme.textPrimary
                            }

                            BIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                name: "chevron-down"
                                size: 11
                                color: Theme.textPrimary
                                rotation: root.historyExpanded ? 180 : 0

                                Behavior on rotation { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                            }
                        }

                        HoverHandler {
                            id: histToggleHover
                            cursorShape: Qt.PointingHandCursor
                        }

                        TapHandler {
                            onTapped: root.historyExpanded = !root.historyExpanded
                        }
                    }
                ]

                ColumnLayout {
                    visible: root.historyExpanded
                    Layout.fillWidth: true
                    spacing: 4

                    Text {
                        visible: root.sessions.length === 0
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        Layout.bottomMargin: 4
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        text: "Completed and stopped Pomodoro sessions will appear here."
                        font.family: Theme.fontBody
                        font.pixelSize: 12
                        color: Theme.textSecondary
                    }

                    Repeater {
                        model: root.historyExpanded ? root.sessions : []
                        delegate: Rectangle {
                            id: sessRow
                            required property var modelData
                            readonly property int sid: Number(modelData.sessionId || 0)

                            Layout.fillWidth: true
                            implicitHeight: 42
                            radius: Theme.radius
                            color: sessHover.hovered ? Theme.surfaceAlt : "transparent"

                            Behavior on color { ColorAnimation { duration: 150; easing.type: Easing.OutCubic } }

                            HoverHandler { id: sessHover }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 8
                                spacing: 10

                                Rectangle {
                                    Layout.preferredWidth: 8
                                    Layout.preferredHeight: 8
                                    radius: 4
                                    color: String(sessRow.modelData.colorHex || Theme.accent)
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: String(sessRow.modelData.taskTitle || "Free Focus")
                                    elide: Text.ElideRight
                                    font.family: Theme.fontHeading
                                    font.pixelSize: 12
                                    font.bold: true
                                    color: Theme.textPrimary
                                }

                                Text {
                                    text: {
                                        const parts = [String(sessRow.modelData.dateLabel || "")]
                                        const tl = String(sessRow.modelData.timeLabel || "")
                                        if (tl.length > 0) parts.push(tl)
                                        return parts.join(" · ")
                                    }
                                    font.family: Theme.fontBody
                                    font.pixelSize: 11
                                    color: Theme.textSecondary
                                }

                                Text {
                                    text: root.formatDuration(sessRow.modelData.elapsedSeconds)
                                    font.family: Theme.fontMono
                                    font.pixelSize: 12
                                    font.bold: true
                                    color: Theme.textPrimary
                                    Layout.minimumWidth: 46
                                    horizontalAlignment: Text.AlignRight
                                }

                                BIconButton {
                                    readonly property bool canShow: sessHover.hovered && sessRow.sid > 0
                                    opacity: canShow ? 1.0 : 0.0
                                    enabled: canShow
                                    iconName: "trash"
                                    size: 24
                                    iconSize: 11
                                    buttonColor: Theme.surface
                                    hoverButtonColor: Theme.danger
                                    iconColor: Theme.textSecondary
                                    hoverIconColor: "#FFFFFF"
                                    tooltipText: "Delete Session"
                                    onClicked: TaskManager.deleteFocusSession(sessRow.sid)

                                    Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }
                                }
                            }
                        }
                    }
                }
            }

            Item { Layout.preferredHeight: 8 }
        }
    }
}
