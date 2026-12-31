import QtQuick

// A Win95 option button: sunken white circle with a black dot when
// checked. Doesn't manage its group - the owner sets `checked`. `text`
// may use <u>..</u> to underline the access key.
FocusScope {
    id: radio

    property string text: ""
    property bool checked: false
    signal clicked()

    implicitWidth: 18 + label.implicitWidth + 4
    implicitHeight: 18
    activeFocusOnTab: true

    Pixels95 {
        visible: Theme.square
        anchors.verticalCenter: parent.verticalCenter
        readonly property var on: [
            "     ddddd     ",
            "   dd#####dd   ",
            "  d##.....d.d  ",
            " d#d..WWWW...W ",
            " d#.WWWWWWWW.W ",
            "d#..WWWWWWWW..W",
            "d#.WWWWWWWWWW.W",
            "d#.WWWWWWWWWW.W",
            "d#.WWWWWWWWWW.W",
            "d#.WWWWWWWWWW.W",
            " dd.WWWWWWWW.W ",
            " d..WWWWWWWW.W ",
            "  d...WWWW..W  ",
            "    W.....WW   ",
            "     WWWWW     ",
        ]
        readonly property var off: [
            "     ddddd     ",
            "   dd#####dd   ",
            "  d##.....d.d  ",
            " d#d.........W ",
            " d#..........W ",
            "d#............W",
            "d#..........W.W",
            "d#..........W.W",
            "d#..........W.W",
            "d#..........W.W",
            " dd..........W ",
            " d...........W ",
            "  d.........W  ",
            "    W.....WW   ",
            "     WWWWW     ",
        ]
        rows: radio.checked ? on : off
    }
    Canvas {
        id: circle
        visible: !Theme.square
        width: 12
        height: 12
        anchors.verticalCenter: parent.verticalCenter
        onPaint: {
            var ctx = getContext("2d");
            ctx.reset();
            ctx.lineWidth = 1;
            if (Theme.flat) {
                ctx.fillStyle = radio.checked ? Theme.accentFill : Theme.window;
                if (Theme.shaded) {
                    var shade = ctx.createLinearGradient(0, 0, 0, 12);
                    shade.addColorStop(0, radio.checked ? Theme.accentTop : Theme.c.buttonTop);
                    shade.addColorStop(0.7, radio.checked ? Theme.accentFill : Theme.buttonDown);
                    shade.addColorStop(1, radio.checked ? Theme.accentBottom : Theme.buttonFace);
                    ctx.fillStyle = shade;
                }
                ctx.strokeStyle = radio.checked ? Theme.accentBorder : Theme.buttonBorder;
                ctx.beginPath(); ctx.arc(6, 6, 5.5, 0, Math.PI * 2); ctx.fill(); ctx.stroke();
                if (radio.checked) {
                    ctx.fillStyle = Theme.shaded ? Theme.accentText : Theme.accent;
                    ctx.beginPath(); ctx.arc(6, 6, 2.5, 0, Math.PI * 2); ctx.fill();
                }
                return;
            }
            // sunken edge: dark top-left, light bottom-right
            ctx.strokeStyle = Theme.shadow;
            ctx.beginPath(); ctx.arc(6, 6, 5.5, Math.PI * 0.75, Math.PI * 1.75); ctx.stroke();
            ctx.strokeStyle = Theme.highlight;
            ctx.beginPath(); ctx.arc(6, 6, 5.5, Math.PI * 1.75, Math.PI * 0.75); ctx.stroke();
            ctx.strokeStyle = Theme.dark;
            ctx.beginPath(); ctx.arc(6, 6, 4.5, Math.PI * 0.75, Math.PI * 1.75); ctx.stroke();
            ctx.strokeStyle = Theme.light;
            ctx.beginPath(); ctx.arc(6, 6, 4.5, Math.PI * 1.75, Math.PI * 0.75); ctx.stroke();
            ctx.fillStyle = Theme.window;
            ctx.beginPath(); ctx.arc(6, 6, 4, 0, Math.PI * 2); ctx.fill();
            if (radio.checked) {
                ctx.fillStyle = Theme.text;
                ctx.beginPath(); ctx.arc(6, 6, 2, 0, Math.PI * 2); ctx.fill();
            }
        }
    }
    onCheckedChanged: circle.requestPaint()
    // repaint when the color scheme changes
    property var schemeColors: Theme.c
    onSchemeColorsChanged: circle.requestPaint()

    Text {
        id: label
        x: 18
        anchors.verticalCenter: parent.verticalCenter
        text: radio.text
        textFormat: Text.StyledText // allows <u>x</u> access keys
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
    }

    Loader {
        active: radio.activeFocus
        x: label.x - 2
        y: label.y - 1
        width: label.implicitWidth + 4
        height: label.implicitHeight + 2
        sourceComponent: FocusRect95 {}
    }

    MouseArea {
        anchors.fill: parent
        onClicked: {
            radio.forceActiveFocus();
            radio.clicked();
        }
    }
}
