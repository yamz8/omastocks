import QtQuick

// A one-day line for a watchlist row. Painting stays left to right on purpose:
// a chart is a time series, and mirroring would run the day backwards.
Canvas {
    id: canvas
    property var closes: []
    property color lineColor: "#9ece6a"

    onClosesChanged: requestPaint()
    onLineColorChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    onPaint: {
        var ctx = getContext("2d")
        ctx.reset()
        ctx.clearRect(0, 0, width, height)
        if (!closes || closes.length < 2 || width < 2 || height < 2)
            return
        let min = closes[0]
        let max = closes[0]
        for (let i = 1; i < closes.length; ++i) {
            if (closes[i] < min)
                min = closes[i]
            if (closes[i] > max)
                max = closes[i]
        }
        var span = max - min
        if (span <= 0)
            span = Math.abs(max) * 0.02 || 1
        var pad = span * 0.15
        min -= pad
        max += pad
        span = max - min
        ctx.beginPath()
        ctx.strokeStyle = lineColor
        ctx.lineWidth = 1.5
        ctx.lineJoin = "round"
        ctx.lineCap = "round"
        for (let j = 0; j < closes.length; ++j) {
            const x = j / (closes.length - 1) * (width - 1)
            const y = height - ((closes[j] - min) / span) * (height - 4) - 2
            if (j === 0)
                ctx.moveTo(x, y)
            else
                ctx.lineTo(x, y)
        }
        ctx.stroke()
    }
}
