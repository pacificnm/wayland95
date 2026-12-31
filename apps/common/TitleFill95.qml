import QtQuick

// What's behind the title of a dialog or notification drawn inside a
// window: Win95's gradient, or with a flat skin a strip that follows the
// dialog's rounded top corners, with the frame's dot.
Item {
    id: fill

    property color start: Theme.titleActiveStart
    property color end: Theme.titleActiveEnd
    // where the title text goes
    readonly property int textX: !Theme.flat ? (Theme.square ? 8 : 4) : Theme.titleCentered ? 10 : 24
    // (for a text that wide: a skin can have it in the middle)
    function textAt(textWidth) { return Theme.titleCentered ? Math.max(textX, Math.round((width - textWidth) / 2)) : textX; }

    Rectangle {
        anchors.fill: parent
        visible: !Theme.flat
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: fill.start }
            GradientStop { position: 1; color: fill.end }
        }
    }
    // a square skin's: raised, with a black line under it
    Item {
        anchors.fill: parent
        visible: Theme.square
        Rectangle { width: parent.width - 1; height: 1; color: Theme.light }
        Rectangle { width: 1; height: parent.height - 1; color: Theme.light }
        Rectangle { y: parent.height - 2; width: parent.width; height: 1; color: Theme.edgeShadow }
        Rectangle { x: parent.width - 1; width: 1; height: parent.height - 1; color: Theme.edgeShadow }
        Rectangle { y: parent.height - 1; width: parent.width; height: 1; color: Theme.dark }
    }
    // (only the top is seen: its bottom corners are cut off)
    Item {
        anchors.fill: parent
        visible: Theme.flat
        clip: true
        Rectangle {
            width: parent.width
            height: parent.height + radius
            radius: Math.max(0, Theme.frameRadius - 1)
            gradient: Gradient {
                GradientStop { position: 0; color: fill.start }
                GradientStop { position: 1; color: fill.end }
            }
        }
        Rectangle { y: parent.height - 1; width: parent.width; height: 1; color: Theme.border }
        Rectangle {
            visible: !Theme.titleCentered
            x: 11
            anchors.verticalCenter: parent.verticalCenter
            width: 6
            height: 6
            radius: 3
            color: Theme.accent
        }
    }
}
