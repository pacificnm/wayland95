import QtQuick
import Win95Ui

// A machine's snapshots: take one, go back to one, delete one.
Dialog95 {
    id: dialog

    property var machine: null
    property MessageBox95 messageBox
    property int current: -1

    readonly property var list: machine && machine.snapshots ? machine.snapshots : []
    readonly property var chosen: current >= 0 && current < list.length ? list[current] : null
    readonly property string state95: machine ? machine.state : "off"
    readonly property bool ready: state95 === "off" || state95 === "running" || state95 === "paused"

    // another box is open over this one: Escape is for that
    property bool covered: false
    // (a text field with the keyboard would keep Escape to itself)
    Shortcut { sequence: "Escape"; enabled: dialog.visible && !dialog.covered; onActivated: dialog.close() }

    title: "Snapshots" + (machine ? " - " + machine.name : "")
    dialogWidth: 430
    dialogHeight: 290

    function showFor() {
        current = list.length - 1;
        nameField.text = nextName();
        show();
        nameField.forceActiveFocus();
        nameField.input.selectAll();
    }
    function nextName() {
        for (var n = list.length + 1; ; ++n) {
            var name = "Snapshot " + n;
            if (!list.some(function (s) { return s.name === name; }))
                return name;
        }
    }
    function take() {
        var name = nameField.text.trim();
        if (!name.length || !ready)
            return;
        Machines.takeSnapshot(machine.id, name);
    }
    onListChanged: {
        current = Math.min(list.length - 1, current < 0 ? 0 : current);
        nameField.text = nextName();
    }
    function restore() {
        var snapshot = chosen, id = machine.id;
        messageBox.show("Go Back to Snapshot",
                        "Everything on the machine since \"" + snapshot.name + "\" was taken will be lost, unless you take a snapshot of it first."
                        + "\n\nGo back to it?", "warning", ["Go Back", "Cancel"], function (index) {
            if (index === 0) {
                dialog.close();
                Machines.restoreSnapshot(id, snapshot.tag);
            }
        });
    }
    function remove() {
        var snapshot = chosen, id = machine.id;
        messageBox.show("Delete Snapshot", "Delete \"" + snapshot.name + "\"? The machine itself stays as it is now.", "question",
                        ["Delete", "Cancel"], function (index) {
            if (index === 0)
                Machines.deleteSnapshot(id, snapshot.tag);
        });
    }

    Label95 {
        x: 12; y: 10
        width: parent.width - 24
        text: dialog.state95 === "off" ? "A snapshot now keeps the hard disk as it is."
                                       : "A snapshot now keeps the hard disk and what the machine is doing. It stops for a moment while it's saved."
    }
    Label95 { x: 12; y: 45; text: "Name:" }
    TextField95 {
        id: nameField
        x: 56; y: 42
        width: parent.width - x - 12 - takeButton.width - 6
        onAccepted: dialog.take()
        onEscaped: dialog.close()
    }
    Button95 {
        id: takeButton
        anchors.right: parent.right
        anchors.rightMargin: 12
        y: 41
        text: "Take Snapshot"
        enabled: dialog.ready && nameField.text.trim().length > 0
        onClicked: dialog.take()
    }

    Bevel {
        x: 12; y: 74
        width: parent.width - 24
        height: parent.height - y - 44
        style: "sunken"
        face: Theme.window
        role: "field"
        ListView {
            id: view
            x: 2; y: 2
            width: parent.width - 4 - (bar.visible ? bar.width : 0)
            height: parent.height - 4
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            activeFocusOnTab: true
            model: dialog.list
            Keys.onUpPressed: dialog.current = Math.max(0, dialog.current - 1)
            Keys.onDownPressed: dialog.current = Math.min(dialog.list.length - 1, dialog.current + 1)
            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                readonly property bool selected: index === dialog.current
                width: view.width
                height: 18
                color: selected ? Theme.selection : "transparent"
                Label95 {
                    x: 6
                    width: parent.width - 220
                    height: 18
                    verticalAlignment: Text.AlignVCenter
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: row.modelData.name
                    color: row.selected ? Theme.selectionText : Theme.text
                }
                Label95 {
                    x: parent.width - 208
                    height: 18
                    verticalAlignment: Text.AlignVCenter
                    text: row.modelData.running ? "running" : "turned off"
                    color: row.selected ? Theme.selectionText : Theme.text
                }
                Label95 {
                    anchors.right: parent.right
                    anchors.rightMargin: 6
                    height: 18
                    verticalAlignment: Text.AlignVCenter
                    text: Qt.formatDateTime(new Date(row.modelData.time * 1000), "d MMM yyyy h:mm ap")
                    color: row.selected ? Theme.selectionText : Theme.text
                }
                MouseArea {
                    anchors.fill: parent
                    onPressed: { view.forceActiveFocus(); dialog.current = row.index; }
                }
            }
        }
        ScrollBar95 {
            id: bar
            anchors.right: parent.right
            anchors.rightMargin: 2
            y: 2
            height: parent.height - 4
            flickable: view
        }
        Label95 {
            visible: dialog.list.length === 0
            anchors.centerIn: parent
            text: "There are no snapshots yet."
            color: Theme.disabledText
        }
    }
    Row {
        x: 12
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 10
        spacing: 6
        Button95 {
            text: "Go Back to It"
            enabled: !!dialog.chosen && dialog.ready && (dialog.chosen.running || dialog.state95 === "off")
            onClicked: dialog.restore()
        }
        Button95 { text: "Delete"; enabled: !!dialog.chosen && dialog.ready; onClicked: dialog.remove() }
    }
    Button95 {
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 10
        text: "Close"
        onClicked: dialog.close()
    }
}
