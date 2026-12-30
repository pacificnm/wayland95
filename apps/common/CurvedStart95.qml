import QtQuick

// The Start button a skin's [StartMenu] Button=curved asks for: a shaded
// button as high as the taskbar, from the screen's left edge to a right side that
// curves out, with the skin's "start" icon and no words. The taskbar's own (StartButton.qml)
// and the one in Taskbar Properties' preview are this.
Item {
    id: button

    property bool pushed: false // held down, or its menu is open
    property int iconSize: 22
    readonly property real curve: Math.max(2, Math.round(height / 8)) // how far the right side bends

    implicitWidth: iconSize + 30

    Canvas {
        id: shape
        anchors.fill: parent
        readonly property var fill: button.pushed ? [Theme.accentTop, Theme.accentFill, Theme.accentBottom]
                                                  : [Theme.c.buttonTop || Theme.face, Theme.buttonFace, Theme.c.buttonBottom || Theme.buttonFace]
        readonly property color line: button.pushed ? Theme.accentBorder : Theme.buttonBorder
        onFillChanged: requestPaint()
        onLineChanged: requestPaint()
        onPaint: {
            var ctx = getContext("2d");
            var w = width, h = height, bend = button.curve * 2; // (a curve goes half way to its control point)
            var right = w - button.curve - 0.5;
            ctx.reset();
            var shade = ctx.createLinearGradient(0, 0, 0, h);
            shade.addColorStop(0, fill[0]);
            shade.addColorStop(0.5, fill[1]);
            shade.addColorStop(1, fill[2]);
            ctx.fillStyle = shade;
            ctx.beginPath();
            ctx.moveTo(0, 0);
            ctx.lineTo(right, 0);
            ctx.quadraticCurveTo(right + bend, h / 2, right, h);
            ctx.lineTo(0, h);
            ctx.fill();
            // a light line inside the curved side, then the side itself
            ctx.lineWidth = 1;
            ctx.strokeStyle = Qt.rgba(1, 1, 1, button.pushed ? 0.35 : 0.8);
            ctx.beginPath();
            ctx.moveTo(right - 1, 0);
            ctx.quadraticCurveTo(right - 1 + bend, h / 2, right - 1, h);
            ctx.stroke();
            ctx.strokeStyle = line;
            ctx.beginPath();
            ctx.moveTo(right, 0);
            ctx.quadraticCurveTo(right + bend, h / 2, right, h);
            ctx.stroke();
        }
    }
    SkinIcon {
        // in the middle of the shape, half way along its curve
        x: Math.round((button.width - button.curve / 2 - width) / 2)
        y: Math.round((button.height - height) / 2)
        width: button.iconSize
        height: button.iconSize
        source: Theme.icon(["start"], button.iconSize)
    }
}
