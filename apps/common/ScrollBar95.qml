import QtQuick

// A Win95 scrollbar driving a Flickable (ListView, GridView, a text
// area...). Vertical by default; set `orientation: Qt.Horizontal` for the
// bottom bar. Arrow buttons and the trough auto-repeat while held; the
// thumb drags. Hides itself when everything fits.
Item {
    id: bar

    property Flickable flickable
    property int orientation: Qt.Vertical
    property real stepSize: 20

    readonly property bool vertical: orientation === Qt.Vertical
    readonly property int buttonSize: 16
    // where the trough starts: a square skin's arrows are side by side, at
    // the bottom of an upright bar and the left of a flat one
    readonly property int troughStart: !Theme.square ? buttonSize : vertical ? 0 : 2 * buttonSize

    implicitWidth: vertical ? 16 : 100
    implicitHeight: vertical ? 100 : 16
    visible: needed

    readonly property real contentSize: !flickable ? 0 : (vertical ? flickable.contentHeight : flickable.contentWidth)
    readonly property real viewSize: !flickable ? 0 : (vertical ? flickable.height : flickable.width)
    readonly property real maxPos: Math.max(0, contentSize - viewSize)
    readonly property bool needed: contentSize > viewSize + 0.5
    readonly property real position: !flickable ? 0
        : (vertical ? flickable.contentY - flickable.originY : flickable.contentX - flickable.originX)

    function scrollTo(pos) {
        if (!flickable)
            return;
        var p = Math.max(0, Math.min(maxPos, pos));
        if (vertical)
            flickable.contentY = flickable.originY + p;
        else
            flickable.contentX = flickable.originX + p;
    }
    function scrollBy(delta) { scrollTo(position + delta); }

    // position along the bar's axis of a point in `item` coordinates
    function along(item, x, y) {
        var p = item.mapToItem(bar, x, y);
        return vertical ? p.y : p.x;
    }

    // a shaded skin's trough: darker at the left (or top) edge
    Rectangle {
        visible: Theme.shaded
        anchors.fill: parent
        border.color: Theme.border
        gradient: Gradient {
            orientation: bar.vertical ? Gradient.Horizontal : Gradient.Vertical
            GradientStop { position: 0; color: Qt.darker(Theme.buttonDown, 1.45) }
            GradientStop { position: 0.4; color: Qt.darker(Theme.buttonDown, 1.08) }
            GradientStop { position: 1; color: Theme.buttonDown }
        }
    }

    // trough: the classic white/gray checkerboard
    Canvas {
        id: trough
        x: bar.vertical ? 0 : bar.troughStart
        y: bar.vertical ? bar.troughStart : 0
        width: bar.vertical ? bar.width : bar.width - 2 * bar.buttonSize
        height: bar.vertical ? bar.height - 2 * bar.buttonSize : bar.height
        readonly property real length: bar.vertical ? height : width
        onPaint: {
            var ctx = getContext("2d");
            if (Theme.flat) {
                ctx.clearRect(0, 0, width, height);
                return;
            }
            ctx.fillStyle = Theme.face;
            ctx.fillRect(0, 0, width, height);
            ctx.fillStyle = Theme.square ? Theme.edgeShadow : Theme.highlight;
            for (var yy = 0; yy < height; ++yy)
                for (var xx = yy % 2; xx < width; xx += 2)
                    ctx.fillRect(xx, yy, 1, 1);
        }
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        // repaint when the color scheme changes
        property color faceColor: Theme.face
        onFaceColorChanged: requestPaint()
        property bool flat: Theme.flat
        onFlatChanged: requestPaint()
        property bool square: Theme.square
        onSquareChanged: requestPaint()

        MouseArea {
            id: troughMouse
            anchors.fill: parent
            property int direction: 0
            onPressed: (mouse) => {
                var p = bar.along(troughMouse, mouse.x, mouse.y);
                direction = p < bar.along(thumb, 0, 0) ? -1 : 1;
                bar.scrollBy(direction * bar.viewSize);
                repeat.start(direction * bar.viewSize, function () {
                    // stop once the thumb reaches the pointer
                    var q = bar.along(troughMouse, troughMouse.mouseX, troughMouse.mouseY);
                    var start = bar.along(thumb, 0, 0);
                    if ((troughMouse.direction < 0 && q >= start)
                            || (troughMouse.direction > 0 && q <= start + thumb.length))
                        return false;
                    return true;
                });
            }
            onReleased: repeat.stop()
        }
    }

    Item {
        id: thumb
        readonly property real length: Math.max(8, trough.length * (bar.contentSize > 0 ? bar.viewSize / bar.contentSize : 1))
        readonly property real offset: bar.maxPos > 0 ? (trough.length - length) * bar.position / bar.maxPos : 0
        x: bar.vertical ? 0 : trough.x + offset
        y: bar.vertical ? trough.y + offset : 0
        width: bar.vertical ? bar.width : length
        height: bar.vertical ? length : bar.height

        Bevel { anchors.fill: parent; style: "raised"; visible: !Theme.flat }
        Pixels95 { // a square skin's: a hollow in its middle
            visible: Theme.square && thumb.length >= 14
            anchors.centerIn: parent
            rows: [
                " d### ",
                "d#dddd",
                "#dd...",
                "#d..WW",
                "#d.WWW",
                " d.WW ",
            ]
        }
        Rectangle { // a shaded one's: as wide as the bar
            visible: Theme.shaded
            anchors.fill: parent
            radius: 5
            border.color: Theme.accentBorder
            gradient: Gradient {
                orientation: bar.vertical ? Gradient.Horizontal : Gradient.Vertical
                GradientStop { position: 0; color: thumbMouse.pressed ? Theme.accentFill : Theme.accentTop }
                GradientStop { position: 0.65; color: Theme.accentFill }
                GradientStop { position: 1; color: Theme.accentBottom }
            }
        }
        Rectangle { // a flat skin's: a narrow pill
            visible: Theme.flat && !Theme.shaded
            anchors.centerIn: parent
            width: bar.vertical ? 8 : parent.width - 4
            height: bar.vertical ? parent.height - 4 : 8
            radius: 4
            color: thumbMouse.pressed ? Theme.accentBorder : thumbMouse.containsMouse ? Theme.shadow : Theme.dark
        }

        MouseArea {
            id: thumbMouse
            hoverEnabled: Theme.flat
            anchors.fill: parent
            property real startMouse: 0
            property real startPos: 0
            onPressed: (mouse) => {
                startMouse = bar.along(thumbMouse, mouse.x, mouse.y);
                startPos = bar.position;
            }
            onPositionChanged: (mouse) => {
                if (!pressed)
                    return;
                var travel = trough.length - thumb.length;
                if (travel <= 0)
                    return;
                var d = bar.along(thumbMouse, mouse.x, mouse.y) - startMouse;
                bar.scrollTo(startPos + d * bar.maxPos / travel);
            }
        }
    }

    component ArrowButton: Item {
        id: arrowButton
        property string glyph
        signal stepped()
        width: bar.buttonSize
        height: bar.buttonSize
        readonly property bool down: arrowMouse.pressed && arrowMouse.containsMouse
        Bevel { anchors.fill: parent; style: !arrowButton.down ? "raised" : Theme.square ? "pressed" : "thinSunken"; role: "button"; visible: !Theme.flat || arrowButton.down || Theme.shaded }
        Pixels95 {
            visible: Theme.square
            anchors.centerIn: parent
            rotation: ({ "▲": 0, "▶": 90, "▼": 180, "◀": 270 })[arrowButton.glyph]
            rows: [
                "    d    ",
                "    #    ",
                "   d#d   ",
                "   ###   ",
                "  d###d  ",
                "  #####  ",
                " d#####d ",
                " ####### ",
                "d#######d",
            ]
        }
        Mark95 {
            visible: !Theme.square
            anchors.centerIn: parent
            anchors.horizontalCenterOffset: arrowButton.down ? 1 : 0
            anchors.verticalCenterOffset: arrowButton.down ? 1 : 0
            text: arrowButton.glyph
            font.pixelSize: 7
            color: Theme.flat && !Theme.shaded ? Theme.shadow : Theme.text
        }
        MouseArea {
            id: arrowMouse
            anchors.fill: parent
            onPressed: {
                arrowButton.stepped();
                repeat.start(0, null, arrowButton);
            }
            onReleased: repeat.stop()
        }
    }

    ArrowButton {
        x: 0
        y: bar.vertical && Theme.square ? bar.height - 2 * bar.buttonSize : 0
        glyph: bar.vertical ? "▲" : "◀"
        onStepped: bar.scrollBy(-bar.stepSize)
    }
    ArrowButton {
        x: bar.vertical ? 0 : Theme.square ? bar.buttonSize : bar.width - bar.buttonSize
        y: bar.vertical ? bar.height - bar.buttonSize : 0
        glyph: bar.vertical ? "▼" : "▶"
        onStepped: bar.scrollBy(bar.stepSize)
    }

    // shared auto-repeat: initial delay, then fast steps
    Timer {
        id: repeat
        property real amount: 0
        property var keepGoing: null
        property var button: null
        interval: 350
        repeat: true
        function start(amt, check, btn) {
            amount = amt;
            keepGoing = check;
            button = btn || null;
            interval = 350;
            restart();
        }
        onTriggered: {
            interval = 50;
            if (button) {
                button.stepped();
            } else if (!keepGoing || keepGoing()) {
                bar.scrollBy(amount);
            } else {
                stop();
            }
        }
    }
}
