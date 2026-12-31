import QtQuick
import QtQuick.Window
import Win95Ui

// Virtual Machines: other computers and their systems, run by QEMU. The
// machines on the left, the chosen one on the right. Machines (C++,
// MachineManager) does the work; each running machine has a window of its
// own (QEMU's), and goes on when this one is closed.
Window {
    id: window

    title: "Virtual Machines"
    width: 640
    height: 430
    minimumWidth: 560
    minimumHeight: 400
    visible: true
    color: Theme.face

    readonly property var list: Machines.machines
    property string chosenId: initialMachine
    readonly property var machine: list.find(function (m) { return m.id === chosenId; }) || null
    readonly property string state95: machine ? machine.state : ""
    readonly property bool off: state95 === "off"
    readonly property bool up: state95 === "running" || state95 === "paused"
    readonly property var preset: machine ? Machines.presets.find(function (p) { return p.id === machine.preset; }) || ({}) : ({})
    readonly property bool pc: !!machine && (machine.arch === "i386" || machine.arch === "x86_64")
    property string noteText: ""

    onListChanged: pickOne()
    Component.onCompleted: { pickOne(); listView.forceActiveFocus(); Machines.say("ready"); }
    function pickOne() {
        if (!list.some(function (m) { return m.id === chosenId; }))
            chosenId = list.length ? list[0].id : "";
    }

    function stateName(state) {
        return { off: "Turned off", copying: "Making its disk...", starting: "Starting...", running: "Running",
                 paused: "Paused", saving: "Taking a snapshot...", stopping: "Turning off..." }[state] || "";
    }
    function mb(n) { return n >= 1024 ? (n / 1024).toFixed(n % 1024 ? 1 : 0) + " GB" : n + " MB"; }
    function bytes(n) { return n >= 1e9 ? (n / 1e9).toFixed(1) + " GB" : n >= 1e6 ? (n / 1e6).toFixed(0) + " MB" : Math.ceil(n / 1e3) + " KB"; }
    function fileName(path) { return path ? path.substring(path.lastIndexOf("/") + 1) : ""; }

    Connections {
        target: Machines
        function onFailed(title, message) { msgBox.show(title, message, "error", ["OK"], null); }
        function onNote(message) { window.noteText = message; noteTimer.restart(); }
    }
    Timer { id: noteTimer; interval: 8000; onTriggered: window.noteText = "" }

    function start() {
        if (off)
            Machines.start(machine.id);
    }
    function stop() {
        if (!up)
            return;
        var id = machine.id;
        if (machine.acpi)
            msgBox.show("Stop " + machine.name, "Shut Down presses the machine's power button, and its system shuts itself down if it knows how."
                        + "\n\nTurn Off is like pulling the plug: what isn't saved is lost.", "question",
                        ["Shut Down", "Turn Off", "Cancel"], function (index) {
                if (index === 0) Machines.askToShutDown(id);
                else if (index === 1) Machines.turnOff(id);
            });
        else
            msgBox.show("Stop " + machine.name, "Turning it off is like pulling the plug. Shut its system down first, from inside the machine, "
                        + "so its disk isn't damaged.\n\nTurn it off now?", "warning", ["Turn Off", "Cancel"], function (index) {
                if (index === 0) Machines.turnOff(id);
            });
    }
    function reset() {
        var id = machine.id;
        msgBox.show("Restart " + machine.name, "This is the machine's reset button: what isn't saved is lost.\n\nRestart it?", "warning",
                    ["Restart", "Cancel"], function (index) { if (index === 0) Machines.reset(id); });
    }
    function remove() {
        var id = machine.id;
        msgBox.show("Delete " + machine.name, "The machine, its hard disk and its snapshots go to the Recycle Bin. Your CD, floppy and ROM files stay."
                    + "\n\nDelete it?", "warning", ["Delete", "Cancel"], function (index) { if (index === 0) Machines.remove(id); });
    }

    // ---- files, chosen in the one file dialog
    readonly property var discFilters: ({
        cd: [{ label: "CD Images (*.iso, *.img, *.cdr, *.toast)", patterns: ["*.iso", "*.ISO", "*.img", "*.IMG", "*.cdr", "*.toast", "*.bin"] }],
        floppy: [{ label: "Floppy Images (*.img, *.ima, *.flp, *.dsk)", patterns: ["*.img", "*.IMG", "*.ima", "*.IMA", "*.flp", "*.dsk", "*.vfd", "*.image"] }],
        rom: [{ label: "ROM Files (*.bin, *.rom)", patterns: ["*.bin", "*.BIN", "*.rom", "*.ROM"] }],
        copyDisk: [{ label: "Disk Images (*.qcow2, *.img, *.vmdk, *.vdi, *.vhd)", patterns: ["*.qcow2", "*.qcow", "*.img", "*.raw", "*.vmdk", "*.vdi", "*.vhd", "*.vhdx", "*.hdd"] }],
    })
    property var fileChosen: null
    property string lastFolder: Win95Fs.isDir(Win95Fs.homePath() + "/Downloads") ? Win95Fs.homePath() + "/Downloads" : Win95Fs.homePath()
    function askFile(what, now, then) {
        fileDialog.filters = discFilters[what].concat([{ label: "All Files (*.*)", patterns: ["*"] }]);
        fileDialog.filterIndex = 0;
        fileChosen = then;
        fileDialog.openAt(now ? Win95Fs.parentDir(now) : lastFolder, "");
    }

    // ---- menus
    function driveMenu(drive) {
        var id = machine ? machine.id : "", now = machine ? machine[drive] || "" : "";
        return [
            { text: now ? fileName(now) : "(Empty)", enabled: false },
            { separator: true },
            { text: "Insert Image...", action: function () { window.askFile(drive, now, function (path) { Machines.insert(id, drive, path); }); } },
            { text: "Eject", enabled: now !== "", action: function () { Machines.insert(id, drive, ""); } },
        ];
    }
    function machineMenu() {
        var m = machine;
        return [
            { text: "New...", shortcut: "Ctrl+N", action: function () { wizard.begin(); } },
            { separator: true },
            { text: "Start", enabled: off, action: start },
            { text: state95 === "paused" ? "Continue" : "Pause", enabled: up, action: function () { Machines.pause(m.id, window.state95 === "running"); } },
            { text: "Restart...", enabled: up, action: reset },
            { text: "Stop...", enabled: up, action: stop },
            { separator: true },
            { text: "CD", enabled: (off || up) && !!m, submenu: driveMenu("cd") },
            { text: "Floppy", enabled: (off || up) && pc, submenu: driveMenu("floppy") },
            { text: "Snapshots...", enabled: off || up, action: function () { snapshots.showFor(); } },
            { separator: true },
            { text: "Show Command", enabled: !!m, action: function () { command.showFor(m); } },
            { text: "Open Its Folder", enabled: !!m, action: function () { Machines.openFolder(m.id); } },
            { text: "Make Desktop Shortcut", enabled: !!m, action: function () { Machines.makeShortcut(m.id); } },
            { separator: true },
            { text: "Delete...", enabled: off, action: remove },
            { text: "Settings...", enabled: off, action: function () { settings.showFor(m); } },
        ];
    }

    MenuBar95 {
        id: menuBar
        width: parent.width
        popupMenu: popup
        menus: [
            { title: "<u>M</u>achine", items: function () {
                return window.machineMenu().concat([{ separator: true }, { text: "Exit", action: function () { window.close(); } }]);
            } },
            { title: "<u>H</u>elp", items: function () {
                return [
                    { text: "Using a Machine", action: function () {
                        msgBox.show("Using a Machine", "Each machine runs in a window of its own.\n\n"
                            + "Click in it to give it the mouse. Ctrl+Alt+G takes the mouse back, and Ctrl+Alt+F makes it fill the screen.\n\n"
                            + "Its window has no use for the close button: stop the machine from here. Machines keep running when this window is closed.",
                            "info", ["OK"], null);
                    } },
                    { text: "About Virtual Machines", action: function () {
                        msgBox.show("About Virtual Machines", "Virtual Machines runs other computers and their systems with QEMU (qemu.org).\n\n"
                            + "You bring the systems: the install discs and ROMs aren't included.", "info", ["OK"], null);
                    } },
                ];
            } },
        ]
    }

    Row {
        id: tools
        x: 4
        y: menuBar.height + 2
        spacing: 2
        component Tool: Item {
            id: tool
            property string label
            property string picture
            property bool enabled: true
            signal clicked()
            width: Math.max(54, caption.implicitWidth + 12)
            height: 38
            Bevel {
                anchors.fill: parent
                visible: tool.enabled && toolMouse.containsMouse || Theme.flat
                style: toolMouse.pressed ? "thinSunken" : "thinRaised"
                role: "button"
            }
            Icon95 { anchors.horizontalCenter: parent.horizontalCenter; y: 4; name: tool.picture; enabled: tool.enabled }
            EtchedText { id: caption; anchors.horizontalCenter: parent.horizontalCenter; y: 22; text: tool.label; enabled: tool.enabled }
            MouseArea { id: toolMouse; anchors.fill: parent; hoverEnabled: true; onClicked: if (tool.enabled) tool.clicked() }
        }
        Tool { label: "New"; picture: "new"; onClicked: wizard.begin() }
        Tool { label: "Settings"; picture: "settings"; enabled: window.off; onClicked: settings.showFor(window.machine) }
        Item { width: 6; height: 1 }
        Tool { label: "Start"; picture: "play"; enabled: window.off; onClicked: window.start() }
        Tool {
            label: window.state95 === "paused" ? "Continue" : "Pause"
            picture: window.state95 === "paused" ? "play" : "pause"
            enabled: window.up
            onClicked: Machines.pause(window.machine.id, window.state95 === "running")
        }
        Tool { label: "Stop"; picture: "stop"; enabled: window.up; onClicked: window.stop() }
        Item { width: 6; height: 1 }
        Tool { label: "Snapshots"; picture: "picture"; enabled: window.off || window.up; onClicked: snapshots.showFor() }
    }

    // ---- the machines
    Bevel {
        id: listWell
        x: 6
        y: tools.y + tools.height + 4
        width: 226
        height: parent.height - y - statusBar.height - 6
        style: "sunken"
        face: Theme.window
        role: "field"
        ListView {
            id: listView
            x: 2; y: 2
            width: parent.width - 4 - (listBar.visible ? listBar.width : 0)
            height: parent.height - 4
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            activeFocusOnTab: true
            model: window.list
            function step(by) {
                for (var i = 0; i < window.list.length; ++i) {
                    if (window.list[i].id === window.chosenId && window.list[i + by]) {
                        window.chosenId = window.list[i + by].id;
                        positionViewAtIndex(i + by, ListView.Contain);
                        return;
                    }
                }
            }
            Keys.onUpPressed: step(-1)
            Keys.onDownPressed: step(1)
            Keys.onReturnPressed: window.start()
            Keys.onEnterPressed: window.start()
            Keys.onDeletePressed: if (window.off) window.remove()
            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                readonly property bool selected: modelData.id === window.chosenId
                width: listView.width
                height: 42
                color: selected ? Theme.selection : "transparent"
                MachineIcon { x: 6; y: 5; kind: row.modelData.icon || "pc"; state: row.modelData.state }
                Label95 {
                    x: 46; y: 6
                    width: parent.width - x - 4
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    font.bold: true
                    text: row.modelData.name
                    color: row.selected ? Theme.selectionText : Theme.text
                }
                Label95 {
                    x: 46; y: 21
                    text: window.stateName(row.modelData.state)
                    color: row.selected ? Theme.selectionText : Theme.text
                }
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onPressed: { listView.forceActiveFocus(); window.chosenId = row.modelData.id; }
                    onClicked: (mouse) => {
                        if (mouse.button === Qt.RightButton) {
                            var p = mapToItem(popup, mouse.x, mouse.y);
                            popup.popup(p.x, p.y, window.machineMenu());
                        }
                    }
                    onDoubleClicked: window.start()
                }
            }
        }
        ScrollBar95 {
            id: listBar
            anchors.right: parent.right
            anchors.rightMargin: 2
            y: 2
            height: parent.height - 4
            flickable: listView
            stepSize: 42
        }
        Label95 {
            visible: window.list.length === 0
            anchors.centerIn: parent
            width: parent.width - 40
            horizontalAlignment: Text.AlignHCenter
            text: "There are no machines yet.\nChoose New to make one."
        }
    }

    // ---- the chosen one
    Item {
        id: details
        visible: !!window.machine
        x: listWell.x + listWell.width + 10
        y: listWell.y
        width: parent.width - x - 8
        height: listWell.height

        readonly property var m: window.machine || ({})
        Label95 {
            id: heading
            width: parent.width
            wrapMode: Text.NoWrap
            elide: Text.ElideRight
            textFormat: Text.PlainText
            font.bold: true
            font.pixelSize: 15
            text: details.m.name || ""
        }
        GroupBox95 {
            id: about
            y: 24
            width: parent.width
            height: 172
            title: "Machine"
            Column {
                y: -2
                width: parent.width
                spacing: 4
                Repeater {
                    model: {
                        var m = details.m, shots = m.snapshots ? m.snapshots.length : 0;
                        return [
                            ["System", window.preset.name || "-"],
                            ["Computer", (m.arch || "") + ", " + (m.machine || "") + (m.fast && Machines.canUseKvm(m.arch || "") ? ", KVM" : "")],
                            ["Memory", window.mb(m.memory || 0)],
                            ["Hard disk", window.bytes(m.diskUsed || 0) + " used"],
                            ["CD", window.fileName(m.cd) || "(Empty)"],
                            ["Floppy", window.pc ? window.fileName(m.floppy) || "(Empty)" : "None"],
                            ["Network", m.network ? "On" : "None"],
                            ["Snapshots", shots ? String(shots) : "None"],
                        ];
                    }
                    Item {
                        id: line
                        required property var modelData
                        width: parent.width
                        height: 14
                        Label95 { text: line.modelData[0] + ":" }
                        Label95 {
                            x: 76
                            width: parent.width - x
                            wrapMode: Text.NoWrap
                            elide: Text.ElideMiddle
                            textFormat: Text.PlainText
                            text: line.modelData[1]
                        }
                    }
                }
            }
        }
        GroupBox95 {
            y: about.y + about.height + 8
            width: parent.width
            height: parent.height - y
            title: "Notes on this system"
            Label95 {
                y: -2
                width: parent.width
                height: parent.height + 2
                elide: Text.ElideRight
                text: window.preset.install || ""
            }
        }
    }

    // ---- the status bar
    Item {
        id: statusBar
        anchors.bottom: parent.bottom
        width: parent.width
        height: 22
        Bevel {
            x: 4; y: 0
            width: parent.width - 8
            height: 19
            style: "thinSunken"
            role: "panel"
            Label95 {
                x: 6
                width: parent.width - 12
                height: parent.height
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.NoWrap
                elide: Text.ElideRight
                textFormat: Text.PlainText
                text: {
                    if (window.noteText !== "")
                        return window.noteText;
                    var n = window.list.filter(function (m) { return m.state !== "off" && m.state !== "copying"; }).length;
                    return window.list.length + (window.list.length === 1 ? " machine" : " machines") + (n ? ", " + n + " running" : "");
                }
            }
        }
    }

    Shortcut { sequence: "Ctrl+N"; enabled: !wizard.visible && !settings.visible && !snapshots.visible; onActivated: wizard.begin() }

    readonly property bool covered: fileDialog.visible || popup.visible || msgBox.visible
    NewMachineDialog {
        id: wizard
        covered: window.covered
        messageBox: msgBox
        onBrowse: (what) => window.askFile(what, wizard[what], function (path) { wizard[what] = path; })
        onCreated: (id) => { window.chosenId = id; listView.forceActiveFocus(); }
        onClosed: listView.forceActiveFocus()
    }
    SettingsDialog {
        id: settings
        covered: window.covered
        popupMenu: popup
        onBrowse: (what) => window.askFile(what, settings[what], function (path) { settings[what] = path; })
        onClosed: listView.forceActiveFocus()
    }
    SnapshotsDialog {
        id: snapshots
        covered: window.covered
        machine: window.machine
        messageBox: msgBox
        onClosed: listView.forceActiveFocus()
    }
    CommandDialog { id: command; onClosed: listView.forceActiveFocus() }

    FileDialog95 {
        id: fileDialog
        acceptLabel: "Open"
        messageBox: msgBox
        popupMenu: popup
        onAccepted: (path) => {
            window.lastFolder = Win95Fs.parentDir(path);
            if (window.fileChosen)
                window.fileChosen(path);
        }
    }
    Menu95 { id: popup }
    MessageBox95 { id: msgBox }
}
