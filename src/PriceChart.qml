import QtQuick

// The selected symbol's chart. The line is painted left to right even when the
// window is mirrored: time does not run backwards.
Canvas {
    id: canvas
    property var closes: []
    property real referencePrice: 0
    property bool showReference: false
    property color lineColor: "#9ece6a"
    property color referenceColor: "#5c5c66"
    property color guideColor: "#e6e6e9"
    property int hoverIndex: -1

    onClosesChanged: requestPaint()
    onReferencePriceChanged: requestPaint()
    onShowReferenceChanged: requestPaint()
    onLineColorChanged: requestPaint()
    onReferenceColorChanged: requestPaint()
    onGuideColorChanged: requestPaint()
    onHoverIndexChanged: requestPaint()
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
        if (showReference && isFinite(referencePrice)) {
            if (referencePrice < min)
                min = referencePrice
            if (referencePrice > max)
                max = referencePrice
        }
        var span = max - min
        if (span <= 0)
            span = Math.abs(max) * 0.02 || 1
        var pad = span * 0.1
        min -= pad
        max += pad
        span = max - min

        function yOf(value) {
            return height - ((value - min) / span) * (height - 16) - 8
        }
        function xOf(index) {
            return index / (closes.length - 1) * (width - 1)
        }

        if (showReference && isFinite(referencePrice)) {
            ctx.strokeStyle = referenceColor
            ctx.lineWidth = 1
            ctx.setLineDash([4, 4])
            ctx.beginPath()
            ctx.moveTo(0, yOf(referencePrice))
            ctx.lineTo(width, yOf(referencePrice))
            ctx.stroke()
            ctx.setLineDash([])
        }

        ctx.beginPath()
        ctx.moveTo(xOf(0), yOf(closes[0]))
        for (let j = 1; j < closes.length; ++j)
            ctx.lineTo(xOf(j), yOf(closes[j]))
        ctx.strokeStyle = lineColor
        ctx.lineWidth = 2
        ctx.lineJoin = "round"
        ctx.lineCap = "round"
        ctx.stroke()

        ctx.beginPath()
        ctx.moveTo(xOf(0), yOf(closes[0]))
        for (let k = 1; k < closes.length; ++k)
            ctx.lineTo(xOf(k), yOf(closes[k]))
        ctx.lineTo(xOf(closes.length - 1), height)
        ctx.lineTo(0, height)
        ctx.closePath()
        var gradient = ctx.createLinearGradient(0, 0, 0, height)
        gradient.addColorStop(0, Qt.rgba(lineColor.r, lineColor.g, lineColor.b, 0.42))
        gradient.addColorStop(1, Qt.rgba(lineColor.r, lineColor.g, lineColor.b, 0))
        ctx.fillStyle = gradient
        ctx.fill()

        if (hoverIndex >= 0 && hoverIndex < closes.length) {
            const hx = xOf(hoverIndex)
            const hy = yOf(closes[hoverIndex])
            ctx.strokeStyle = guideColor
            ctx.globalAlpha = 0.4
            ctx.lineWidth = 1
            ctx.beginPath()
            ctx.moveTo(hx, 0)
            ctx.lineTo(hx, height)
            ctx.stroke()
            ctx.globalAlpha = 1
            ctx.fillStyle = lineColor
            ctx.beginPath()
            ctx.arc(hx, hy, 4.5, 0, Math.PI * 2)
            ctx.fill()
            ctx.strokeStyle = guideColor
            ctx.lineWidth = 1.5
            ctx.stroke()
        }
    }
}
