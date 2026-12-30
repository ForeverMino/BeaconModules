pragma ComponentBehavior: Bound
import QtQuick
import BeaconModules

Item {
    id: root

    property string name: "settings" // "gym", "financials", "settings", "chevron-down", "check", "x", "refresh"
    property color color: Theme.textPrimary
    property int size: 22

    implicitWidth: size
    implicitHeight: size

    readonly property bool isGlyph: root.name === "check" || root.name === "x" || root.name === "cross" || root.name === "close" || root.name === "chevron-down" || root.name === "refresh" || root.name === "star"

    // Fast, synchronous, zero-flicker glyph renderer for action buttons
    Text {
        id: glyphIcon
        anchors.centerIn: parent
        visible: root.isGlyph
        text: {
            if (root.name === "check") return "✓";
            if (root.name === "x" || root.name === "cross" || root.name === "close") return "✕";
            if (root.name === "chevron-down") return "▾";
            if (root.name === "refresh") return "↻";
            if (root.name === "star") return "★";
            return "";
        }
        font.family: Theme.fontBody
        font.pixelSize: root.name === "chevron-down" ? root.size : (root.name === "star" ? Math.round(root.size * 0.95) : Math.round(root.size * 0.85))
        font.bold: true
        color: root.color
    }

    // Lazy-loaded synchronous 2D Canvas (only allocated for non-empty vector icons; stays alive across visibility toggles)
    Loader {
        id: canvasLoader
        anchors.fill: parent
        active: !root.isGlyph && root.name.length > 0
        sourceComponent: canvasComponent
    }

    Component {
        id: canvasComponent

        Canvas {
            id: customCanvas
            anchors.fill: parent
            renderTarget: Canvas.Image
            renderStrategy: Canvas.Immediate
            smooth: true

            function schedulePaint() {
                if (available && width > 0 && height > 0) requestPaint();
            }

            Component.onCompleted: schedulePaint()
            onAvailableChanged: schedulePaint()
            onWidthChanged: schedulePaint()
            onHeightChanged: schedulePaint()

            onPaint: {
                if (width <= 0 || height <= 0) return;
                var ctx = getContext("2d");
                if (!ctx) return;

            ctx.clearRect(0, 0, width, height);
            ctx.save();

            ctx.scale(width / 24.0, height / 24.0);
            ctx.translate(12, 12);

            ctx.strokeStyle = root.color;
            ctx.fillStyle = root.color;
            ctx.lineWidth = 2.0;
            ctx.lineCap = "round";
            ctx.lineJoin = "round";

            if (root.name === "gym") {
                ctx.rotate(-40 * Math.PI / 180);

                ctx.beginPath();
                ctx.moveTo(-9, 0);
                ctx.lineTo(9, 0);
                ctx.stroke();

                ctx.fillRect(-6.5, -5.5, 2.2, 11);
                ctx.fillRect(4.3, -5.5, 2.2, 11);
                ctx.fillRect(-9.2, -3.8, 1.8, 7.6);
                ctx.fillRect(7.4, -3.8, 1.8, 7.6);

                ctx.beginPath();
                ctx.moveTo(-1.5, 0);
                ctx.lineTo(1.5, 0);
                ctx.lineWidth = 3.0;
                ctx.stroke();
            }
            else if (root.name === "financials") {
                ctx.rotate(-15 * Math.PI / 180);

                const w = 18;
                const h = 12;
                const x = -w / 2;
                const y = -h / 2;
                const r = 1.5;

                ctx.beginPath();
                ctx.moveTo(x + r, y);
                ctx.lineTo(x + w - r, y);
                ctx.arcTo(x + w, y, x + w, y + r, r);
                ctx.lineTo(x + w, y + h - r);
                ctx.arcTo(x + w, y + h, x + w - r, y + h, r);
                ctx.lineTo(x + r, y + h);
                ctx.arcTo(x, y + h, x, y + h - r, r);
                ctx.lineTo(x, y + r);
                ctx.arcTo(x, y, x + r, y, r);
                ctx.closePath();
                ctx.stroke();

                ctx.beginPath();
                ctx.moveTo(x, y + 3.2);
                ctx.lineTo(x + w, y + 3.2);
                ctx.lineWidth = 1.5;
                ctx.stroke();

                ctx.beginPath();
                ctx.rect(x + 2.5, y + 6.0, 3.2, 2.8);
                ctx.stroke();

                ctx.beginPath();
                ctx.moveTo(x + 7.5, y + 8.0);
                ctx.lineTo(x + w - 2.5, y + 8.0);
                ctx.lineWidth = 1.2;
                ctx.stroke();
            }
            else if (root.name === "settings") {
                ctx.beginPath();
                ctx.arc(0, 0, 3.5, 0, 2 * Math.PI);
                ctx.stroke();

                for (let i = 0; i < 6; ++i) {
                    const angle = (i * Math.PI) / 3.0;
                    const x1 = Math.cos(angle) * 5.2;
                    const y1 = Math.sin(angle) * 5.2;
                    const x2 = Math.cos(angle) * 8.4;
                    const y2 = Math.sin(angle) * 8.4;

                    ctx.beginPath();
                    ctx.moveTo(x1, y1);
                    ctx.lineTo(x2, y2);
                    ctx.stroke();
                }

            }
            else if (root.name === "target") {
                ctx.beginPath();
                ctx.arc(0, 0, 7.5, 0, 2 * Math.PI);
                ctx.stroke();

                ctx.beginPath();
                ctx.arc(0, 0, 4.2, 0, 2 * Math.PI);
                ctx.stroke();

                ctx.beginPath();
                ctx.arc(0, 0, 1.8, 0, 2 * Math.PI);
                ctx.fill();

                ctx.beginPath();
                ctx.moveTo(0, -9.5); ctx.lineTo(0, -7.5);
                ctx.moveTo(0, 7.5);  ctx.lineTo(0, 9.5);
                ctx.moveTo(-9.5, 0); ctx.lineTo(-7.5, 0);
                ctx.moveTo(7.5, 0);  ctx.lineTo(9.5, 0);
                ctx.lineWidth = 1.6;
                ctx.stroke();
            }
            else if (root.name === "alert") {
                ctx.beginPath();
                ctx.moveTo(0, -8.5);
                ctx.lineTo(8.5, 7.5);
                ctx.lineTo(-8.5, 7.5);
                ctx.closePath();
                ctx.stroke();

                ctx.beginPath();
                ctx.moveTo(0, -3.5);
                ctx.lineTo(0, 2.0);
                ctx.lineWidth = 2.0;
                ctx.stroke();

                ctx.beginPath();
                ctx.arc(0, 5.0, 1.0, 0, 2 * Math.PI);
                ctx.fill();
            }
            else if (root.name === "zap") {
                ctx.beginPath();
                ctx.moveTo(1.5, -8.5);
                ctx.lineTo(-6.5, 0.5);
                ctx.lineTo(-0.5, 0.5);
                ctx.lineTo(-1.5, 8.5);
                ctx.lineTo(6.5, -0.5);
                ctx.lineTo(0.5, -0.5);
                ctx.closePath();
                ctx.fill();
            }
            else if (root.name === "credit-card" || root.name === "card") {
                ctx.lineWidth = 1.8;
                ctx.strokeRect(-9.5, -6.5, 19, 13);
                ctx.fillRect(-9.5, -2.5, 19, 2.5);
                ctx.fillRect(-6.5, 2.0, 3.5, 2.5);
            }
            else if (root.name === "bank") {
                ctx.lineWidth = 1.8;
                // Triangular roof / pediment
                ctx.beginPath();
                ctx.moveTo(-9, -2.5);
                ctx.lineTo(0, -8.5);
                ctx.lineTo(9, -2.5);
                ctx.closePath();
                ctx.stroke();
                // Roof baseline
                ctx.beginPath();
                ctx.moveTo(-9.5, -1.0);
                ctx.lineTo(9.5, -1.0);
                ctx.stroke();
                // 3 pillars
                ctx.fillRect(-7.5, 0.5, 2.2, 6.5);
                ctx.fillRect(-1.1, 0.5, 2.2, 6.5);
                ctx.fillRect(5.3, 0.5, 2.2, 6.5);
                // Foundation / steps
                ctx.fillRect(-9.5, 7.0, 19, 2.0);
            }
            else if (root.name === "wallet") {
                ctx.lineWidth = 1.8;
                // Wallet body
                ctx.strokeRect(-9.0, -6.5, 18, 13);
                // Card slot / flap line
                ctx.beginPath();
                ctx.moveTo(-9.0, -2.0);
                ctx.lineTo(9.0, -2.0);
                ctx.stroke();
                // Clasp
                ctx.fillRect(3.5, -0.5, 5.5, 4.0);
                ctx.beginPath();
                ctx.arc(6.2, 1.5, 0.9, 0, 2 * Math.PI);
                ctx.fillStyle = Theme.surface;
                ctx.fill();
                ctx.fillStyle = root.color;
            }
            else if (root.name === "beacon" || root.name === "logo") {
                ctx.lineWidth = 1.6;
                // Base
                ctx.strokeRect(-6.5, 7.0, 13, 2.5);
                // Shaft
                ctx.beginPath();
                ctx.moveTo(-4.5, 7.0);
                ctx.lineTo(-2.8, -1.0);
                ctx.lineTo(2.8, -1.0);
                ctx.lineTo(4.5, 7.0);
                ctx.closePath();
                ctx.stroke();
                // Walkway
                ctx.beginPath();
                ctx.moveTo(-4.5, -1.0);
                ctx.lineTo(4.5, -1.0);
                ctx.stroke();
                // Lantern
                ctx.strokeRect(-2.5, -5.0, 5, 4.0);
                // Cupola dome
                ctx.beginPath();
                ctx.arc(0, -5.0, 2.5, Math.PI, 0);
                ctx.closePath();
                ctx.stroke();
                // Finial
                ctx.beginPath();
                ctx.moveTo(0, -7.5);
                ctx.lineTo(0, -9.5);
                ctx.stroke();
                // Light beams
                ctx.beginPath();
                ctx.moveTo(-3.5, -3.0); ctx.lineTo(-9.0, -5.5);
                ctx.moveTo(-3.5, -3.0); ctx.lineTo(-9.0, -1.0);
                ctx.moveTo(3.5, -3.0);  ctx.lineTo(9.0, -5.5);
                ctx.moveTo(3.5, -3.0);  ctx.lineTo(9.0, -1.0);
                ctx.lineWidth = 1.2;
                ctx.stroke();
            }
            else if (root.name === "edit" || root.name === "pencil") {
                ctx.lineWidth = 2.0;
                // Classic diagonal pencil pointing bottom-left
                ctx.beginPath();
                ctx.moveTo(3.8, -7.8);
                ctx.lineTo(7.8, -3.8);
                ctx.lineTo(-3.6, 7.6);
                ctx.lineTo(-8.2, 8.2);
                ctx.lineTo(-7.6, 3.6);
                ctx.closePath();
                ctx.stroke();
                // Collar seam near eraser
                ctx.beginPath();
                ctx.moveTo(1.5, -5.5);
                ctx.lineTo(5.5, -1.5);
                ctx.lineWidth = 1.6;
                ctx.stroke();
            }
            else if (root.name === "chevron-left") {
                ctx.lineWidth = 2.2;
                ctx.beginPath();
                ctx.moveTo(3.5, -6.5);
                ctx.lineTo(-3.5, 0.0);
                ctx.lineTo(3.5, 6.5);
                ctx.stroke();
            }
            else if (root.name === "chevron-right") {
                ctx.lineWidth = 2.2;
                ctx.beginPath();
                ctx.moveTo(-3.5, -6.5);
                ctx.lineTo(3.5, 0.0);
                ctx.lineTo(-3.5, 6.5);
                ctx.stroke();
            }
            else if (root.name === "sidebar") {
                ctx.lineWidth = 1.8;
                // Outer panel frame
                const sw = 18;
                const sh = 14;
                const sx = -sw / 2;
                const sy = -sh / 2;
                const sr = 2.0;
                ctx.beginPath();
                ctx.moveTo(sx + sr, sy);
                ctx.lineTo(sx + sw - sr, sy);
                ctx.arcTo(sx + sw, sy, sx + sw, sy + sr, sr);
                ctx.lineTo(sx + sw, sy + sh - sr);
                ctx.arcTo(sx + sw, sy + sh, sx + sw - sr, sy + sh, sr);
                ctx.lineTo(sx + sr, sy + sh);
                ctx.arcTo(sx, sy + sh, sx, sy + sh - sr, sr);
                ctx.lineTo(sx, sy + sr);
                ctx.arcTo(sx, sy, sx + sr, sy, sr);
                ctx.closePath();
                ctx.stroke();
                // Vertical rail partition
                ctx.beginPath();
                ctx.moveTo(-3.0, sy);
                ctx.lineTo(-3.0, sy + sh);
                ctx.stroke();
            }
            else if (root.name === "chart") {
                ctx.lineWidth = 2.0;
                // Baseline
                ctx.beginPath();
                ctx.moveTo(-9.0, 8.0);
                ctx.lineTo(9.0, 8.0);
                ctx.stroke();
                // 3 ascending bars
                ctx.fillRect(-7.2, 1.0, 3.4, 7.0);
                ctx.fillRect(-1.7, -3.5, 3.4, 11.5);
                ctx.fillRect(3.8, -7.5, 3.4, 15.5);
            }
            else if (root.name === "pause") {
                ctx.fillRect(-6.0, -7.5, 4.0, 15.0);
                ctx.fillRect(2.0, -7.5, 4.0, 15.0);
            }
            else if (root.name === "play") {
                ctx.beginPath();
                ctx.moveTo(-5.0, -7.5);
                ctx.lineTo(7.5, 0.0);
                ctx.lineTo(-5.0, 7.5);
                ctx.closePath();
                ctx.fill();
            }
            else if (root.name === "timer") {
                ctx.lineWidth = 1.9;
                // Top crown
                ctx.beginPath();
                ctx.moveTo(-2.5, -9.5);
                ctx.lineTo(2.5, -9.5);
                ctx.moveTo(0.0, -9.5);
                ctx.lineTo(0.0, -7.0);
                ctx.stroke();
                // Clock body
                ctx.beginPath();
                ctx.arc(0.0, 1.0, 7.5, 0, 2 * Math.PI);
                ctx.stroke();
                // Hands
                ctx.beginPath();
                ctx.moveTo(0.0, 1.0);
                ctx.lineTo(0.0, -3.0);
                ctx.moveTo(0.0, 1.0);
                ctx.lineTo(3.5, 2.8);
                ctx.stroke();
            }
            else if (root.name === "attach" || root.name === "paperclip") {
                ctx.rotate(-45 * Math.PI / 180);
                ctx.lineWidth = 1.9;
                ctx.beginPath();
                ctx.moveTo(-4.5, -3.0);
                ctx.lineTo(4.5, -3.0);
                ctx.arc(4.5, 0.0, 3.0, -Math.PI / 2, Math.PI / 2, false);
                ctx.lineTo(-4.5, 3.0);
                ctx.arc(-4.5, 0.8, 2.2, Math.PI / 2, 1.5 * Math.PI, false);
                ctx.lineTo(3.5, -1.4);
                ctx.arc(3.5, -0.2, 1.2, -Math.PI / 2, Math.PI / 2, false);
                ctx.lineTo(-2.5, 1.0);
                ctx.stroke();
            }
            else if (root.name === "trash" || root.name === "delete") {
                ctx.lineWidth = 1.9;
                // Lid bar
                ctx.beginPath();
                ctx.moveTo(-7.5, -5.2);
                ctx.lineTo(7.5, -5.2);
                ctx.stroke();
                // Lid handle
                ctx.beginPath();
                ctx.moveTo(-2.8, -5.2);
                ctx.lineTo(-2.8, -7.8);
                ctx.lineTo(2.8, -7.8);
                ctx.lineTo(2.8, -5.2);
                ctx.stroke();
                // Bin body
                ctx.beginPath();
                ctx.moveTo(-5.8, -5.2);
                ctx.lineTo(-4.6, 7.6);
                ctx.lineTo(4.6, 7.6);
                ctx.lineTo(5.8, -5.2);
                ctx.stroke();
                // Inner vertical slats
                ctx.lineWidth = 1.6;
                ctx.beginPath();
                ctx.moveTo(-1.8, -2.0);
                ctx.lineTo(-1.5, 4.6);
                ctx.moveTo(1.8, -2.0);
                ctx.lineTo(1.5, 4.6);
                ctx.stroke();
            }
            else if (root.name === "sun") {
                ctx.lineWidth = 1.9;
                ctx.beginPath();
                ctx.arc(0, 0, 3.8, 0, 2 * Math.PI);
                ctx.stroke();

                for (let s = 0; s < 8; ++s) {
                    const sAngle = (s * Math.PI) / 4.0;
                    ctx.beginPath();
                    ctx.moveTo(Math.cos(sAngle) * 6.2, Math.sin(sAngle) * 6.2);
                    ctx.lineTo(Math.cos(sAngle) * 8.6, Math.sin(sAngle) * 8.6);
                    ctx.stroke();
                }
            }
            else if (root.name === "moon") {
                ctx.lineWidth = 1.9;
                ctx.beginPath();
                ctx.arc(0, 0, 7.5, -1.795, 0.224, true);
                ctx.arc(3.8, -3.8, 6.5, 1.000, -2.570, false);
                ctx.closePath();
                ctx.stroke();
            }
            else if (root.name === "notes" || root.name === "document") {
                ctx.lineWidth = 2.0;
                // Document outline with folded top-right corner
                ctx.beginPath();
                ctx.moveTo(-6.8, -8.8);
                ctx.lineTo(1.8, -8.8);
                ctx.lineTo(6.8, -3.8);
                ctx.lineTo(6.8, 8.8);
                ctx.lineTo(-6.8, 8.8);
                ctx.closePath();
                ctx.stroke();
                // Fold crease
                ctx.beginPath();
                ctx.moveTo(1.8, -8.8);
                ctx.lineTo(1.8, -3.8);
                ctx.lineTo(6.8, -3.8);
                ctx.stroke();
                // Cleanly spaced text lines (crisp at 14px-24px)
                ctx.lineWidth = 1.8;
                ctx.beginPath();
                ctx.moveTo(-3.4, 0.8);  ctx.lineTo(3.4, 0.8);
                ctx.moveTo(-3.4, 4.6);  ctx.lineTo(1.6, 4.6);
                ctx.stroke();
            }
            else if (root.name === "inbox") {
                ctx.lineWidth = 1.9;
                ctx.beginPath();
                ctx.moveTo(-6.5, -7.0);
                ctx.lineTo(6.5, -7.0);
                ctx.lineTo(9.0, 1.0);
                ctx.lineTo(9.0, 7.5);
                ctx.lineTo(-9.0, 7.5);
                ctx.lineTo(-9.0, 1.0);
                ctx.closePath();
                ctx.stroke();
                ctx.beginPath();
                ctx.moveTo(-9.0, 1.0);
                ctx.lineTo(-3.5, 1.0);
                ctx.lineTo(-2.0, 3.8);
                ctx.lineTo(2.0, 3.8);
                ctx.lineTo(3.5, 1.0);
                ctx.lineTo(9.0, 1.0);
                ctx.stroke();
            }
            else if (root.name === "calendar") {
                ctx.lineWidth = 1.9;
                ctx.strokeRect(-8.5, -5.5, 17.0, 14.0);
                ctx.beginPath();
                ctx.moveTo(-8.5, -1.0);
                ctx.lineTo(8.5, -1.0);
                ctx.moveTo(-4.5, -8.5);
                ctx.lineTo(-4.5, -4.0);
                ctx.moveTo(4.5, -8.5);
                ctx.lineTo(4.5, -4.0);
                ctx.stroke();
                ctx.fillRect(-5.0, 1.8, 2.4, 2.4);
                ctx.fillRect(-1.2, 1.8, 2.4, 2.4);
                ctx.fillRect(2.6, 1.8, 2.4, 2.4);
            }
            else if (root.name === "search") {
                ctx.lineWidth = 2.0;
                ctx.beginPath();
                ctx.arc(-1.8, -1.8, 6.2, 0, 2 * Math.PI);
                ctx.stroke();
                ctx.beginPath();
                ctx.moveTo(2.8, 2.8);
                ctx.lineTo(8.2, 8.2);
                ctx.stroke();
            }
            else if (root.name === "plus" || root.name === "add") {
                ctx.lineWidth = 2.2;
                ctx.beginPath();
                ctx.moveTo(0, -7.0);
                ctx.lineTo(0, 7.0);
                ctx.moveTo(-7.0, 0);
                ctx.lineTo(7.0, 0);
                ctx.stroke();
            }
            else if (root.name === "folder") {
                ctx.lineWidth = 1.9;
                ctx.beginPath();
                ctx.moveTo(-8.5, -6.5);
                ctx.lineTo(-2.0, -6.5);
                ctx.lineTo(0.2, -4.0);
                ctx.lineTo(8.5, -4.0);
                ctx.lineTo(8.5, 7.0);
                ctx.lineTo(-8.5, 7.0);
                ctx.closePath();
                ctx.stroke();
            }
            else if (root.name === "filter") {
                ctx.lineWidth = 1.9;
                ctx.beginPath();
                ctx.moveTo(-8.5, -6.0);
                ctx.lineTo(8.5, -6.0);
                ctx.moveTo(-5.5, 0.0);
                ctx.lineTo(5.5, 0.0);
                ctx.moveTo(-2.5, 6.0);
                ctx.lineTo(2.5, 6.0);
                ctx.stroke();
            }
            else if (root.name === "stop") {
                ctx.fillRect(-6.8, -6.8, 13.6, 13.6);
            }
            else if (root.name === "clock") {
                ctx.lineWidth = 1.9;
                ctx.beginPath();
                ctx.arc(0, 0, 8.0, 0, 2 * Math.PI);
                ctx.stroke();
                ctx.beginPath();
                ctx.moveTo(0, -4.5);
                ctx.lineTo(0, 0.5);
                ctx.lineTo(3.8, 2.5);
                ctx.stroke();
            }
            else if (root.name === "repeat") {
                ctx.lineWidth = 1.9;
                // Top arrow right
                ctx.beginPath();
                ctx.moveTo(-7.5, -1.5);
                ctx.lineTo(-7.5, -4.5);
                ctx.lineTo(6.5, -4.5);
                ctx.stroke();
                ctx.beginPath();
                ctx.moveTo(4.0, -7.5);
                ctx.lineTo(7.5, -4.5);
                ctx.lineTo(4.0, -1.5);
                ctx.stroke();
                // Bottom arrow left
                ctx.beginPath();
                ctx.moveTo(7.5, 1.5);
                ctx.lineTo(7.5, 4.5);
                ctx.lineTo(-6.5, 4.5);
                ctx.stroke();
                ctx.beginPath();
                ctx.moveTo(-4.0, 1.5);
                ctx.lineTo(-7.5, 4.5);
                ctx.lineTo(-4.0, 7.5);
                ctx.stroke();
            }
            else if (root.name === "undo") {
                ctx.lineWidth = 2.0;
                ctx.beginPath();
                ctx.moveTo(-7.5, -2.0);
                ctx.lineTo(-3.2, -6.2);
                ctx.moveTo(-7.5, -2.0);
                ctx.lineTo(-3.2, 2.2);
                ctx.stroke();
                ctx.beginPath();
                ctx.moveTo(-7.0, -2.0);
                ctx.lineTo(2.0, -2.0);
                ctx.arc(2.0, 2.8, 4.8, -Math.PI / 2, Math.PI / 2, false);
                ctx.lineTo(-3.5, 7.6);
                ctx.stroke();
            }
            else if (root.name === "flame" || root.name === "focus") {
                ctx.lineWidth = 1.9;
                // Outer stylized flame
                ctx.beginPath();
                ctx.moveTo(0.0, -9.2);
                ctx.bezierCurveTo(3.5, -5.0, 7.2, -2.2, 7.2, 2.2);
                ctx.bezierCurveTo(7.2, 6.4, 4.0, 9.0, 0.0, 9.0);
                ctx.bezierCurveTo(-4.0, 9.0, -7.2, 6.4, -7.2, 2.2);
                ctx.bezierCurveTo(-7.2, -0.6, -5.6, -3.2, -3.8, -4.6);
                ctx.bezierCurveTo(-3.6, -2.2, -2.4, -1.2, -1.4, -1.2);
                ctx.bezierCurveTo(-2.4, -4.2, -1.5, -7.0, 0.0, -9.2);
                ctx.closePath();
                ctx.stroke();
                // Inner core flame
                ctx.beginPath();
                ctx.moveTo(0.2, 1.2);
                ctx.bezierCurveTo(2.2, 2.8, 2.8, 4.6, 2.2, 6.4);
                ctx.bezierCurveTo(1.4, 7.6, -1.4, 7.6, -2.2, 6.4);
                ctx.bezierCurveTo(-2.8, 4.8, -1.6, 2.8, 0.2, 1.2);
                ctx.closePath();
                ctx.fill();
            }
            else if (root.name === "coffee" || root.name === "rest") {
                ctx.lineWidth = 1.55;
                // Cup body
                ctx.beginPath();
                ctx.moveTo(-7.5, -1.5);
                ctx.lineTo(4.5, -1.5);
                ctx.lineTo(3.6, 5.2);
                ctx.bezierCurveTo(3.2, 7.2, 1.2, 8.2, -1.5, 8.2);
                ctx.bezierCurveTo(-4.2, 8.2, -6.2, 7.2, -6.6, 5.2);
                ctx.closePath();
                ctx.stroke();
                // Cup handle
                ctx.beginPath();
                ctx.moveTo(4.4, -0.2);
                ctx.bezierCurveTo(8.2, -0.2, 8.2, 4.8, 3.9, 4.8);
                ctx.stroke();
                // Saucer line
                ctx.beginPath();
                ctx.moveTo(-8.5, 9.5);
                ctx.lineTo(6.0, 9.5);
                ctx.stroke();
                // Steam wisps
                ctx.lineWidth = 1.4;
                ctx.beginPath();
                ctx.moveTo(-3.5, -4.2);
                ctx.quadraticCurveTo(-4.8, -6.4, -3.2, -8.8);
                ctx.moveTo(0.8, -4.2);
                ctx.quadraticCurveTo(-0.5, -6.4, 1.1, -8.8);
                ctx.stroke();
            }
            else if (root.name === "leaf") {
                ctx.lineWidth = 1.55;
                // Graceful leaf outline (from bottom-left base to top-right tip)
                ctx.beginPath();
                ctx.moveTo(-5.8, 5.8);
                ctx.bezierCurveTo(-9.0, -1.2, -2.5, -8.6, 7.6, -7.6);
                ctx.bezierCurveTo(8.6, 2.5, 1.2, 9.0, -5.8, 5.8);
                ctx.closePath();
                ctx.stroke();
                // Stem + central midrib
                ctx.beginPath();
                ctx.moveTo(-8.4, 8.4);
                ctx.quadraticCurveTo(-2.0, 2.0, 4.2, -4.2);
                ctx.stroke();
                // Two subtle side veins
                ctx.lineWidth = 1.25;
                ctx.beginPath();
                ctx.moveTo(-2.6, 2.6);
                ctx.lineTo(-3.2, -1.4);
                ctx.moveTo(0.8, -0.8);
                ctx.lineTo(4.2, -0.2);
                ctx.stroke();
            }
            else if (root.name === "headphones") {
                ctx.lineWidth = 1.55;
                // Over-ear headband arc
                ctx.beginPath();
                ctx.arc(0, 0.5, 7.8, Math.PI, 0, false);
                ctx.stroke();
                // Left earcup
                ctx.beginPath();
                ctx.moveTo(-7.8, 0.5);
                ctx.lineTo(-7.8, 5.8);
                ctx.bezierCurveTo(-7.8, 7.4, -6.6, 8.2, -5.2, 8.2);
                ctx.lineTo(-4.4, 8.2);
                ctx.lineTo(-4.4, 1.2);
                ctx.lineTo(-5.2, 1.2);
                ctx.bezierCurveTo(-6.6, 1.2, -7.8, 1.8, -7.8, 2.8);
                ctx.stroke();
                // Right earcup
                ctx.beginPath();
                ctx.moveTo(7.8, 0.5);
                ctx.lineTo(7.8, 5.8);
                ctx.bezierCurveTo(7.8, 7.4, 6.6, 8.2, 5.2, 8.2);
                ctx.lineTo(4.4, 8.2);
                ctx.lineTo(4.4, 1.2);
                ctx.lineTo(5.2, 1.2);
                ctx.bezierCurveTo(6.6, 1.2, 7.8, 1.8, 7.8, 2.8);
                ctx.stroke();
            }
            else if (root.name === "pin") {
                ctx.rotate(45 * Math.PI / 180);
                ctx.lineWidth = 1.9;
                // Pin head bar
                ctx.beginPath();
                ctx.moveTo(-4.0, -8.5);
                ctx.lineTo(4.0, -8.5);
                ctx.stroke();
                // Pin body tapering into flange
                ctx.beginPath();
                ctx.moveTo(-2.6, -8.5);
                ctx.lineTo(-3.4, -1.5);
                ctx.lineTo(-6.2, 1.5);
                ctx.lineTo(6.2, 1.5);
                ctx.lineTo(3.4, -1.5);
                ctx.lineTo(2.6, -8.5);
                ctx.closePath();
                ctx.stroke();
                // Pin needle
                ctx.beginPath();
                ctx.moveTo(0.0, 1.5);
                ctx.lineTo(0.0, 9.0);
                ctx.stroke();
            }
            else if (root.name === "export" || root.name === "share") {
                ctx.lineWidth = 2.0;
                // Upward export arrow
                ctx.beginPath();
                ctx.moveTo(0.0, 2.0);
                ctx.lineTo(0.0, -7.5);
                ctx.stroke();

                ctx.beginPath();
                ctx.moveTo(-4.0, -3.5);
                ctx.lineTo(0.0, -7.5);
                ctx.lineTo(4.0, -3.5);
                ctx.stroke();

                // Open bottom tray
                ctx.beginPath();
                ctx.moveTo(-7.5, 1.5);
                ctx.lineTo(-7.5, 6.0);
                ctx.quadraticCurveTo(-7.5, 7.5, -6.0, 7.5);
                ctx.lineTo(6.0, 7.5);
                ctx.quadraticCurveTo(7.5, 7.5, 7.5, 6.0);
                ctx.lineTo(7.5, 1.5);
                ctx.stroke();
            }
            else if (root.name === "mic" || root.name === "microphone") {
                ctx.lineWidth = 1.9;
                // Microphone capsule
                const cw = 6.4;
                const ch = 10.6;
                const cx = -cw * 0.5;
                const cy = -9.0;
                const cr = cw * 0.5;
                ctx.beginPath();
                ctx.moveTo(cx + cr, cy);
                ctx.arcTo(cx + cw, cy, cx + cw, cy + cr, cr);
                ctx.lineTo(cx + cw, cy + ch - cr);
                ctx.arcTo(cx + cw, cy + ch, cx + cw - cr, cy + ch, cr);
                ctx.arcTo(cx, cy + ch, cx, cy + ch - cr, cr);
                ctx.lineTo(cx, cy + cr);
                ctx.arcTo(cx, cy, cx + cr, cy, cr);
                ctx.closePath();
                ctx.stroke();

                // U-shaped cradle around lower capsule
                ctx.beginPath();
                ctx.arc(0, -1.2, 6.2, 0.08 * Math.PI, 0.92 * Math.PI);
                ctx.stroke();

                // Stem & base
                ctx.beginPath();
                ctx.moveTo(0, 5.0);
                ctx.lineTo(0, 8.6);
                ctx.moveTo(-4.0, 8.6);
                ctx.lineTo(4.0, 8.6);
                ctx.stroke();
            }
            else if (root.name === "columns" || root.name === "layout") {
                ctx.lineWidth = 1.9;
                const w = 18;
                const h = 15;
                const x = -w / 2;
                const y = -h / 2;
                const r = 2.0;
                ctx.beginPath();
                ctx.moveTo(x + r, y);
                ctx.lineTo(x + w - r, y);
                ctx.arcTo(x + w, y, x + w, y + r, r);
                ctx.lineTo(x + w, y + h - r);
                ctx.arcTo(x + w, y + h, x + w - r, y + h, r);
                ctx.lineTo(x + r, y + h);
                ctx.arcTo(x, y + h, x, y + h - r, r);
                ctx.lineTo(x, y + r);
                ctx.arcTo(x, y, x + r, y, r);
                ctx.closePath();
                ctx.stroke();

                // Center vertical split divider
                ctx.beginPath();
                ctx.moveTo(0, y);
                ctx.lineTo(0, y + h);
                ctx.stroke();
            }
            else if (root.name === "grid" || root.name === "matrix") {
                ctx.lineWidth = 1.9;
                const s = 6.2;
                const g = 2.6;
                ctx.strokeRect(-g / 2 - s, -g / 2 - s, s, s);
                ctx.strokeRect(g / 2, -g / 2 - s, s, s);
                ctx.strokeRect(-g / 2 - s, g / 2, s, s);
                ctx.strokeRect(g / 2, g / 2, s, s);
            }
            else if (root.name === "more" || root.name === "dots") {
                ctx.fillStyle = String(root.color);
                const r = 1.75;
                const xs = [-6.0, 0.0, 6.0];
                for (let i = 0; i < xs.length; ++i) {
                    ctx.beginPath();
                    ctx.arc(xs[i], 0, r, 0, Math.PI * 2);
                    ctx.fill();
                }
            }
            ctx.restore();
        }

            Connections {
                target: root
                function onColorChanged() { customCanvas.schedulePaint(); }
                function onNameChanged() { customCanvas.schedulePaint(); }
            }

            Connections {
                target: Theme
                enabled: root.name === "wallet"
                function onColorsChanged() { customCanvas.schedulePaint(); }
            }
        }
    }
}
