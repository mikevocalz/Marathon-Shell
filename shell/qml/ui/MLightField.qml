import QtQuick

// A static fallback for the system wallpaper. Draw only at the final
// size of the pane, with a bounded backing texture on high-DPI displays.
Item {
    id: field
    required property color accent
    required property color ground
    Rectangle {
        anchors.fill: parent
        color: field.ground
    }
    Canvas {
        id: art
        width: Math.max(1, Math.min(1024, field.width))
        height: Math.max(1, Math.min(1024, field.height))
        transform: Scale {
            xScale: field.width / art.width
            yScale: field.height / art.height
        }
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d");
            ctx.reset();
            const w = width, h = height;
            const tint = field.accent;
            const light = a => Qt.rgba(tint.r, tint.g, tint.b, a);
            const glow = ctx.createRadialGradient(w * 0.74, h * 0.62, 0, w * 0.74, h * 0.62, w * 0.86);
            glow.addColorStop(0, light(0.21));
            glow.addColorStop(1, light(0));
            ctx.fillStyle = glow;
            ctx.fillRect(0, 0, w, h);
            // Two fans meet at the same vanishing point as the icon cut.
            for (let side = 0; side < 2; ++side) {
                const wash = ctx.createLinearGradient(0, h, w, 0);
                wash.addColorStop(0, light(0.02));
                wash.addColorStop(0.52, light(0.38));
                wash.addColorStop(1, light(0));
                for (let i = 0; i < 64; ++i) {
                    const t = i / 63;
                    ctx.beginPath();
                    ctx.moveTo(-w * 0.1, h * (0.62 + t * 0.52 + side * 0.25));
                    ctx.bezierCurveTo(w * 0.46, h * (0.60 + t * 0.36), w * (0.82 - side * 0.19), h * (0.70 - t * 0.15), w * 1.12, h * (0.14 + t * 0.55 - side * 0.32));
                    ctx.strokeStyle = wash;
                    ctx.globalAlpha = (1 - t) * (side ? 0.52 : 1);
                    ctx.lineWidth = i === 0 ? 2 : 1;
                    ctx.stroke();
                }
            }
        }
    }
    onAccentChanged: if (art)
        art.requestPaint()
}
