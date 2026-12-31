import QtQuick
import Win95Ui

// What QEMU is started with, to read or to take to a terminal.
Dialog95 {
    id: dialog

    title: "QEMU Command"
    dialogWidth: 480
    dialogHeight: 260

    function showFor(machine) {
        text.text = Machines.commandLine(machine.id);
        show();
        close95.forceActiveFocus();
    }

    Label95 {
        x: 12; y: 12
        width: parent.width - 24
        text: "This is how the machine is started. Extra options can be added in Settings, on the Advanced tab."
    }
    Bevel {
        id: well
        x: 12; y: 46
        width: parent.width - 24
        height: parent.height - y - 44
        style: "sunken"
        face: Theme.window
        role: "field"
        Flickable {
            id: flick
            x: 4; y: 4
            width: parent.width - 8 - (bar.visible ? bar.width : 0)
            height: parent.height - 8
            clip: true
            contentHeight: text.height
            boundsBehavior: Flickable.StopAtBounds
            TextEdit {
                id: text
                width: flick.width
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.WrapAnywhere
                color: Theme.text
                selectionColor: Theme.selection
                selectedTextColor: Theme.selectionText
                font.family: Theme.monoFamily
                font.pixelSize: Theme.fontSize
            }
        }
        ScrollBar95 {
            id: bar
            anchors.right: parent.right
            anchors.rightMargin: 2
            y: 2
            height: parent.height - 4
            flickable: flick
        }
    }
    Row {
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 10
        spacing: 6
        Button95 { text: "Copy"; onClicked: Machines.copyText(text.text) }
        Button95 { id: close95; text: "Close"; isDefault: true; onClicked: dialog.close() }
    }
}
