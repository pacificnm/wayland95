import QtQuick

// The Win95 two-pixel 3D edge, drawn with plain rectangles (cheap enough to
// use on every button and header). With a flat skin (Theme.flat) it is one
// rounded rectangle with a thin line round it instead.
//
//   style: "raised"     buttons, toolbars, windows
//          "sunken"     text fields, list/icon wells
//          "pressed"    a button being held down
//          "thinSunken" one-pixel status-bar panes
//          "thinRaised" one-pixel separators / menu-bar hover
Item {
    id: bevel

    property string style: "raised"
    property color face: Theme.face
    property bool filled: true
    // for flat skins, where a button, a menu and a dialog don't look the
    // same: "button", "field", "well", "pane", "bar", "panel", "menu",
    // "window",
    // "popup" (the Start menu), "taskbar", "task" (a task button), "check" (a check box) or "tray". Unset, it's worked out from the style and size.
    property string role: ""
    // for flat skins: in the accent color (the default button, a pushed-in
    // task button, the field with the keyboard)
    property bool active: false

    readonly property bool thin: style === "thinSunken" || style === "thinRaised"
    // [outer top-left, inner top-left, inner bottom-right, outer bottom-right]
    readonly property var edge: {
        if (on)
            return [Theme.highlight, Theme.light, Theme.edgeShadow, Theme.dark];
        if (Theme.square && style === "sunken" && kind === "field")
            return [Theme.edgeShadow, Theme.edgeShadow, Theme.light, Theme.highlight];
        switch (style) {
        case "sunken":     return [Theme.edgeShadow, Theme.dark, Theme.light, Theme.highlight];
        case "pressed":    return [Theme.dark, Theme.edgeShadow, Theme.face, Theme.highlight];
        case "thinSunken": return [Theme.edgeShadow, Theme.edgeShadow, Theme.highlight, Theme.highlight];
        case "thinRaised": return [Theme.highlight, Theme.highlight, Theme.edgeShadow, Theme.edgeShadow];
        default:           return [Theme.highlight, Theme.light, Theme.edgeShadow, Theme.dark];
        }
    }
    readonly property int edgeWidth: thin ? 1 : 2
    // a square skin's button that is on (the active window's, Start while its
    // menu is open) is white, not sunken; one held down is white too
    readonly property bool on: Theme.square && style === "sunken" && role === "button"

    Item {
        anchors.fill: parent
        visible: !Theme.flat

        Rectangle {
            visible: bevel.filled
            x: bevel.edgeWidth; y: bevel.edgeWidth
            width: parent.width - 2 * bevel.edgeWidth
            height: parent.height - 2 * bevel.edgeWidth
            color: bevel.on || Theme.square && bevel.style === "pressed" && !bevel.ownFace ? Theme.highlight : bevel.face
        }

        // a square skin's dialog, pop-up and Start menu: a black line all round,
        // as its windows have
        Rectangle {
            visible: Theme.square && (bevel.role === "window" || bevel.role === "menu" || bevel.role === "popup")
            z: 1
            anchors.fill: parent
            color: "transparent"
            border.color: Theme.dark
        }

        // outer top + left
        Rectangle { x: 0; y: 0; width: parent.width; height: 1; color: bevel.edge[0] }
        Rectangle { x: 0; y: 0; width: 1; height: parent.height; color: bevel.edge[0] }
        // inner top + left
        Rectangle { visible: !bevel.thin; x: 1; y: 1; width: parent.width - 2; height: 1; color: bevel.edge[1] }
        Rectangle { visible: !bevel.thin; x: 1; y: 1; width: 1; height: parent.height - 2; color: bevel.edge[1] }
        // inner bottom + right
        Rectangle { visible: !bevel.thin; x: 1; y: parent.height - 2; width: parent.width - 2; height: 1; color: bevel.edge[2] }
        Rectangle { visible: !bevel.thin; x: parent.width - 2; y: 1; width: 1; height: parent.height - 2; color: bevel.edge[2] }
        // outer bottom + right
        Rectangle { x: 0; y: parent.height - 1; width: parent.width; height: 1; color: bevel.edge[3] }
        Rectangle { x: parent.width - 1; y: 0; width: 1; height: parent.height; color: bevel.edge[3] }
    }

    // ------------------------------------------------------- flat skins
    readonly property bool line: height <= 3 || width <= 3 // a separator
    readonly property string kind: {
        if (role)
            return role;
        if (style === "sunken")
            return height <= 30 ? "field" : "well";
        if (thin)
            return "pane";
        if (style === "pressed")
            return "button";
        // (as wide as a window: a toolbar or a header, not a button)
        return height > 32 ? "panel" : width > 320 ? "bar" : "button";
    }
    readonly property bool ownFace: !Qt.colorEqual(face, Theme.face)

    Rectangle {
        visible: Theme.flat && !bevel.line
        anchors.fill: parent
        radius: {
            var r = 0;
            switch (bevel.kind) {
            case "task":
            case "button":
                // (a small one, like a minefield's cell, would be a circle)
                r = Math.min(width, height) < 20 ? Math.min(Theme.buttonRadius, Math.min(width, height) / 4) : Theme.buttonRadius;
                break;
            case "field":   r = Theme.fieldRadius; break;
            case "check":
            case "well":
            case "pane":
            case "panel":   r = Theme.wellRadius; break;
            case "menu":    r = Theme.menuRadius; break;
            case "window":  r = Theme.frameRadius; break;
            case "popup":   r = Theme.panelRadius; break;
            case "tray":
            case "taskbar": r = Theme.taskbarRadius; break;
            }
            return Math.min(r, Math.floor(Math.min(width, height) / 2));
        }
        gradient: {
            if (!Theme.shaded || !bevel.filled && !(bevel.kind === "button" && bevel.active))
                return null;
            switch (bevel.kind) {
            case "taskbar": return Theme.taskbarShade;
            case "task":    return Theme.taskShade;
            case "check":   return bevel.active ? Theme.accentShade : Theme.markShade;
            case "button":
                if (bevel.style !== "raised")
                    return Theme.downShade;
                return bevel.active ? Theme.accentShade : bevel.ownFace ? null : Theme.buttonShade;
            }
            return null;
        }
        color: {
            if (bevel.kind === "tray" || !bevel.filled && !(bevel.kind === "button" && bevel.active))
                return "transparent";
            switch (bevel.kind) {
            case "task":
            case "button":
                if (bevel.style !== "raised" || bevel.active)
                    return bevel.style !== "raised" && bevel.active ? Theme.buttonDown : Theme.accentFill;
                return bevel.ownFace ? bevel.face : Theme.buttonFace;
            case "field":
            case "well":    return bevel.ownFace ? bevel.face : Theme.window;
            case "popup":   return Theme.panel;
            case "taskbar": return Theme.taskbar;
            }
            return bevel.face;
        }
        border.width: bevel.kind === "bar" || bevel.kind === "tray" ? 0 : 1
        border.color: {
            if (bevel.active)
                return Theme.accentBorder;
            if (bevel.kind === "button" || bevel.kind === "task" || bevel.kind === "check" && Theme.shaded)
                return bevel.style === "raised" ? Theme.buttonBorder : Theme.accentBorder;
            return Theme.border;
        }
    }
    Rectangle {
        visible: Theme.flat && bevel.line
        width: parent.width > parent.height ? parent.width : 1
        height: parent.width > parent.height ? 1 : parent.height
        color: Theme.border
    }
}
