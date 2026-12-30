import QtQuick
import Win95Ui
import Win95Control

// Taskbar Properties: the clock, and which icons the notification area
// shows, with a preview of the taskbar; and Start Menu Programs, what
// Start > Programs shows and where (StartMenuConfig).
PropertySheet {
    id: sheet

    title: "Taskbar Properties"
    titles: ["Taskbar Options", "Start Menu Programs"]

    property bool showClock: Wayland95Settings.showClock
    property bool clock24: Wayland95Settings.clock24Hour
    property bool showVolume: Wayland95Settings.showVolume
    property bool showNetwork: Wayland95Settings.showNetwork
    property bool showBluetooth: Wayland95Settings.showBluetooth
    property bool showBattery: Wayland95Settings.showBattery
    property bool showDrives: Wayland95Settings.showDrives
    property bool showClipboard: Wayland95Settings.showClipboard
    property bool showAppIcons: Wayland95Settings.showAppIcons
    property int startMenuSize: Wayland95Settings.startMenuSize
    property bool showNotifications: Wayland95Settings.showNotifications

    onApplyRequested: {
        Wayland95Settings.showClock = showClock;
        Wayland95Settings.clock24Hour = clock24;
        Wayland95Settings.showVolume = showVolume;
        Wayland95Settings.showNetwork = showNetwork;
        Wayland95Settings.showBluetooth = showBluetooth;
        Wayland95Settings.showBattery = showBattery;
        Wayland95Settings.showDrives = showDrives;
        Wayland95Settings.showClipboard = showClipboard;
        Wayland95Settings.showAppIcons = showAppIcons;
        Wayland95Settings.startMenuSize = startMenuSize;
        Wayland95Settings.showNotifications = showNotifications;
        var error = StartMenuConfig.save(menuCfg);
        if (error)
            sheet.messageBox.show("Start Menu Programs", "The Start menu couldn't be saved: " + error, "error", ["OK"]);
    }

    // --- Start Menu Programs: the changes, until OK or Apply ---------------
    property var menuCfg: JSON.parse(JSON.stringify(StartMenuConfig.config))
    readonly property var installed: StartMenuConfig.installedPrograms()
    property string selectedKey: ""

    // every program, hidden ones too, in its folder: [{ folder: name } |
    // { key, label, icon, iconSource, folder, defaultFolder, defaultLabel, shown, added }]
    readonly property var menuRows: {
        var cfg = menuCfg;
        var hidden = cfg.hidden || [], moved = cfg.folders || {}, names = cfg.names || {};
        var byFolder = {};
        function add(p) {
            p.folder = p.added ? p.defaultFolder : (moved[p.key] || p.defaultFolder);
            p.label = names[p.key] || p.defaultLabel;
            p.shown = hidden.indexOf(p.key) < 0;
            (byFolder[p.folder] = byFolder[p.folder] || []).push(p);
        }
        StartMenuConfig.ownPrograms.forEach(function (o) {
            add({ key: o.key, defaultLabel: o.label, icon: o.icon, iconSource: "", defaultFolder: o.folder, added: false });
        });
        installed.forEach(function (i) {
            add({ key: i.key, defaultLabel: i.label, icon: "", iconSource: i.iconSource, defaultFolder: i.folder, added: false });
        });
        (cfg.added || []).forEach(function (a) {
            add({ key: "added:" + a.id, defaultLabel: a.label, icon: "", iconSource: "", defaultFolder: a.folder || "Other",
                  added: true, command: [a.program].concat(a.args || []).join(" ") });
        });
        var rows = [];
        Object.keys(byFolder).sort(function (a, b) {
            if (a === "Other" || b === "Other")
                return a === "Other" ? 1 : -1;
            return a.localeCompare(b);
        }).forEach(function (f) {
            rows.push({ folder: f });
            byFolder[f].sort(function (a, b) { return a.label.localeCompare(b.label); }).forEach(function (p) { rows.push(p); });
        });
        return rows;
    }
    readonly property var selectedRow: {
        for (var i = 0; i < menuRows.length; ++i)
            if (menuRows[i].key === selectedKey)
                return menuRows[i];
        return null;
    }

    function editMenu(fn) {
        var cfg = JSON.parse(JSON.stringify(menuCfg));
        fn(cfg);
        menuCfg = cfg;
        dirty = true;
    }
    function setShown(key, shown) {
        editMenu(function (cfg) {
            var hidden = (cfg.hidden || []).filter(function (k) { return k !== key; });
            if (!shown)
                hidden.push(key);
            cfg.hidden = hidden;
        });
    }
    function removeSelected() {
        var row = selectedRow;
        if (!row)
            return;
        if (row.added) {
            editMenu(function (cfg) {
                var id = row.key.slice(6);
                cfg.added = (cfg.added || []).filter(function (a) { return a.id !== id; });
            });
            selectedKey = "";
        } else {
            setShown(row.key, false);
        }
    }
    function moveSelected(folder) {
        var row = selectedRow;
        if (!row)
            return;
        editMenu(function (cfg) {
            if (row.added) {
                var id = row.key.slice(6);
                (cfg.added || []).forEach(function (a) { if (a.id === id) a.folder = folder; });
                return;
            }
            cfg.folders = cfg.folders || {};
            if (folder === row.defaultFolder)
                delete cfg.folders[row.key];
            else
                cfg.folders[row.key] = folder;
        });
    }
    function renameSelected(name) {
        var row = selectedRow;
        if (!row)
            return;
        editMenu(function (cfg) {
            name = name.trim();
            if (row.added) {
                var id = row.key.slice(6);
                (cfg.added || []).forEach(function (a) { if (a.id === id && name !== "") a.label = name; });
                return;
            }
            cfg.names = cfg.names || {};
            if (name === "" || name === row.defaultLabel)
                delete cfg.names[row.key];
            else
                cfg.names[row.key] = name;
        });
    }

    Item {
        // preview: a corner of the desktop with a window and the taskbar
        Bevel {
            id: preview
            width: parent.width
            height: 130
            style: "sunken"
            face: Theme.adapts ? Wayland95Settings.backgroundColor : "#008080"

            Bevel {
                x: 30; y: 14
                width: 180; height: 74
                style: "raised"
                Rectangle {
                    x: 3; y: 3
                    width: parent.width - 6; height: 14
                    gradient: Gradient {
                        orientation: Theme.shaded ? Gradient.Vertical : Gradient.Horizontal
                        GradientStop { position: 0; color: Theme.titleActiveStart }
                        GradientStop { position: 1; color: Theme.titleActiveEnd }
                    }
                }
                Rectangle { x: 3; y: 18; width: parent.width - 6; height: parent.height - 21; color: Theme.window }
            }

            Bevel {
                x: 2
                y: parent.height - height - 2
                width: parent.width - 4
                height: 26
                style: "raised"
                role: Theme.shaded ? "taskbar" : ""

                CurvedStart95 {
                    visible: Theme.skin.startCurved === true
                    x: 4; y: 1
                    height: parent.height - 2
                    iconSize: 18
                }
                Bevel {
                    visible: !Theme.skin.startCurved
                    x: 3; y: 3; width: Theme.skin.startLabel ? 92 : 54; height: 20
                    style: "raised"
                    Row {
                        anchors.centerIn: parent
                        spacing: 3
                        SkinIcon {
                            id: startArt
                            width: 12
                            height: 12
                            anchors.verticalCenter: parent.verticalCenter
                            source: Theme.icon(["start"], 16)
                        }
                        Grid {
                            visible: !startArt.visible
                            columns: 2
                            anchors.verticalCenter: parent.verticalCenter
                            Rectangle { width: 5; height: 5; color: "#ff0000" }
                            Rectangle { width: 5; height: 5; color: "#00a000" }
                            Rectangle { width: 5; height: 5; color: "#0000ff" }
                            Rectangle { width: 5; height: 5; color: "#ffcc00" }
                        }
                        Text { color: Theme.ink; text: Theme.skin.startLabel || "Start"; font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize; font.bold: !Theme.shaded }
                    }
                }
                Bevel {
                    visible: sheet.showClock
                    anchors.right: parent.right
                    anchors.rightMargin: 4
                    y: 4
                    width: clockText.implicitWidth + 12
                    height: 18
                    style: "thinSunken"
                    Text {
                        id: clockText
                        color: Theme.ink
                        anchors.centerIn: parent
                        text: Qt.formatTime(new Date(), sheet.clock24 ? "HH:mm" : "h:mm ap")
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSize
                    }
                }
            }
        }

        Column {
            y: preview.height + 16
            spacing: 8
            CheckBox95 {
                text: "Show <u>C</u>lock"
                checked: sheet.showClock
                onToggled: (on) => { sheet.showClock = on; sheet.dirty = true; }
            }
            CheckBox95 {
                text: "Use <u>2</u>4-hour clock"
                checked: sheet.clock24
                enabled: sheet.showClock
                opacity: enabled ? 1 : 0.5
                onToggled: (on) => { sheet.clock24 = on; sheet.dirty = true; }
            }
        }

        Column {
            x: Math.round(parent.width / 2)
            y: preview.height + 16
            spacing: 8
            Text {
                color: Theme.ink
                height: 13
                text: "Start menu size:"
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSize
            }
            Row {
                spacing: 10
                Repeater {
                    model: ["<u>S</u>mall", "<u>M</u>edium", "<u>L</u>arge"]
                    delegate: RadioButton95 {
                        required property string modelData
                        required property int index
                        text: modelData
                        checked: sheet.startMenuSize === index
                        onClicked: { sheet.startMenuSize = index; sheet.dirty = true; }
                    }
                }
            }
        }

        GroupBox95 {
            y: preview.height + 80
            width: parent.width
            height: 136
            title: "Notification area"


            Grid {
                columns: 2
                columnSpacing: 24
                rowSpacing: 8
                CheckBox95 {
                    text: "<u>V</u>olume"
                    checked: sheet.showVolume
                    onToggled: (on) => { sheet.showVolume = on; sheet.dirty = true; }
                }
                CheckBox95 {
                    text: "<u>N</u>etwork"
                    checked: sheet.showNetwork
                    onToggled: (on) => { sheet.showNetwork = on; sheet.dirty = true; }
                }
                CheckBox95 {
                    text: "<u>B</u>luetooth"
                    checked: sheet.showBluetooth
                    onToggled: (on) => { sheet.showBluetooth = on; sheet.dirty = true; }
                }
                CheckBox95 {
                    text: "B<u>a</u>ttery (laptops)"
                    checked: sheet.showBattery
                    onToggled: (on) => { sheet.showBattery = on; sheet.dirty = true; }
                }
                CheckBox95 {
                    text: "Removable d<u>r</u>ives"
                    checked: sheet.showDrives
                    onToggled: (on) => { sheet.showDrives = on; sheet.dirty = true; }
                }
                CheckBox95 {
                    text: "No<u>t</u>ifications"
                    checked: sheet.showNotifications
                    onToggled: (on) => { sheet.showNotifications = on; sheet.dirty = true; }
                }
                CheckBox95 {
                    text: "Cli<u>p</u>board"
                    checked: sheet.showClipboard
                    onToggled: (on) => { sheet.showClipboard = on; sheet.dirty = true; }
                }
                CheckBox95 {
                    text: "<u>O</u>ther programs' icons"
                    checked: sheet.showAppIcons
                    onToggled: (on) => { sheet.showAppIcons = on; sheet.dirty = true; }
                }
            }
        }
    }

    // --- Start Menu Programs -----------------------------------------------
    Item {
        Text {
            id: menuIntro
            width: parent.width
            wrapMode: Text.Wrap
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSize
            text: "Choose what Start > Programs shows, and where. Untick a program to take it off the menu "
                  + "(it stays installed); Add puts a program of your own on it."
        }
        Bevel {
            id: menuWell
            y: menuIntro.height + 8
            width: parent.width
            height: 228
            style: "sunken"
            face: Theme.window
            ListView {
                id: menuList
                x: 2
                y: 2
                width: parent.width - 4 - (menuBar.needed ? menuBar.width : 0)
                height: parent.height - 4
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: sheet.menuRows
                delegate: Item {
                    id: menuRow
                    required property var modelData
                    readonly property bool isFolder: modelData.folder !== undefined && modelData.key === undefined
                    readonly property bool selected: !isFolder && modelData.key === sheet.selectedKey
                    width: menuList.width
                    height: 20
                    Rectangle {
                        x: menuRow.isFolder ? 22 : 58
                        width: Math.min(rowText.implicitWidth + 4, parent.width - x)
                        height: parent.height
                        color: menuRow.selected ? Theme.selection : "transparent"
                    }
                    FileIcon95 { x: 2; y: 2; size: 16; kind: "folder"; visible: menuRow.isFolder }
                    CheckBox95 {
                        x: 18
                        y: 3
                        visible: !menuRow.isFolder
                        checked: !menuRow.isFolder && menuRow.modelData.shown
                        onToggled: (on) => sheet.setShown(menuRow.modelData.key, on)
                    }
                    Image {
                        x: 38; y: 2; width: 16; height: 16
                        visible: !menuRow.isFolder && source != ""
                        source: !menuRow.isFolder ? Theme.programIcon(menuRow.modelData.iconSource) : ""
                        sourceSize: Qt.size(16, 16)
                    }
                    FileIcon95 {
                        x: 38; y: 2; size: 16; kind: "exec"
                        visible: !menuRow.isFolder && !menuRow.modelData.iconSource
                    }
                    Text {
                        id: rowText
                        x: (menuRow.isFolder ? 22 : 58) + 2
                        width: parent.width - x - 4
                        height: parent.height
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSize
                        font.bold: menuRow.isFolder
                        color: menuRow.selected ? Theme.selectionText
                             : (!menuRow.isFolder && !menuRow.modelData.shown) ? Theme.shadow : Theme.text
                        text: menuRow.isFolder ? menuRow.modelData.folder : menuRow.modelData.label
                    }
                    MouseArea {
                        x: 36
                        width: parent.width - x
                        height: parent.height
                        enabled: !menuRow.isFolder
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: (mouse) => {
                            sheet.selectedKey = menuRow.modelData.key;
                            if (mouse.button === Qt.RightButton) {
                                var p = mapToItem(sheet.popupMenu, mouse.x, mouse.y);
                                sheet.popupMenu.popup(p.x, p.y, menuTab.rowMenu());
                            }
                        }
                        onDoubleClicked: sheet.setShown(menuRow.modelData.key, !menuRow.modelData.shown)
                    }
                }
            }
            ScrollBar95 { id: menuBar; flickable: menuList; anchors.right: parent.right; anchors.rightMargin: 2; y: 2; height: parent.height - 4 }
        }
        QtObject {
            id: menuTab
            function folderItems() {
                return StartMenuConfig.folders.map(function (f) {
                    return { text: f, checked: sheet.selectedRow && sheet.selectedRow.folder === f,
                             action: function () { sheet.moveSelected(f); } };
                });
            }
            function rowMenu() {
                var row = sheet.selectedRow;
                return [
                    { text: row && row.shown ? "&Hide" : "&Show", action: function () { sheet.setShown(row.key, !row.shown); } },
                    { text: "&Rename...", action: function () { renameDialog.open(); } },
                    { text: "&Move To", submenu: folderItems() },
                    { separator: true },
                    { text: row && row.added ? "R&emove" : "R&emove from Menu", action: sheet.removeSelected },
                ];
            }
        }
        Row {
            y: menuWell.y + menuWell.height + 8
            spacing: 6
            Button95 { width: 84; text: "<u>A</u>dd..."; onClicked: addDialog.open() }
            Button95 { width: 84; text: "<u>R</u>emove"; enabled: !!sheet.selectedRow && (sheet.selectedRow.added || sheet.selectedRow.shown); onClicked: sheet.removeSelected() }
            Button95 { width: 84; text: "Re<u>n</u>ame..."; enabled: !!sheet.selectedRow; onClicked: renameDialog.open() }
            Button95 {
                id: moveButton
                width: 84
                text: "<u>M</u>ove To"
                enabled: !!sheet.selectedRow
                onClicked: {
                    var p = mapToItem(sheet.popupMenu, 0, height);
                    sheet.popupMenu.popup(p.x, p.y, menuTab.folderItems());
                }
            }
        }
        Button95 {
            y: menuWell.y + menuWell.height + 38
            width: 120
            text: "Restore <u>D</u>efaults"
            enabled: JSON.stringify(sheet.menuCfg) !== "{}"
            onClicked: sheet.messageBox.show("Start Menu Programs",
                "Put every program back in its own folder, with its own name, and take off the programs you added?",
                "question", ["Yes", "No"], function (i) {
                    if (i === 0)
                        sheet.editMenu(function (cfg) { for (var k in cfg) delete cfg[k]; });
                })
        }
    }

    extras: [
        // Add: a program of your own on the menu
        Dialog95 {
            id: addDialog
            title: "Add a Program"
            dialogWidth: 360
            dialogHeight: 196
            function open() {
                addName.text = "";
                addCommand.text = "";
                addFolder.currentIndex = Math.max(0, StartMenuConfig.folders.indexOf("Accessories"));
                show();
                addCommand.input.forceActiveFocus();
            }
            function accept() {
                var name = addName.text.trim();
                var cmd = StartMenuConfig.splitCommand(addCommand.text);
                if (!cmd.program) {
                    sheet.messageBox.show("Add a Program", "Type the program's command line, or Browse for it.", "info", ["OK"]);
                    return;
                }
                if (!cmd.found) {
                    sheet.messageBox.show("Add a Program", "There's no program called \"" + cmd.program + "\".", "warning", ["OK"]);
                    return;
                }
                if (name === "")
                    name = cmd.program.split("/").pop();
                var folder = StartMenuConfig.folders[addFolder.currentIndex] || "Other";
                var id = Date.now().toString(36);
                close();
                sheet.editMenu(function (cfg) {
                    cfg.added = (cfg.added || []).concat([{ id: id, label: name, program: cmd.program, args: cmd.args, folder: folder }]);
                });
                sheet.selectedKey = "added:" + id;
            }
            Text {
                x: 12; y: 12; width: 336
                wrapMode: Text.Wrap
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSize
                text: "Type the program's command line (and what it's given), or Browse for it."
            }
            Text { x: 12; y: 48; height: 21; verticalAlignment: Text.AlignVCenter; text: "Command line:"; color: Theme.text; font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize }
            TextField95 { id: addCommand; x: 100; y: 48; width: 160; onAccepted: addDialog.accept(); Keys.onTabPressed: addName.input.forceActiveFocus(); Keys.onBacktabPressed: addName.input.forceActiveFocus() }
            Button95 { x: 266; y: 47; width: 82; text: "<u>B</u>rowse..."; onClicked: programPicker.openAt("/usr/bin", "") }
            Text { x: 12; y: 78; height: 21; verticalAlignment: Text.AlignVCenter; text: "Name:"; color: Theme.text; font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize }
            TextField95 { id: addName; x: 100; y: 78; width: 248; onAccepted: addDialog.accept(); Keys.onTabPressed: addCommand.input.forceActiveFocus(); Keys.onBacktabPressed: addCommand.input.forceActiveFocus() }
            Text { x: 12; y: 108; height: 21; verticalAlignment: Text.AlignVCenter; text: "Folder:"; color: Theme.text; font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize }
            ComboBox95 { id: addFolder; x: 100; y: 108; width: 160; model: StartMenuConfig.folders; popupMenu: sheet.popupMenu }
            Button95 { x: 196; y: 154; width: 74; text: "OK"; isDefault: true; onClicked: addDialog.accept() }
            Button95 { x: 276; y: 154; width: 74; text: "Cancel"; onClicked: addDialog.close() }
        },
        FileDialog95 {
            id: programPicker
            mode: "open"
            title: "Browse"
            messageBox: sheet.messageBox
            popupMenu: sheet.popupMenu
            filters: [{ label: "Programs (*)", patterns: ["*"] }]
            onAccepted: (path) => {
                addCommand.text = path.indexOf(" ") >= 0 ? "\"" + path + "\"" : path;
                if (addName.text === "")
                    addName.text = path.split("/").pop();
            }
        },
        // Rename: what the menu calls it (blank: its own name)
        Dialog95 {
            id: renameDialog
            title: "Rename"
            dialogWidth: 320
            dialogHeight: 120
            function open() {
                if (!sheet.selectedRow)
                    return;
                renameField.text = sheet.selectedRow.label;
                show();
                renameField.input.forceActiveFocus();
                renameField.input.selectAll();
            }
            function accept() {
                close();
                sheet.renameSelected(renameField.text);
            }
            Text { x: 12; y: 14; height: 21; verticalAlignment: Text.AlignVCenter; text: "Name:"; color: Theme.text; font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize }
            TextField95 { id: renameField; x: 60; y: 14; width: 248; onAccepted: renameDialog.accept() }
            Button95 { x: 156; y: 80; width: 74; text: "OK"; isDefault: true; onClicked: renameDialog.accept() }
            Button95 { x: 236; y: 80; width: 74; text: "Cancel"; onClicked: renameDialog.close() }
        }
    ]
}
