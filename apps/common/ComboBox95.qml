import QtQuick

// A Win95 drop-down list (non-editable): sunken white box showing the
// current choice, with a ▼ button. The list opens in `popupMenu`, the
// window's Menu95.
FocusScope {
    id: combo

    property var model: []          // strings
    property int currentIndex: 0
    property Menu95 popupMenu
    signal activated(int index)

    implicitWidth: 160
    implicitHeight: 21
    activeFocusOnTab: true

    readonly property string currentText: currentIndex >= 0 && currentIndex < model.length ? model[currentIndex] : ""

    function choose(i) {
        if (i < 0 || i >= model.length)
            return;
        currentIndex = i;
        activated(i);
    }

    function openList() {
        if (!popupMenu)
            return;
        var items = [];
        for (var i = 0; i < model.length; ++i) {
            items.push({
                text: model[i],
                checked: i === currentIndex,
                action: (function (index) { return function () { combo.choose(index); combo.forceActiveFocus(); }; })(i),
            });
        }
        var p = combo.mapToItem(popupMenu, 0, combo.height);
        popupMenu.popup(p.x, p.y, items);
    }

    Bevel {
        anchors.fill: parent
        style: Theme.shaded || Theme.square ? "raised" : "sunken"
        face: Theme.shaded || Theme.square ? Theme.face : Theme.window
        role: Theme.shaded ? "button" : "field"
        active: combo.activeFocus
    }

    Rectangle {
        x: 3
        y: 3
        width: parent.width - button.width - 7
        height: parent.height - 6
        color: combo.activeFocus && !Theme.flat && !Theme.square ? Theme.selection : "transparent"
        Loader {
            active: Theme.square && combo.activeFocus
            anchors.fill: parent
            sourceComponent: FocusRect95 {}
        }
        Text {
            x: Theme.flat || Theme.square ? 5 : 2
            width: parent.width - x - 2
            anchors.verticalCenter: parent.verticalCenter
            text: combo.currentText
            elide: Text.ElideRight
            color: combo.activeFocus && !Theme.flat && !Theme.square ? Theme.selectionText : Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSize
        }
    }

    Item {
        id: button
        anchors.right: parent.right
        anchors.rightMargin: 2
        anchors.verticalCenter: parent.verticalCenter
        width: 16
        height: parent.height - 4
        readonly property bool down: mouse.pressed
        Bevel { anchors.fill: parent; style: button.down ? "thinSunken" : "raised"; visible: !Theme.flat && !Theme.square }
        Pixels95 { // a square skin's: a small raised slab, NeXTSTEP's sign of a list
            visible: Theme.square
            anchors.centerIn: parent
            rows: [
                "WWWWWWWW#  ",
                "W......d#  ",
                "W......d#dd",
                "W......d#dd",
                "Wddddddd#dd",
                "#########dd",
                "  ddddddddd",
                "  ddddddddd",
            ]
        }
        Bevel { // a shaded skin's: the button's end, in the accent color
            visible: Theme.shaded
            anchors.fill: parent
            anchors.margins: -2
            role: "button"
            active: true
        }
        Mark95 {
            visible: !Theme.square
            anchors.centerIn: parent
            text: "▼"
            font.pixelSize: 7
            color: Theme.flat && !Theme.shaded ? Theme.shadow : Theme.text
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        onPressed: {
            combo.forceActiveFocus();
            combo.openList();
        }
    }

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_Down && (event.modifiers & Qt.AltModifier))
            openList();
        else if (event.key === Qt.Key_Down)
            choose(Math.min(model.length - 1, currentIndex + 1));
        else if (event.key === Qt.Key_Up)
            choose(Math.max(0, currentIndex - 1));
        else if (event.key === Qt.Key_F4)
            openList();
        else
            return;
        event.accepted = true;
    }
}
