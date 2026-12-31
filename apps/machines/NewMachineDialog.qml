import QtQuick
import Win95Ui

// The New Machine wizard: which system, its name and size, then its files.
// `browse(what)` asks the window for a file, which it puts in `cd`, `floppy`,
// `rom` or `copyDisk`.
Dialog95 {
    id: wizard

    property MessageBox95 messageBox
    property int page: 0
    property int current: 0
    readonly property var presets: Machines.presets
    readonly property var preset: presets[current] || ({})
    readonly property string missing: preset.arch ? Machines.missingPackage(preset.arch) : ""
    property alias cd: cdRow.file
    property alias floppy: floppyRow.file
    property alias rom: romRow.file
    property alias copyDisk: diskRow.file
    signal browse(string what)
    signal created(string id)

    // another box is open over this one: Escape is for that
    property bool covered: false
    // (a text field with the keyboard would keep Escape to itself)
    Shortcut { sequence: "Escape"; enabled: wizard.visible && !wizard.covered; onActivated: wizard.close() }

    title: "New Machine"
    dialogWidth: 500
    dialogHeight: 330

    function begin() {
        page = 0;
        choose(0);
        show();
        list.forceActiveFocus();
    }
    function choose(i) {
        current = i;
        nameField.text = (preset.name || "").replace(" (experimental)", "");
        memory.value = preset.memory;
        disk.value = preset.disk;
        cd = floppy = rom = copyDisk = "";
        ownDisk.checked = false;
        list.positionViewAtIndex(i, ListView.Contain);
    }
    readonly property bool canGoOn: page === 0 ? !!preset.id
                                  : page === 1 ? nameField.text.trim().length > 0 && (!ownDisk.checked || diskRow.file !== "")
                                  : preset.rom !== "needed" || rom !== ""
    function next() {
        if (!canGoOn)
            return;
        if (page < 2) {
            // a number still being typed counts
            nextButton.forceActiveFocus();
            ++page;
            return;
        }
        var choices = { name: nameField.text.trim(), memory: memory.value, disk: disk.value, cd: cd, floppy: floppy, rom: rom };
        if (ownDisk.checked)
            choices.copyDisk = copyDisk;
        var files = [cd, floppy, rom, ownDisk.checked ? copyDisk : ""];
        for (var i = 0; i < files.length; ++i) {
            if (files[i] !== "" && !Win95Fs.isFile(files[i])) {
                messageBox.show("New Machine", "This file doesn't exist:\n" + files[i], "warning", ["OK"], null);
                return;
            }
        }
        var id = Machines.create(preset.id, choices);
        if (id !== "") {
            close();
            created(id);
        }
    }

    Keys.onReturnPressed: next()
    Keys.onEnterPressed: next()

    // the picture down the side, as a Windows 95 wizard has
    Bevel {
        x: 10; y: 10
        width: 92
        height: parent.height - 60
        style: "sunken"
        face: Theme.square ? Theme.edgeShadow : "#008080"
        filled: !Theme.flat
        role: "field"
        MachineIcon {
            anchors.centerIn: parent
            size: 64
            state: "running"
            kind: wizard.preset.icon || "pc"
        }
    }

    // ---- 1: which system
    Item {
        visible: wizard.page === 0
        x: 114; y: 10
        width: parent.width - x - 12
        height: parent.height - 60
        Label95 { text: "Which system will it run?" }
        Bevel {
            y: 18
            width: parent.width
            height: 148
            style: "sunken"
            face: Theme.window
            role: "field"
            ListView {
                id: list
                x: 2; y: 2
                width: parent.width - 4 - bar.width
                height: parent.height - 4
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                activeFocusOnTab: true
                model: wizard.presets
                Keys.onUpPressed: if (wizard.current > 0) wizard.choose(wizard.current - 1)
                Keys.onDownPressed: if (wizard.current < wizard.presets.length - 1) wizard.choose(wizard.current + 1)
                delegate: Item {
                    id: row
                    required property var modelData
                    required property int index
                    readonly property bool first: index === 0 || wizard.presets[index - 1].group !== modelData.group
                    readonly property bool selected: index === wizard.current
                    width: list.width
                    height: first ? 36 : 18
                    Label95 {
                        visible: row.first
                        x: 4
                        height: 18
                        verticalAlignment: Text.AlignVCenter
                        font.bold: true
                        text: row.modelData.group
                    }
                    Rectangle {
                        y: row.height - 18
                        width: parent.width
                        height: 18
                        color: row.selected ? Theme.selection : "transparent"
                        Label95 {
                            x: 16
                            height: 18
                            verticalAlignment: Text.AlignVCenter
                            text: row.modelData.name
                            color: row.selected ? Theme.selectionText : Theme.text
                        }
                    }
                    MouseArea {
                        y: row.height - 18
                        width: parent.width
                        height: 18
                        onPressed: { list.forceActiveFocus(); wizard.choose(row.index); }
                        onDoubleClicked: wizard.next()
                    }
                }
            }
            ScrollBar95 {
                id: bar
                anchors.right: parent.right
                anchors.rightMargin: 2
                y: 2
                height: parent.height - 4
                flickable: list
                stepSize: 18
            }
        }
        Label95 {
            y: 184
            width: parent.width
            text: wizard.preset.about || ""
        }
        Label95 {
            y: 230
            width: parent.width
            visible: wizard.missing !== ""
            color: Theme.onWindow("#c00000")
            text: "To run it, install the package " + wizard.missing + "."
        }
    }

    // ---- 2: its name and size
    Item {
        visible: wizard.page === 1
        x: 114; y: 10
        width: parent.width - x - 12
        height: parent.height - 60
        Label95 { text: "What is it called, and how big is it?" }
        Label95 { y: 29; text: "Name:" }
        TextField95 { id: nameField; x: 80; y: 26; width: parent.width - x }
        Label95 { y: 59; text: "Memory:" }
        SpinBox95 { id: memory; x: 80; y: 56; width: 80; from: 1; to: Math.min(wizard.preset.maxMemory || 65536, Machines.hostMemory) }
        Label95 {
            x: 168; y: 59
            width: parent.width - x
            text: "MB" + (wizard.preset.maxMemory ? " (up to " + wizard.preset.maxMemory + ")" : "")
        }
        RadioButton95 {
            id: newDisk
            y: 90
            text: "A new, empty hard disk"
            checked: !ownDisk.checked
            onClicked: ownDisk.checked = false
        }
        Label95 { x: 18; y: 115; text: "Size:"; color: newDisk.checked ? Theme.text : Theme.disabledText }
        SpinBox95 { id: disk; x: 80; y: 112; width: 80; enabled: newDisk.checked; from: 1; to: wizard.preset.maxDisk || 2000000 }
        Label95 {
            x: 168; y: 115
            width: parent.width - x
            color: newDisk.checked ? Theme.text : Theme.disabledText
            text: "MB" + (wizard.preset.maxDisk ? " (up to " + wizard.preset.maxDisk + ")" : "")
        }
        Label95 {
            x: 80; y: 138
            width: parent.width - x
            color: newDisk.checked ? Theme.text : Theme.disabledText
            text: "Its file only takes up what the machine has written."
        }
        RadioButton95 {
            id: ownDisk
            y: 168
            text: "A copy of a disk image I have"
            onClicked: checked = true
        }
        FileRow {
            id: diskRow
            x: 18; y: 190
            width: parent.width - x
            labelWidth: 62
            label: "Disk:"
            enabled: ownDisk.checked
            onBrowse: wizard.browse("copyDisk")
        }
    }

    // ---- 3: its files
    Item {
        visible: wizard.page === 2
        x: 114; y: 10
        width: parent.width - x - 12
        height: parent.height - 60
        Label95 {
            width: parent.width
            text: "What's in its drives? These are image files of your own discs, and can be changed later."
        }
        FileRow {
            id: cdRow
            y: 40
            width: parent.width
            label: "CD or DVD:"
            onBrowse: wizard.browse("cd")
        }
        FileRow {
            id: floppyRow
            y: 70
            width: parent.width
            label: "Floppy:"
            enabled: wizard.preset.arch === "i386" || wizard.preset.arch === "x86_64"
            onBrowse: wizard.browse("floppy")
        }
        FileRow {
            id: romRow
            y: 100
            width: parent.width
            visible: !!wizard.preset.rom
            label: wizard.preset.rom === "needed" ? "ROM (needed):" : "ROM:"
            onBrowse: wizard.browse("rom")
        }
        Label95 {
            x: 80; y: 126
            width: parent.width - x
            visible: !!wizard.preset.rom
            text: wizard.preset.romHint || ""
        }
        GroupBox95 {
            y: 172
            width: parent.width
            height: parent.height - y
            title: "Installing it"
            Label95 {
                width: parent.width
                y: -2
                text: wizard.preset.install || ""
            }
        }
    }

    Rectangle { x: 10; y: parent.height - 42; width: parent.width - 20; height: 1; color: Theme.shadow }
    Rectangle { x: 10; y: parent.height - 41; width: parent.width - 20; height: 1; color: Theme.highlight }
    Row {
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 10
        spacing: 0
        Button95 { text: "< Back"; enabled: wizard.page > 0; onClicked: --wizard.page }
        Button95 { id: nextButton; text: wizard.page < 2 ? "Next >" : "Finish"; isDefault: true; enabled: wizard.canGoOn; onClicked: wizard.next() }
        Item { width: 10; height: 1 }
        Button95 { text: "Cancel"; onClicked: wizard.close() }
    }
}
