import QtQuick

// The Win95 dotted focus rectangle (alternating pixels); a thin rounded
// line with a flat skin, dots again with a shaded one.
Canvas {
    id: rect
    property color color: Theme.flat ? Theme.accentBorder : Theme.ink
    onPaint: {
        var ctx = getContext("2d");
        ctx.clearRect(0, 0, width, height);
        if (Theme.flat && !Theme.shaded) {
            var r = Math.min(4, width / 2, height / 2);
            ctx.strokeStyle = rect.color;
            ctx.lineWidth = 1;
            ctx.beginPath();
            ctx.roundedRect(0.5, 0.5, width - 1, height - 1, r, r);
            ctx.stroke();
            return;
        }
        ctx.fillStyle = rect.color;
        var w = Math.floor(width), h = Math.floor(height);
        for (var x = 0; x < w; x += 2) {
            ctx.fillRect(x, 0, 1, 1);
            ctx.fillRect(x, h - 1, 1, 1);
        }
        for (var y = 0; y < h; y += 2) {
            ctx.fillRect(0, y, 1, 1);
            ctx.fillRect(w - 1, y, 1, 1);
        }
    }
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onColorChanged: requestPaint()
}
