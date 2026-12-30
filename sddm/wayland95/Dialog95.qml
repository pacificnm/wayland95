import QtQuick

// A raised Win95 dialog box with a title bar (no close button: there's
// nothing to close it to). Size it, and put its content inside; the
// content area starts under the title bar.
Item {
    id: dialog

    property string title: ""
    default property alias content: body.data
    readonly property alias body: body

    Bevel { anchors.fill: parent; style: "raised"; panel: true; radius: 12 }

    Rectangle {
        id: titleBar
        x: W95.flat ? 1 : 3
        y: W95.flat ? 1 : 3
        width: parent.width - 2 * x
        height: W95.flat ? 26 : 18
        radius: W95.flat ? 11 : 0
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: W95.titleStart }
            GradientStop { position: 1; color: W95.titleEnd }
        }
        // Home Panel: only the title's top corners are round (Rectangle has no
        // radius for each corner before Qt 6.7)
        Rectangle {
            visible: W95.flat
            y: titleBar.height - 11
            width: titleBar.width
            height: 11
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: W95.titleStart }
                GradientStop { position: 1; color: W95.titleEnd }
            }
        }
        Text {
            x: W95.flat ? 24 : 4
            anchors.verticalCenter: parent.verticalCenter
            text: dialog.title
            color: W95.titleText
            font.family: W95.fontFamily
            font.pixelSize: W95.fontSize
            font.bold: true
        }
        // Home Panel's active window has a dot
        Rectangle {
            visible: W95.flat
            x: 11
            anchors.verticalCenter: parent.verticalCenter
            width: 6; height: 6; radius: 3
            color: W95.accent
        }
    }

    Item {
        id: body
        x: W95.flat ? 1 : 3
        y: titleBar.y + titleBar.height
        width: dialog.width - 2 * x
        height: dialog.height - y - 3
    }
}
