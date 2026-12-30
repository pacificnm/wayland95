import QtQuick

// A spin box's two small arrow buttons, up over down: stepped(1) or
// stepped(-1) for each press, again and again while one's held.
Column {
    id: arrows

    signal stepped(int by)

    width: 16
    height: 21

    Repeater {
        model: [1, -1]
        Item {
            required property int modelData
            width: arrows.width
            height: arrows.height / 2
            Bevel {
                anchors.fill: parent
                style: arrowMouse.pressed ? "pressed" : "raised"
            }
            SkinIcon {
                id: arrowArt
                anchors.centerIn: parent
                width: 9; height: 9
                source: Theme.mark(parent.modelData > 0 ? "mark-up" : "mark-down", Theme.ink)
            }
            Canvas {
                visible: !arrowArt.visible
                anchors.centerIn: parent
                width: 7
                height: 4
                property bool up: parent.modelData > 0
                property color ink: Theme.ink
                onInkChanged: requestPaint()
                onPaint: {
                    var ctx = getContext("2d");
                    ctx.reset();
                    ctx.fillStyle = ink;
                    ctx.beginPath();
                    if (up) { ctx.moveTo(0, 4); ctx.lineTo(7, 4); ctx.lineTo(3.5, 0.5); }
                    else { ctx.moveTo(0, 0); ctx.lineTo(7, 0); ctx.lineTo(3.5, 3.5); }
                    ctx.closePath();
                    ctx.fill();
                }
            }
            MouseArea {
                id: arrowMouse
                anchors.fill: parent
                onPressed: {
                    arrows.stepped(parent.modelData);
                    repeat.start();
                }
                onReleased: repeat.stop()
                onCanceled: repeat.stop()
                Timer {
                    id: repeat
                    interval: 400
                    repeat: true
                    onTriggered: { interval = 80; arrows.stepped(parent.parent.modelData); }
                    onRunningChanged: if (!running) interval = 400
                }
            }
        }
    }
}
