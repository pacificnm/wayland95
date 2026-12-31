import QtQuick

// Text that turns into the Win95 "etched" gray-with-white-shadow look when
// disabled.
Item {
    id: root

    property string text: ""
    property bool enabled: true
    property color color: Theme.text
    property bool bold: false
    property int pixelSize: Theme.fontSize

    // a lone mark ("✕" on a small button): the skin's drawing, if it has one
    readonly property string art: Theme.mark(Theme.markName(text), enabled ? color : Theme.disabledText)

    implicitWidth: label.implicitWidth
    implicitHeight: label.implicitHeight

    Text {
        visible: !root.enabled && !Theme.flat && !Theme.square && root.art === ""
        x: 1; y: 1
        text: root.text
        color: Theme.highlight
        font: label.font
    }
    Text {
        id: label
        visible: root.art === ""
        text: root.text
        color: root.enabled ? root.color : Theme.disabledText
        font.family: Theme.fontFamily
        font.pixelSize: root.pixelSize
        font.bold: root.bold
    }
    SkinIcon {
        anchors.centerIn: parent
        width: Math.max(10, root.pixelSize)
        height: width
        source: root.art
    }
}
