import QtQuick

// A small drawing given pixel by pixel, for a square skin's controls: a row
// of characters each, # black, d dark gray, . the face's gray, W white and
// anything else clear.
Canvas {
    property var rows: []
    property var schemeColors: Theme.c

    width: rows.length ? rows[0].length : 0
    height: rows.length
    onRowsChanged: requestPaint()
    onSchemeColorsChanged: requestPaint()
    onPaint: {
        const ctx = getContext("2d");
        ctx.reset();
        const colors = { "#": Theme.dark, "d": Theme.edgeShadow, ".": Theme.face, "W": Theme.highlight };
        for (let y = 0; y < rows.length; ++y)
            for (let x = 0; x < rows[y].length; ++x)
                if (colors[rows[y][x]] !== undefined) {
                    ctx.fillStyle = colors[rows[y][x]];
                    ctx.fillRect(x, y, 1, 1);
                }
    }
}
