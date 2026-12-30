import QtQuick

// A drop-down button's arrow.
Item {
    implicitWidth: label.implicitWidth
    implicitHeight: label.implicitHeight
    Text {
        id: label
        visible: !W95.flat
        text: "▼"
        font.pixelSize: 7
        color: W95.text
    }
    Repeater {
        model: W95.flat ? 2 : 0
        Rectangle {
            required property int index
            anchors.centerIn: parent
            anchors.horizontalCenterOffset: index ? 2 : -2
            width: 6.4
            height: 1.3
            radius: 0.65
            rotation: index ? -45 : 45
            antialiasing: true
            color: W95.accentText
        }
    }
}
