import QtQuick
import Win95Ui

// A machine's settings, for while it's off.
Dialog95 {
    id: dialog

    property string machineId: ""
    property var preset: ({})
    property string arch: ""
    property bool needsRom: false
    property Menu95 popupMenu
    property alias cd: cdRow.file
    property alias floppy: floppyRow.file
    property alias rom: romRow.file
    readonly property bool pc: arch === "i386" || arch === "x86_64"
    signal browse(string what)

    // another box is open over this one: Escape is for that
    property bool covered: false
    // (a text field with the keyboard would keep Escape to itself)
    Shortcut { sequence: "Escape"; enabled: dialog.visible && !dialog.covered; onActivated: dialog.close() }

    title: "Settings"
    dialogWidth: 420
    dialogHeight: 330

    // what each list offers: [QEMU's name, ours]
    readonly property var cpus: pc ? [["", "The usual"], ["486", "486"], ["pentium", "Pentium"], ["pentium3", "Pentium III"], ["qemu64", "Plain 64-bit"]]
                                   : [["", "The usual"]]
    readonly property var videos: pc ? [["std", "Standard VGA"], ["cirrus", "Cirrus Logic 5446"], ["vmware", "VMware SVGA"]]
                                : arch === "sparc" ? [["tcx", "Sun TCX"], ["cg3", "Sun CG3 (older)"]] : []
    readonly property var networks: pc ? [["", "None"], ["e1000", "Intel PRO/1000"], ["pcnet", "AMD PCnet"], ["ne2k_pci", "NE2000 (PCI)"],
                                          ["ne2k_isa", "NE2000 (ISA)"], ["tulip", "DEC Tulip"]]
                                       : preset.network ? [["", "None"], [preset.network, "Built in"]] : [["", "None"]]
    readonly property var sounds: pc ? [["", "None"], ["sb16", "Sound Blaster 16"], ["AC97", "Intel AC'97"], ["ES1370", "Ensoniq AudioPCI"]]
                                     : preset.sound ? [["", "None"], [preset.sound, "Built in"]] : [["", "None"]]
    readonly property var boots: [["", "Automatic"], ["disk", "Hard disk"], ["cd", "CD"]].concat(pc ? [["floppy", "Floppy"]] : [])

    function names(list) { return list.map(function (e) { return e[1]; }); }
    function indexIn(list, value) {
        for (var i = 0; i < list.length; ++i)
            if (list[i][0] === (value || ""))
                return i;
        return 0;
    }

    function showFor(machine) {
        machineId = machine.id;
        arch = machine.arch;
        needsRom = !!machine.romNeeded;
        preset = Machines.presets.find(function (p) { return p.id === machine.preset; }) || ({});
        nameField.text = machine.name;
        memory.value = machine.memory;
        processors.value = machine.cpus || 1;
        cpuBox.currentIndex = indexIn(cpus, machine.cpu);
        fastBox.checked = !!machine.fast;
        bootBox.currentIndex = indexIn(boots, machine.boot);
        cd = machine.cd || "";
        floppy = machine.floppy || "";
        writableBox.checked = !!machine.floppyWritable;
        rom = machine.rom || "";
        videoBox.currentIndex = indexIn(videos, machine.video);
        networkBox.currentIndex = indexIn(networks, machine.network);
        soundBox.currentIndex = indexIn(sounds, machine.sound);
        extraField.text = machine.extra || "";
        tabs.currentIndex = 0;
        show();
        nameField.forceActiveFocus();
    }
    function save() {
        if (nameField.text.trim() === "")
            return;
        ok.forceActiveFocus(); // (a number still being typed counts)
        var changes = {
            name: nameField.text.trim(), memory: memory.value, cpus: processors.value, boot: boots[bootBox.currentIndex][0],
            cd: cd, floppy: floppy, floppyWritable: writableBox.checked, rom: rom,
            network: networks[networkBox.currentIndex][0], sound: sounds[soundBox.currentIndex][0], extra: extraField.text,
        };
        if (pc) {
            changes.cpu = cpus[cpuBox.currentIndex][0];
            changes.fast = fastBox.checked;
        }
        if (videos.length)
            changes.video = videos[videoBox.currentIndex][0];
        Machines.change(machineId, changes);
        close();
    }

    Keys.onReturnPressed: save()
    Keys.onEnterPressed: save()

    TabWidget95 {
        id: tabs
        x: 10; y: 12
        width: parent.width - 20
        height: parent.height - 56
        // the keyboard goes to the page that's shown, not to a field that's hidden
        onCurrentIndexChanged: [nameField, cdRow, networkBox, extraField][currentIndex].forceActiveFocus()
        titles: ["System", "Drives", "Devices", "Advanced"]

        Item {
            Label95 { y: 3; text: "Name:" }
            TextField95 { id: nameField; x: 90; width: parent.width - x }
            Label95 { y: 33; text: "Memory:" }
            SpinBox95 { id: memory; x: 90; y: 30; width: 80; from: 1; to: Math.min(dialog.preset.maxMemory || 65536, Machines.hostMemory) }
            Label95 { x: 178; y: 33; text: "MB" + (dialog.preset.maxMemory ? " (up to " + dialog.preset.maxMemory + ")" : "") }
            Label95 { y: 63; text: "Processor:" }
            ComboBox95 { id: cpuBox; x: 90; y: 60; width: 170; model: dialog.names(dialog.cpus); popupMenu: dialog.popupMenu; enabled: dialog.pc }
            Label95 { y: 93; text: "Processors:" }
            SpinBox95 { id: processors; x: 90; y: 90; width: 50; from: 1; to: dialog.pc ? 16 : 1; enabled: dialog.pc }
            CheckBox95 {
                id: fastBox
                visible: dialog.pc
                x: 90; y: 122
                text: "Use this computer's processor directly (KVM)"
            }
            Label95 {
                visible: dialog.pc
                x: 109; y: 142
                width: parent.width - x
                text: Machines.canUseKvm(dialog.arch) ? "Much faster. Some systems from before 2000 need it off."
                                                      : "Much faster, but this computer doesn't have it turned on, or you aren't allowed to use it (the kvm group)."
            }
        }
        Item {
            FileRow { id: cdRow; width: parent.width; label: "CD or DVD:"; onBrowse: dialog.browse("cd") }
            FileRow { id: floppyRow; y: 32; width: parent.width; label: "Floppy:"; enabled: dialog.pc; onBrowse: dialog.browse("floppy") }
            CheckBox95 { id: writableBox; visible: dialog.pc; x: 80; y: 58; text: "The machine can write on the floppy" }
            Label95 {
                visible: dialog.pc
                x: 99; y: 76
                width: parent.width - x
                text: "Snapshots can't be taken while it runs with a floppy it can write on."
            }
            Label95 { y: 119; text: "Start from:" }
            ComboBox95 { id: bootBox; x: 80; y: 116; width: 170; model: dialog.names(dialog.boots); popupMenu: dialog.popupMenu }
            Label95 {
                x: 80; y: 142
                width: parent.width - x
                text: dialog.pc ? "Automatic tries the hard disk, the floppy, then the CD."
                                : "Automatic starts from the CD when there's one in the drive, else the hard disk."
            }
        }
        Item {
            Label95 { y: 3; text: "Screen:" }
            ComboBox95 {
                id: videoBox
                x: 80; width: 190
                model: dialog.videos.length ? dialog.names(dialog.videos) : ["Built in"]
                enabled: dialog.videos.length > 0
                popupMenu: dialog.popupMenu
            }
            Label95 { y: 33; text: "Network:" }
            ComboBox95 { id: networkBox; x: 80; y: 30; width: 190; model: dialog.names(dialog.networks); popupMenu: dialog.popupMenu }
            Label95 {
                x: 80; y: 56
                width: parent.width - x
                text: "The machine can reach the internet; other computers can't reach it. Old systems have known security holes: choose None if it doesn't need the network."
            }
            Label95 { y: 113; text: "Sound:" }
            ComboBox95 { id: soundBox; x: 80; y: 110; width: 190; model: dialog.names(dialog.sounds); popupMenu: dialog.popupMenu }
        }
        Item {
            FileRow { id: romRow; width: parent.width; label: "ROM:"; onBrowse: dialog.browse("rom") }
            Label95 {
                x: 80; y: 26
                width: parent.width - x
                text: dialog.preset.romHint || "Only to start with another BIOS or firmware than QEMU's own."
            }
            Label95 { y: 83; text: "QEMU options:" }
            TextField95 { id: extraField; x: 80; y: 80; width: parent.width - x }
            Label95 {
                x: 80; y: 106
                width: parent.width - x
                text: "Added to the end of the command. Machine > Show Command has all of it."
            }
        }
    }
    Row {
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 10
        spacing: 6
        Button95 { id: ok; text: "OK"; isDefault: true; enabled: nameField.text.trim().length > 0; onClicked: dialog.save() }
        Button95 { text: "Cancel"; onClicked: dialog.close() }
    }
}
