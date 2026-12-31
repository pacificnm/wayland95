import QtQuick
import Win95Ui

// A computer with a screen in its system's color (off: dark), on a 32-pixel
// grid scaled to `size`. A skin with icons of its own has one for them all.
Canvas {
    id: icon

    property string kind: "pc"
    property string state: "off"
    property int size: 32

    width: size
    height: size
    onKindChanged: requestPaint()
    onStateChanged: requestPaint()

    readonly property string art: Theme.icon(["machines"], size)
    onArtChanged: requestPaint()
    SkinIcon { anchors.fill: parent; source: icon.art }

    readonly property var screens: ({
        sun: "#e08020", next: "#404040", mac: "#80a0ff", hp: "#0080c0", ibm: "#0000c0", terminal: "#008000",
        bsd: "#c00000", dos: "#000080", win: "#008080", linux: "#c0a000", pc: "#4080c0",
    })

    onPaint: {
        var ctx = getContext("2d");
        ctx.reset();
        if (icon.art !== "") {
            ctx.clearRect(0, 0, width, height);
            return;
        }
        ctx.scale(size / 32, size / 32);
        function rect(x, y, w, h, c) { ctx.fillStyle = c; ctx.fillRect(x, y, w, h); }
        function frame(x, y, w, h, fill) { rect(x, y, w, h, "#000000"); rect(x + 1, y + 1, w - 2, h - 2, fill); }
        // the monitor
        frame(4, 1, 24, 19, "#c0c0c0");
        rect(5, 2, 22, 1, "#ffffff"); rect(5, 2, 1, 17, "#ffffff");
        rect(5, 18, 22, 1, "#808080"); rect(26, 2, 1, 17, "#808080");
        var on = state !== "off";
        frame(7, 4, 18, 13, on ? (screens[kind] || screens.pc) : "#303030");
        if (on) {
            rect(9, 6, 8, 1, "#ffffff"); rect(9, 8, 11, 1, "#ffffff"); rect(9, 10, 5, 1, "#ffffff");
        }
        if (state === "paused") {
            rect(12, 7, 3, 8, "#ffff00"); rect(17, 7, 3, 8, "#ffff00");
        }
        // the box under it
        frame(1, 20, 30, 10, "#c0c0c0");
        rect(2, 21, 28, 1, "#ffffff"); rect(2, 28, 28, 1, "#808080");
        frame(17, 23, 11, 3, "#808080");
        rect(4, 24, 3, 2, on ? "#00ff00" : "#606060");
    }
}
