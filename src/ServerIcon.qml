import QtQuick

// Two rack units with a status light each, drawn so it takes any color.
Canvas {
    id: icon
    property color color: "#f2f2f2"
    property color light: color
    width: 22
    height: 22
    onColorChanged: requestPaint()
    onLightChanged: requestPaint()

    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        const w = width, h = height, gap = h * 0.12, unit = (h - gap) / 2, r = Math.min(3, w * 0.14)
        function box(y) {
            ctx.beginPath()
            ctx.moveTo(r, y); ctx.lineTo(w - r, y); ctx.quadraticCurveTo(w, y, w, y + r)
            ctx.lineTo(w, y + unit - r); ctx.quadraticCurveTo(w, y + unit, w - r, y + unit)
            ctx.lineTo(r, y + unit); ctx.quadraticCurveTo(0, y + unit, 0, y + unit - r)
            ctx.lineTo(0, y + r); ctx.quadraticCurveTo(0, y, r, y)
            ctx.closePath()
            ctx.fillStyle = icon.color
            ctx.fill()
            // Cut the light and two vents out, so the shape reads at 16 px.
            ctx.globalCompositeOperation = "destination-out"
            ctx.beginPath(); ctx.arc(w * 0.22, y + unit / 2, unit * 0.17, 0, Math.PI * 2); ctx.fill()
            ctx.fillRect(w * 0.48, y + unit * 0.42, w * 0.36, unit * 0.16)
            ctx.globalCompositeOperation = "source-over"
            if (icon.light !== icon.color) {
                ctx.fillStyle = icon.light
                ctx.beginPath(); ctx.arc(w * 0.22, y + unit / 2, unit * 0.17, 0, Math.PI * 2); ctx.fill()
            }
        }
        box(0)
        box(unit + gap)
    }
}
