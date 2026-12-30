import QtQuick

// A mark on a control: a check, an arrow, a close button's cross. Windows
// 95's are characters, written like any Text; a skin may have drawings of its
// own (icons/mark-*.svg), shown in the same color and place.
Item {
    id: mark

    property string text: ""
    property string name: Theme.markName(text)
    property color color: Theme.text
    property alias font: label.font
    property alias horizontalAlignment: label.horizontalAlignment
    property alias verticalAlignment: label.verticalAlignment
    // the skin's drawing: how big
    property int size: Math.max(10, font.pixelSize + 2)
    readonly property string art: Theme.mark(name, color)

    implicitWidth: label.implicitWidth
    implicitHeight: label.implicitHeight

    Text {
        id: label
        anchors.fill: parent
        visible: mark.art === ""
        text: mark.text
        color: mark.color
    }
    SkinIcon {
        anchors.centerIn: parent
        width: mark.size
        height: mark.size
        source: mark.art
    }
}
