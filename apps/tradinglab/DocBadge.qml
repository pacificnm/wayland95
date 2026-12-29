import QtQuick
import Win95Ui

// A small coloured tag (upstream .jr-badge): level, status, bias, rarity, "written by Claude".
// tone: green | blue | amber | red | grey | purple
Rectangle {
    id: badge
    property string text: ""
    property string tone: "grey"
    readonly property var tones: ({ green: [Theme.tint("#dff2df"), Theme.onWindow("#1e6b1e")], blue: [Theme.tint("#dde8fb"), Theme.onWindow("#1f4f9e")], amber: [Theme.tint("#fbf0d0"), Theme.onWindow("#80590a")],
                                    red: [Theme.tint("#fbdede"), Theme.onWindow("#a01e1e")], grey: [Theme.tint("#e8e8e8"), Theme.onWindow("#404040")], purple: [Theme.tint("#ece2fa"), Theme.onWindow("#5b2c9a")] })
    implicitWidth: t.implicitWidth + 10
    implicitHeight: 16
    color: (tones[tone] || tones.grey)[0]
    border.color: (tones[tone] || tones.grey)[1]
    Text {
        id: t
        anchors.centerIn: parent
        text: badge.text
        textFormat: Text.PlainText
        color: (badge.tones[badge.tone] || badge.tones.grey)[1]
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize - 1
    }
}
