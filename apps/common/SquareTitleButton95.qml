import QtQuick

// A title bar's button in a square skin, as the window frames draw it
// (compositor/decoration.c): for title bars drawn inside a window.
Item {
    property string kind: "close" // or "minimize", "maximize"
    property bool down: false

    width: 15
    height: 15

    Rectangle { anchors.fill: parent; color: Theme.dark }
    Rectangle { width: 14; height: 14; color: parent.down ? Theme.highlight : Theme.edgeShadow }
    Rectangle { width: 13; height: 13; color: parent.down ? Theme.edgeShadow : Theme.highlight }
    Rectangle { x: 1; y: 1; width: 12; height: 12; color: parent.down ? Theme.highlight : Theme.face }

    readonly property var drawings: ({
        "close": [
            "#d      d#",
            "d#d    d#d",
            " d#d  d#d ",
            "  d#dd#d  ",
            "   d##d   ",
            "   d##d   ",
            "  d#dd#d  ",
            " d#d  d#d ",
            "d#d    d#d",
            "#d      d#",
        ],
        "minimize": [
            "##########",
            "##########",
            "##########",
            "#        #",
            "#        #",
            "#        #",
            "#        #",
            "#        #",
            "#        #",
            "##########",
        ],
        "maximize": [
            "##########",
            "#dddddddd#",
            "#dddddddd#",
            "#dddddddd#",
            "#dddd#####",
            "#dddd#   #",
            "#dddd#   #",
            "#dddd#   #",
            "#dddd#   #",
            "##########",
        ],
    })
    Pixels95 { x: 2; y: 2; rows: parent.drawings[parent.kind] }
}
