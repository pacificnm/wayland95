import QtQuick
import Win95Ui

// A title bar for the Appearance preview, in the colors being edited.
Rectangle {
    id: title
    property bool active: true
    property string text: ""
    property var colors: Wayland95Settings.colors

    x: 3
    y: 3
    width: parent.width - 6
    height: 16
    property bool flat: false
    // a square skin's: the title in the middle, a button at each end
    property bool square: false
    // a skin whose title bars shade downwards, with buttons in colors of their own
    readonly property bool shaded: flat && !!colors.captionClose
    readonly property var buttonColors: [colors.captionMinimize, colors.captionMaximize, colors.captionClose]
    radius: flat && !shaded ? 5 : 0
    gradient: Gradient {
        orientation: title.shaded ? Gradient.Vertical : Gradient.Horizontal
        GradientStop { position: 0; color: title.active ? title.colors.activeTitle : title.colors.inactiveTitle }
        GradientStop { position: 1; color: title.active ? title.colors.activeTitle2 : title.colors.inactiveTitle2 }
    }

    Text {
        x: title.square ? Math.round((title.width - width) / 2) : title.shaded ? Math.max(3, Math.min(Math.round((title.width - width) / 2), title.width - 54 - width)) : 3
        anchors.verticalCenter: parent.verticalCenter
        text: title.text
        color: title.active ? title.colors.activeTitleText : title.colors.inactiveTitleText
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
        font.bold: true
    }
    Repeater {
        model: title.square ? 3 : 0
        PreviewBevel {
            required property int index
            x: index === 2 ? title.width - 14 : 2 + 14 * index
            y: 2
            width: 12
            height: 12
            face: title.colors.face
            Text {
                visible: parent.index === 2
                anchors.centerIn: parent
                text: "✕"
                color: title.colors.windowText
                font.pixelSize: 8
            }
            Rectangle {
                visible: parent.index < 2
                x: 3; y: 3
                width: 6; height: 6
                color: parent.index ? title.colors.windowText : "transparent"
                border.color: title.colors.windowText
            }
        }
    }
    Row {
        visible: !title.square
        anchors.right: parent.right
        anchors.rightMargin: 2
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Repeater {
            model: ["‒", "□", "✕"]
            PreviewBevel {
                required property string modelData
                required property int index
                readonly property bool colored: title.shaded && title.active
                corner: title.shaded ? 3 : 8
                width: 14
                height: 12
                face: colored ? title.buttonColors[index] : title.colors.face
                flat: title.flat
                Mark95 {
                    name: title.flat ? Theme.markName(text) : ""
                    size: 8
                    anchors.centerIn: parent
                    text: parent.modelData
                    font.pixelSize: 8
                    color: parent.colored ? "#ffffff" : title.colors.windowText
                }
            }
        }
    }
}
