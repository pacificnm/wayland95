pragma Singleton
import QtQuick

// The login screen's colors and font. It runs before anyone logs in, so it
// can't follow a user's color scheme or skin (or load the desktop's own QML):
// these are copies, of the Wayland 95 Standard scheme and of the Home Panel
// skin (skins/home-panel/skin.ini). Main.qml sets `flat` for the second,
// once everything that look needs has loaded.
QtObject {
    property bool flat: false
    readonly property color face: flat ? "#12151c" : "#c0c0c0"
    readonly property color light: flat ? "#232730" : "#dfdfdf"
    readonly property color highlight: flat ? "#20242c" : "#ffffff"
    readonly property color shadow: flat ? "#7b8490" : "#808080"
    readonly property color dark: flat ? "#3a404b" : "#000000"

    readonly property color window: flat ? "#0a0d13" : "#ffffff"
    readonly property color text: flat ? "#eaf6ff" : "#000000"
    readonly property color disabledText: flat ? "#6d7580" : "#808080"
    readonly property color selection: flat ? "#162c33" : "#000080"
    readonly property color selectionText: flat ? "#a8f4fc" : "#ffffff"
    readonly property color error: flat ? "#ff8a5c" : "#c00000"

    readonly property color titleStart: flat ? "#173640" : "#000080"
    readonly property color titleEnd: flat ? "#16222b" : "#1084d0"
    readonly property color titleText: flat ? "#a8f4fc" : "#ffffff"

    // Home Panel only
    readonly property color line: "#24ffffff"
    readonly property color buttonFace: "#14ffffff"
    readonly property color buttonLine: "#29ffffff"
    readonly property color accent: "#5ee7f7"
    readonly property color accentText: "#a8f4fc"
    readonly property color accentFill: "#295ee7f7"
    readonly property color accentLine: "#8c5ee7f7"

    property string flatFamily: ""
    readonly property string fontFamily: flat ? flatFamily : "Liberation Sans"
    readonly property int fontSize: 11
}
