import QtQuick

// The Win95 two-pixel 3D edge (as in the desktop's own Bevel).
//   style: "raised", "sunken", "pressed", "thinSunken", "thinRaised"
Item {
    id: bevel

    property string style: "raised"
    property color face: W95.face
    property bool filled: true
    property bool panel: false      // a dialog, not a button

    readonly property bool thin: style === "thinSunken" || style === "thinRaised"
    // [outer top-left, inner top-left, inner bottom-right, outer bottom-right]
    readonly property var edge: {
        switch (style) {
        case "sunken":     return [W95.shadow, W95.dark, W95.light, W95.highlight];
        case "pressed":    return [W95.dark, W95.shadow, W95.face, W95.highlight];
        case "thinSunken": return [W95.shadow, W95.shadow, W95.highlight, W95.highlight];
        case "thinRaised": return [W95.highlight, W95.highlight, W95.shadow, W95.shadow];
        default:           return [W95.highlight, W95.light, W95.shadow, W95.dark];
        }
    }
    readonly property int edgeWidth: thin ? 1 : 2

    Item {
        anchors.fill: parent
        visible: !W95.flat
        Rectangle {
            visible: bevel.filled
            x: bevel.edgeWidth; y: bevel.edgeWidth
            width: parent.width - 2 * bevel.edgeWidth
            height: parent.height - 2 * bevel.edgeWidth
            color: bevel.face
        }
        Rectangle { x: 0; y: 0; width: parent.width; height: 1; color: bevel.edge[0] }
        Rectangle { x: 0; y: 0; width: 1; height: parent.height; color: bevel.edge[0] }
        Rectangle { visible: !bevel.thin; x: 1; y: 1; width: parent.width - 2; height: 1; color: bevel.edge[1] }
        Rectangle { visible: !bevel.thin; x: 1; y: 1; width: 1; height: parent.height - 2; color: bevel.edge[1] }
        Rectangle { visible: !bevel.thin; x: 1; y: parent.height - 2; width: parent.width - 2; height: 1; color: bevel.edge[2] }
        Rectangle { visible: !bevel.thin; x: parent.width - 2; y: 1; width: 1; height: parent.height - 2; color: bevel.edge[2] }
        Rectangle { x: 0; y: parent.height - 1; width: parent.width; height: 1; color: bevel.edge[3] }
        Rectangle { x: parent.width - 1; y: 0; width: 1; height: parent.height; color: bevel.edge[3] }
    }

    // Home Panel: one rounded box with a thin line round it
    property bool active: false     // in the accent color
    property real radius: style === "sunken" ? 6 : 7
    Rectangle {
        visible: W95.flat
        anchors.fill: parent
        radius: Math.min(bevel.radius, height / 2)
        color: !bevel.filled ? "transparent"
             : bevel.style === "sunken" ? W95.window
             : bevel.panel ? bevel.face
             : bevel.style !== "raised" || bevel.active ? W95.accentFill : W95.buttonFace
        border.color: bevel.active || (bevel.style !== "raised" && bevel.style !== "sunken") ? W95.accentLine
                    : bevel.panel || bevel.style === "sunken" ? W95.line : W95.buttonLine
    }
}
