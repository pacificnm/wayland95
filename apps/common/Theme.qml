pragma Singleton
import QtQuick

// Shared Win95 palette and metrics for the bundled apps. The colors come
// from Control Panel > Display > Appearance (Wayland95Settings): the color
// scheme's, or the skin's own. Shapes and fonts are the skin's
// (skins/README.md). Every app follows a change live.
QtObject {
    readonly property var c: Wayland95Settings.colors
    readonly property var skin: Wayland95Settings.skinStyle

    readonly property color face: c.face                // 3D objects: buttons, dialogs
    readonly property color light: c.light              // inner highlight
    readonly property color highlight: c.highlight      // outer highlight
    readonly property color shadow: c.shadow            // inner shadow
    readonly property color dark: c.dark                // outer shadow / frame

    readonly property color window: c.window            // list / field background
    readonly property color text: c.windowText
    readonly property color disabledText: c.disabledText || c.shadow
    readonly property color selection: c.selection
    readonly property color selectionText: c.selectionText
    readonly property color menu: c.menu
    readonly property color menuText: c.menuText
    // text and marks that Windows 95 draws in black whatever the scheme
    readonly property color ink: c.ink || "#000000"
    // colors that mean something, chosen for Windows 95's light windows (red
    // for an error, green for a gain): as they are, unless the skin brings
    // ink of its own (never with Windows 95 and its color schemes). Then
    // onWindow() is that hue, light or dark enough to read on the skin's
    // window, and tint() that hue as a background for the skin's ink.
    readonly property bool adapts: !!c.ink
    function luminance(color) {
        const part = v => v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4);
        return 0.2126 * part(color.r) + 0.7152 * part(color.g) + 0.0722 * part(color.b);
    }
    function contrast(a, b) {
        const x = luminance(a), y = luminance(b);
        return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05);
    }
    function onWindow(color) {
        if (!adapts)
            return color;
        const meant = Qt.color(color), step = luminance(face) < 0.2 ? 0.04 : -0.04;
        const hue = Math.max(0, meant.hslHue), saturation = Math.min(0.8, meant.hslSaturation);
        let l = meant.hslLightness, out = meant;
        // (the lighter of the two it may stand on: face and window)
        while (Math.min(contrast(out, face), contrast(out, window)) < 5.5 && l > 0 && l < 1) {
            l = Math.max(0, Math.min(1, l + step));
            out = Qt.hsla(hue, saturation, l, 1);
        }
        return out;
    }
    function tint(color) {
        if (!adapts || luminance(face) > 0.2)
            return color;
        const meant = Qt.color(color);
        if (meant.hslSaturation < 0.1)
            return meant.hslLightness > 0.97 ? window : light;
        return Qt.hsla(meant.hslHue, Math.min(0.45, meant.hslSaturation), 0.15, 1);
    }

    // the skin's own icon (skins/README.md) of the first of these names it
    // has, for that size; "" for none: draw Windows 95's
    function icon(names, size) {
        return skin.id === "windows95" ? "" : Wayland95Settings.skinIcon(names, size);
    }

    // the skin's own drawing of a mark, in that color; "" for none. A mark's
    // name, for the character Windows 95's look writes (Mark95, Button95)
    function mark(name, color) {
        return name === "" || skin.id === "windows95" ? "" : Wayland95Settings.skinMark(name, color);
    }
    readonly property var markNames: ({
        "✔": "check", "✓": "check", "✕": "close", "×": "close", "✗": "close", "✖": "close",
        "▲": "up", "▴": "up", "↑": "up", "▼": "down", "▾": "down", "↓": "down",
        "◀": "left", "◄": "left", "◂": "left", "←": "left", "▶": "right", "►": "right", "▸": "right", "→": "right",
        "□": "maximize", "❖": "restore", "–": "minimize", "‒": "minimize", "_": "minimize", "✘": "close", "❚❚": "pause", "■": "stop",
    })
    function markName(text) {
        const name = markNames[text];
        return name ? "mark-" + name : "";
    }
    // what to show for another program's icon: as it is, or in the skin's color
    function programIcon(url) {
        return skin.id === "windows95" || !url ? url : Wayland95Settings.programIcon(url);
    }

    readonly property color titleActiveStart: c.activeTitle
    readonly property color titleActiveEnd: c.activeTitle2
    readonly property color titleActiveText: c.activeTitleText
    readonly property color titleInactiveStart: c.inactiveTitle
    readonly property color titleInactiveEnd: c.inactiveTitle2
    readonly property color titleInactiveText: c.inactiveTitleText

    // ---- a flat skin: thin lines and rounded corners for the 3D edges
    readonly property bool flat: skin.flat
    readonly property color border: c.border || c.shadow
    readonly property color buttonFace: c.buttonFace || c.face
    readonly property color buttonBorder: c.buttonBorder || c.shadow
    readonly property color buttonDown: c.buttonDown || c.light
    readonly property color accent: c.accent || c.selection         // lines and marks
    readonly property color accentText: c.accentText || c.windowText
    readonly property color accentFill: c.accentFill || c.light     // behind what's active
    readonly property color accentBorder: c.accentBorder || c.selection
    readonly property color selectionBorder: c.selectionBorder || c.selection
    readonly property color warning: c.warning || "#e0c000"
    readonly property color warningText: c.warningText || c.windowText
    readonly property color alert: c.alert || "#ff0000"
    readonly property color taskbar: c.taskbar || c.face

    // ---- a square skin (Style=square): Windows 95's 3D edges, with NeXTSTEP's
    // shapes: menus of raised rows, a scroll bar's arrows side by side, a mark
    // on the default button. (Its `shadow` has to be read as text; the edges'
    // own is edgeShadow.)
    readonly property bool square: skin.square === true
    readonly property color edgeShadow: c.edgeShadow || c.shadow

    // ---- a flat skin whose controls are shaded from top to bottom: it has a
    // buttonTop (then all of these). Rectangle.gradient takes a null one.
    readonly property bool shaded: flat && !!c.buttonTop
    component Shade: Gradient {
        property color top
        property color middle
        property color bottom
        GradientStop { position: 0; color: top }
        GradientStop { position: 0.65; color: middle }
        GradientStop { position: 1; color: bottom }
    }
    readonly property Gradient buttonShade: shaded ? _button : null
    readonly property Gradient accentShade: shaded ? _accent : null   // the default button, what's chosen
    readonly property Gradient downShade: shaded ? _down : null       // held down
    readonly property Gradient markShade: shaded ? _mark : null       // an empty check box
    readonly property Gradient taskbarShade: shaded ? _taskbar : null
    readonly property Gradient taskShade: shaded ? _task : null       // the active window's task button
    readonly property color accentTop: c.accentTop || accentFill
    readonly property color accentBottom: c.accentBottom || accentFill
    readonly property Shade _button: Shade { top: c.buttonTop || face; middle: buttonFace; bottom: c.buttonBottom || buttonFace }
    readonly property Shade _accent: Shade { top: accentTop; middle: accentFill; bottom: accentBottom }
    readonly property Shade _down: Shade { top: Qt.darker(accentFill, 1.35); middle: Qt.darker(accentFill, 1.12); bottom: accentFill }
    readonly property Shade _mark: Shade { top: c.buttonTop || face; middle: buttonDown; bottom: buttonFace }
    readonly property Shade _taskbar: Shade { top: c.taskbarTop || taskbar; middle: taskbar; bottom: c.taskbarBottom || taskbar }
    readonly property Shade _task: Shade { top: c.taskTop || accentTop; middle: c.taskFace || accentFill; bottom: c.taskBottom || accentBottom }
    // the title bar's buttons in dialogs, as the window frames'
    readonly property bool coloredButtons: shaded && !!c.captionClose
    readonly property color captionClose: c.captionClose || c.face
    readonly property bool titleCentered: skin.titleCentered
    // a progress bar's, and a chosen menu entry's
    readonly property bool solidProgress: shaded || square // one bar, not blocks
    readonly property color progress: c.progress || (flat ? accent : selection)
    readonly property color menuSelection: c.menuSelection || c.selection

    // tooltips and captions
    readonly property color tip: c.tip || (flat ? c.menu : "#ffffe1")
    readonly property color tipBorder: flat && !c.tip ? border : "#000000"
    readonly property color panel: c.panel || c.menu                // the Start menu, tray pop-ups

    readonly property int buttonRadius: skin.buttonRadius
    readonly property int fieldRadius: skin.fieldRadius
    readonly property int wellRadius: skin.wellRadius
    readonly property int menuRadius: skin.menuRadius
    readonly property int panelRadius: skin.panelRadius
    readonly property int selectionRadius: skin.selectionRadius
    readonly property int frameRadius: skin.frameRadius
    readonly property int taskbarRadius: skin.taskbarRadius
    // the title bar of a dialog drawn inside a window, and how much taller
    // than Windows 95's (18) that makes it
    readonly property int dialogTitleHeight: flat ? 24 : square ? 22 : 18
    readonly property int dialogExtraHeight: dialogTitleHeight - 18

    // generic stand-ins for MS Sans Serif / Fixedsys
    readonly property string fontFamily: skin.fontFamily
    readonly property string headingFamily: skin.headingFamily // the Start menu's heading
    readonly property string clockFamily: skin.clockFamily     // the taskbar's clock
    readonly property int fontSize: 11
    readonly property string monoFamily: "DejaVu Sans Mono"
}
