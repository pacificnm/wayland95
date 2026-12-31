import QtQuick

// A Win95 progress bar: a sunken box filling with blocks. A value below 0
// means "busy, but how far along isn't known": a short run of blocks then
// sweeps across.
Item {
    id: bar

    property real value: 0          // 0-100, or -1
    property color barColor: Theme.progress
    readonly property int blockWidth: 8
    readonly property int gap: 2

    implicitWidth: 200
    implicitHeight: 18

    Bevel {
        anchors.fill: parent
        style: "thinSunken"
    }

    // a shaded or square skin's: one bar, not blocks
    Rectangle {
        readonly property real run: parent.width - 2
        visible: Theme.solidProgress && width > 0
        x: 1 + (bar.value < 0 ? run * Math.max(0, inside.sweep - 5) / (inside.slots + 5) : 0)
        y: 1
        width: bar.value < 0 ? run * 5 / (inside.slots + 5) : run * Math.min(bar.value, 100) / 100
        height: parent.height - 2
        color: bar.barColor
        gradient: Theme.shaded ? shade : null
        Gradient {
            id: shade
            GradientStop { position: 0; color: Qt.lighter(bar.barColor, 1.7) }
            GradientStop { position: 0.55; color: bar.barColor }
            GradientStop { position: 1; color: Qt.lighter(bar.barColor, 1.25) }
        }
    }

    Item {
        id: inside
        visible: !Theme.solidProgress
        x: 2
        y: 2
        width: parent.width - 4
        height: parent.height - 4
        clip: true

        readonly property int slots: Math.max(1, Math.floor((width + bar.gap) / (bar.blockWidth + bar.gap)))
        property int sweep: 0

        Repeater {
            model: inside.slots
            Rectangle {
                required property int index
                x: index * (bar.blockWidth + bar.gap)
                width: bar.blockWidth
                height: inside.height
                color: bar.barColor
                visible: bar.value >= 0
                         ? index < Math.round(inside.slots * Math.min(bar.value, 100) / 100)
                         : index > inside.sweep - 5 && index <= inside.sweep
            }
        }

        Timer {
            running: bar.value < 0 && bar.visible
            interval: 90
            repeat: true
            onTriggered: inside.sweep = (inside.sweep + 1) % (inside.slots + 5)
        }
    }
}
