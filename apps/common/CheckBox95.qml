import QtQuick

// A Win95 check box: sunken white square with a check mark. `text` may use
// <u>..</u> to underline the access key.
FocusScope {
    id: box

    property string text: ""
    property bool checked: false
    signal toggled(bool checked)

    implicitWidth: 19 + label.implicitWidth + 4
    implicitHeight: 18
    activeFocusOnTab: true

    function toggle() {
        checked = !checked;
        toggled(checked);
    }

    Bevel {
        id: square
        width: Theme.square ? 15 : 13
        height: width
        anchors.verticalCenter: parent.verticalCenter
        style: Theme.square ? "raised" : "sunken"
        face: Theme.square ? Theme.face : Theme.flat && box.checked ? Theme.accentFill : Theme.window
        role: "check"
        active: box.checked

        Pixels95 {
            visible: Theme.square && box.checked
            x: 3
            y: 2
            rows: [
                "        W",
                "       W#",
                "      W#d",
                "W#   W#d ",
                "W#  W#d  ",
                "W#dW#d   ",
                "WdW#d    ",
                "WW#d     ",
                "W#d      ",
                " #d      ",
            ]
        }
        Mark95 {
            visible: box.checked && !Theme.square
            anchors.centerIn: parent
            text: "✔"
            font.pixelSize: 10
            color: Theme.flat ? Theme.accentText : Theme.text
        }
    }

    Text {
        id: label
        x: 19
        anchors.verticalCenter: parent.verticalCenter
        text: box.text
        textFormat: Text.StyledText
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
    }

    Loader {
        active: box.activeFocus
        x: label.x - 2
        y: label.y - 1
        width: label.implicitWidth + 4
        height: label.implicitHeight + 2
        sourceComponent: FocusRect95 {}
    }

    MouseArea {
        anchors.fill: parent
        onClicked: {
            box.forceActiveFocus();
            box.toggle();
        }
    }

    Keys.onSpacePressed: box.toggle()
}
