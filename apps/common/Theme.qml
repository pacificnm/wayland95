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
    // tooltips and captions
    readonly property color tip: flat ? c.menu : "#ffffe1"
    readonly property color tipBorder: flat ? border : "#000000"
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
    readonly property int dialogTitleHeight: flat ? 24 : 18
    readonly property int dialogExtraHeight: dialogTitleHeight - 18

    // generic stand-ins for MS Sans Serif / Fixedsys
    readonly property string fontFamily: skin.fontFamily
    readonly property string headingFamily: skin.headingFamily // the Start menu's heading
    readonly property string clockFamily: skin.clockFamily     // the taskbar's clock
    readonly property int fontSize: 11
    readonly property string monoFamily: "DejaVu Sans Mono"
}
