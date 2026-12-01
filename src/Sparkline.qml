import QtQuick

// The last few minutes of one value, as a small filled line.
Canvas {
    id: spark

    property var values: []
    property real maximum: 100
    property color color: theme.accent

    onValuesChanged: requestPaint()
    onColorChanged: requestPaint()

    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        const n = values.length
        if (n < 2)
            return
        const w = width, h = height
        let top = maximum
        for (const v of values)
            top = Math.max(top, v)
        const step = w / (n - 1)
        const y = v => h - 1 - Math.max(0, v) / top * (h - 2)

        ctx.beginPath()
        ctx.moveTo(0, h)
        for (let i = 0; i < n; ++i)
            ctx.lineTo(i * step, y(values[i]))
        ctx.lineTo(w, h)
        ctx.closePath()
        ctx.fillStyle = "rgba(" + Math.round(color.r * 255) + "," + Math.round(color.g * 255) + "," + Math.round(color.b * 255) + ",0.16)"
        ctx.fill()

        ctx.beginPath()
        for (let i = 0; i < n; ++i) {
            if (i === 0) ctx.moveTo(0, y(values[0])); else ctx.lineTo(i * step, y(values[i]))
        }
        ctx.strokeStyle = color
        ctx.lineWidth = 1.5
        ctx.stroke()
    }
}
