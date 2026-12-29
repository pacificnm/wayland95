import QtQuick
import QtQuick.Window
import QtQml
import Win95Ui as Ui
import Win95Shell

// win95shell: Wayland 95's desktop, as panels (layer-shell surfaces) of the
// wlroots compositor (docs/architecture.md). The QML is the Qt
// compositor's, shared: Taskbar.qml, StartMenu.qml, the tray, the desktop
// icons. What's different is only where each part lives:
//
//   desktop      background layer: the backdrop and the icons
//   taskbar      top layer, along the bottom; windows stay clear of it
//   popupLayer   overlay, the whole screen, shown only while the Start
//                menu, a tray pop-up or the taskbar's window menu is open;
//                it has the keyboard then, and a click outside closes them
//   tipLayer     overlay, the whole screen, never takes clicks: tooltips
//   notificationLayer  top, bottom right above the taskbar, sized to the
//                pop-ups, shown while there are any; never takes the keyboard
//   osdLayer     overlay, the volume/brightness level, never takes clicks
//   dialog layers  (DialogLayer.qml) Run, Shut Down, messages, passwords
QtObject {
    id: shell

    property Window desktop: Window {
        screen: ShellSession.mainScreen(Qt.application.screens, ShellSession.primaryOutput) // (first: before it is made)
        LayerShell.layer: LayerShell.Background
        LayerShell.anchors: LayerShell.AnchorTop | LayerShell.AnchorBottom | LayerShell.AnchorLeft | LayerShell.AnchorRight
        // the area above the taskbar; the whole screen if the bar floats,
        // so the backdrop shows round it
        LayerShell.exclusiveZone: Theme.taskbarMargin > 0 ? -1 : 0
        LayerShell.keyboard: LayerShell.KeyboardOnDemand
        LayerShell.scope: "desktop"
        title: "Desktop"
        color: Ui.Wayland95Settings.backgroundColor
        width: 640; height: 480 // (the compositor gives the real size)
        visible: true

        DesktopBackground {
            anchors.fill: parent
        }
        DesktopIcons {
            id: desktopIcons
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.taskbarMargin > 0 ? Theme.taskbarHeight : 0
            anchors.right: parent.right // (more icons: more columns)
            onMenuRequested: (entry, x, y) => shell.showIconMenu(entry, x, y)
            onDesktopMenuRequested: (x, y) => shell.showDesktopMenu(x, y)
        }
    }

    // the other displays: the backdrop (the icons and taskbar are the main
    // display's)
    property Instantiator otherDesktops: Instantiator {
        model: Qt.application.screens
        delegate: Window {
            required property var modelData
            screen: modelData
            LayerShell.layer: LayerShell.Background
            LayerShell.anchors: LayerShell.AnchorTop | LayerShell.AnchorBottom | LayerShell.AnchorLeft | LayerShell.AnchorRight
            LayerShell.exclusiveZone: 0
            LayerShell.keyboard: LayerShell.KeyboardNone
            LayerShell.scope: "desktop-other"
            title: "Desktop (" + modelData.name + ")"
            color: Ui.Wayland95Settings.backgroundColor
            width: 640; height: 480
            visible: !ShellSession.isMainScreen(modelData, Qt.application.screens, ShellSession.primaryOutput)
            DesktopBackground { anchors.fill: parent }
        }
    }

    property Window taskbarWindow: Window {
        screen: ShellSession.mainScreen(Qt.application.screens, ShellSession.primaryOutput) // (first: before it is made)
        LayerShell.layer: LayerShell.Top
        LayerShell.anchors: LayerShell.AnchorBottom | LayerShell.AnchorLeft | LayerShell.AnchorRight
        LayerShell.exclusiveZone: height
        LayerShell.keyboard: LayerShell.KeyboardNone
        LayerShell.scope: "taskbar"
        title: "Taskbar"
        color: "transparent" // (a skin's bar can float; Win95's covers it all)
        width: 640
        height: Theme.taskbarHeight
        visible: true

        Taskbar {
            id: taskbar
            anchors.fill: parent
            popupParent: shell.popupArea
            tipParent: shell.tipArea
            onRunRequested: runDialog.open()
            onShutDownRequested: shutDownDialog.open()
            onHelpRequested: shell.showAbout()
        }
    }

    property Window popupLayer: Window {
        screen: ShellSession.mainScreen(Qt.application.screens, ShellSession.primaryOutput) // (first: before it is made)
        LayerShell.layer: LayerShell.Overlay
        LayerShell.anchors: LayerShell.AnchorTop | LayerShell.AnchorBottom | LayerShell.AnchorLeft | LayerShell.AnchorRight
        LayerShell.exclusiveZone: -1 // over the taskbar too
        LayerShell.keyboard: LayerShell.KeyboardExclusive
        LayerShell.scope: "popups"
        title: "Pop-ups"
        color: "transparent"
        width: 640; height: 480
        visible: taskbar.anyPopupVisible || windowMenu.visible

        // the screen-sized parent of the pop-ups: sized before the layer is
        // first shown (its window's own content item isn't), since the tray
        // and menus work out where to go when they open
        Item {
            id: popupArea
            width: Screen.width
            height: Screen.height
            // a click outside the pop-ups closes them (as on the Qt compositor)
            MouseArea {
                anchors.fill: parent
                z: -1
                acceptedButtons: Qt.AllButtons
                onPressed: { taskbar.closePopups(); windowMenu.close(); }
            }
            // a window's own menu (right-click on its title bar, Alt+Space)
            Ui.Menu95 {
                id: windowMenu
                z: 3000
            }
        }
    }
    readonly property Item popupArea: popupArea

    property Window tipLayer: Window {
        screen: ShellSession.mainScreen(Qt.application.screens, ShellSession.primaryOutput) // (first: before it is made)
        LayerShell.layer: LayerShell.Overlay
        LayerShell.anchors: LayerShell.AnchorTop | LayerShell.AnchorBottom | LayerShell.AnchorLeft | LayerShell.AnchorRight
        LayerShell.exclusiveZone: -1
        LayerShell.keyboard: LayerShell.KeyboardNone
        LayerShell.scope: "tooltips"
        title: "Tooltips"
        color: "transparent"
        flags: Qt.WindowTransparentForInput
        width: 640; height: 480
        // shown only while a tooltip is (an empty overlay over the whole
        // screen would cost every frame of every window a blend)
        visible: taskbar.tipShowing
        Item {
            id: tipArea
            width: Screen.width
            height: Screen.height
        }
    }
    readonly property Item tipArea: tipArea

    // --- the Start menu's dialogs (as on the Qt compositor: Main.qml) -------
    property Window runLayer: DialogLayer {
        showing: runDialog.visible
        RunDialog {
            id: runDialog
            onFailed: (command, message) => shellMessage.show(command, message, "error", ["OK"],
                                                              runDialog.refocus)
        }
    }
    property Window shutDownLayer: DialogLayer {
        showing: shutDownDialog.visible
        ShutDownDialog {
            id: shutDownDialog
            onChosen: (option) => {
                console.info("win95shell: Shut Down:", option);
                if (option === "standby") {
                    Ui.Power.suspend();
                } else if (option === "hibernate") {
                    Ui.Power.hibernate();
                } else {
                    Ui.Wayland95Settings.playSound("exit");
                    if (option === "shutdown")
                        Ui.Power.powerOff();
                    else if (option === "restart")
                        Ui.Power.reboot();
                    else
                        ShellSession.exitDesktop();
                }
            }
        }
    }
    // a program needs a password (polkit), or NetworkManager a network's
    property Window passwordLayer: DialogLayer {
        showing: passwordDialog.visible
        PasswordDialog { id: passwordDialog }
    }
    property Window networkPasswordLayer: DialogLayer {
        showing: networkPasswordDialog.visible
        NetworkPasswordDialog { id: networkPasswordDialog }
    }
    property Window keyringPasswordLayer: DialogLayer {
        showing: keyringPasswordDialog.visible
        KeyringPasswordDialog { id: keyringPasswordDialog }
    }
    // (created after the others: a message over the Run dialog is on top)
    property Window messageLayer: DialogLayer {
        showing: shellMessage.visible
        Ui.MessageBox95 { id: shellMessage }
    }

    // --- notifications ----------------------------------------------------
    // bottom right, just above the taskbar (the compositor keeps a panel
    // with no exclusive zone of its own clear of the taskbar's), newest
    // nearest it, at most four at once
    property Window notificationLayer: Window {
        screen: ShellSession.mainScreen(Qt.application.screens, ShellSession.primaryOutput) // (first: before it is made)
        LayerShell.layer: LayerShell.Top
        LayerShell.anchors: LayerShell.AnchorBottom | LayerShell.AnchorRight
        LayerShell.exclusiveZone: 0
        LayerShell.marginRight: 8
        LayerShell.marginBottom: 8
        LayerShell.keyboard: LayerShell.KeyboardNone
        LayerShell.scope: "notifications"
        title: "Notifications"
        color: "transparent"
        width: 300
        height: Math.max(1, notificationStack.implicitHeight)
        visible: Notifications.popups.length > 0
        Column {
            id: notificationStack
            width: 300
            spacing: 6
            Repeater {
                model: Notifications.popups.slice(-4)
                NotificationPopup {
                    required property var modelData
                    notification: modelData
                }
            }
        }
    }
    property SystemNotices notices: SystemNotices {}

    // --- the volume and brightness keys -----------------------------------
    // the compositor sends them here (wayland95-shell-v1); a held key
    // repeats at the keyboard's rate (Control Panel > Keyboard)
    property Window osdLayer: Window {
        screen: ShellSession.mainScreen(Qt.application.screens, ShellSession.primaryOutput) // (first: before it is made)
        LayerShell.layer: LayerShell.Overlay
        LayerShell.anchors: LayerShell.AnchorBottom
        LayerShell.exclusiveZone: 0
        LayerShell.marginBottom: 80
        LayerShell.keyboard: LayerShell.KeyboardNone
        LayerShell.scope: "osd"
        title: "Level"
        color: "transparent"
        flags: Qt.WindowTransparentForInput
        width: levelOsd.width
        height: levelOsd.height
        visible: levelOsd.visible
        LevelOsd { id: levelOsd }
    }
    property DesktopKeys desktopKeys: DesktopKeys {
        onSwitcherShown: (windows, selected) => taskSwitcher.showList(windows, selected)
        onSwitcherSelected: (selected) => taskSwitcher.select(selected)
        onSwitcherHidden: taskSwitcher.hide()
        onWindowMenu: (window, x, y, state) => shell.showWindowMenu(window, x, y, state)
        onPressed: (key) => {
            shell.desktopKey(key);
            // (only the level keys repeat; a held power button acts once)
            if (key === DesktopKeys.VolumeUp || key === DesktopKeys.VolumeDown
                    || key === DesktopKeys.BrightnessUp || key === DesktopKeys.BrightnessDown) {
                keyRepeat.key = key;
                keyRepeat.interval = Ui.Wayland95Settings.keyRepeatDelay;
                keyRepeat.restart();
            }
        }
        onReleased: (key) => { if (key === keyRepeat.key) keyRepeat.stop(); }
    }
    property Timer keyRepeat: Timer {
        property int key: 0
        repeat: true
        onTriggered: {
            interval = Math.max(15, Math.round(1000 / Math.max(1, Ui.Wayland95Settings.keyRepeatRate)));
            shell.desktopKey(key);
        }
    }
    function desktopKey(key) {
        // behind the screen saver (and its lock) only the level and power
        // keys act (the compositor doesn't send the others while locked)
        if (shell.screenSaver.active && (key === DesktopKeys.Print || key === DesktopKeys.StartMenu
                || key === DesktopKeys.TaskManager || key === DesktopKeys.Capture))
            return;
        switch (key) {
        case DesktopKeys.BrightnessUp: levelOsd.changeBrightness(5); break;
        case DesktopKeys.BrightnessDown: levelOsd.changeBrightness(-5); break;
        case DesktopKeys.VolumeUp: levelOsd.changeVolume(0.05); break;
        case DesktopKeys.VolumeDown: levelOsd.changeVolume(-0.05); break;
        case DesktopKeys.VolumeMute: levelOsd.toggleMute(); break;
        case DesktopKeys.Print: shell.printScreen(); break;
        case DesktopKeys.StartMenu: taskbar.toggleStartMenu(); break;
        case DesktopKeys.TaskManager: Launcher.launch("win95sysmon"); break;
        // the media keys: whichever program is playing (or played last)
        case DesktopKeys.MediaPlayPause: Ui.MediaPlayers.playPause(); break;
        case DesktopKeys.MediaPause: Ui.MediaPlayers.pause(); break;
        case DesktopKeys.MediaStop: Ui.MediaPlayers.stop(); break;
        case DesktopKeys.MediaNext: Ui.MediaPlayers.next(); break;
        case DesktopKeys.MediaPrevious: Ui.MediaPlayers.previous(); break;
        case DesktopKeys.Capture:
            if (screenCapture.active)
                screenCapture.close();
            else
                screenCapture.open();
            break;
        default: shell.powerPolicy.key(key); break;
        }
    }

    // --- Alt+Tab's box: the compositor runs Alt+Tab, we draw it ----------
    property Window switcherLayer: Window {
        screen: ShellSession.mainScreen(Qt.application.screens, ShellSession.primaryOutput) // (first: before it is made)
        LayerShell.layer: LayerShell.Overlay
        LayerShell.anchors: LayerShell.AnchorTop | LayerShell.AnchorBottom | LayerShell.AnchorLeft | LayerShell.AnchorRight
        LayerShell.exclusiveZone: -1
        LayerShell.keyboard: LayerShell.KeyboardNone
        LayerShell.scope: "switcher"
        title: "Switcher"
        color: "transparent"
        flags: Qt.WindowTransparentForInput
        width: 640; height: 480
        visible: taskSwitcher.visible
        Item {
            width: Screen.width
            height: Screen.height
            TaskSwitcher { id: taskSwitcher }
        }
    }

    // --- a desktop icon's menu: Open, the Recycle Bin's Empty, and a
    // shortcut's Open as Admin and Delete -----------------------------------
    // (the desktop and the pop-up layer both start at the screen's corner)
    function showIconMenu(entry, x, y) {
        taskbar.closePopups();
        var items = [{ text: "&Open", action: function () { desktopIcons.open(entry); } }];
        if (entry.kind === "computer") {
            // (as Win95's: Explore opens the same place; Properties is
            // Control Panel > System)
            items.push({ text: "&Explore", action: function () { desktopIcons.open(entry); } });
            items.push({ separator: true });
            items.push({ text: "P&roperties", action: function () { Launcher.launch("win95control", ["--applet", "system"]); } });
            items.push({ separator: true });
            items.push({ text: "&About Wayland 95", action: shell.showAbout });
        }
        if (entry.kind === "shortcut") {
            // (Delete: into the Recycle Bin, so it's not asked about)
            items.push({ text: "Open as &Admin (Root)", action: function () { DesktopShortcuts.openAsRoot(entry.path); } });
            items.push({ separator: true });
            items.push({ text: "&Delete", action: function () { DesktopShortcuts.remove(entry.path); } });
        }
        if (entry.kind === "bin") {
            items.push({ separator: true });
            items.push({ text: "Empty Recycle &Bin", enabled: TrashWatcher.full, action: shell.confirmEmptyTrash });
        }
        windowMenu.popup(x, y, items);
    }
    // the desktop's own menu (right-click between the icons), as Win95's
    function showDesktopMenu(x, y) {
        taskbar.closePopups();
        windowMenu.popup(x, y, [
            { text: "Arrange &Icons", submenu: [
                { text: "by &Name", action: function () { desktopIcons.arrangeBy("name"); } },
                { text: "by &Type", action: function () { desktopIcons.arrangeBy("type"); } },
                { text: "by &Date", action: function () { desktopIcons.arrangeBy("date"); } },
                { separator: true },
                { text: "&Auto Arrange", checked: desktopIcons.autoArrange,
                  action: function () { desktopIcons.setAutoArrange(!desktopIcons.autoArrange); } },
            ] },
            { text: "Line &up Icons", enabled: !desktopIcons.autoArrange, action: desktopIcons.lineUp },
            { separator: true },
            { text: "R&efresh", action: function () { DesktopShortcuts.refresh(); } },
            { separator: true },
            { text: "P&roperties", action: function () { Launcher.launch("win95control", ["--applet", "display"]); } },
        ]);
    }
    // About Wayland 95 (My Computer's menu, and Start > Help)
    function showAbout() {
        console.info("win95shell: About Wayland 95, version", Ui.Wayland95Settings.version);
        shellMessage.show("About Wayland 95",
            "Wayland 95\nVersion " + Ui.Wayland95Settings.version
            + "\n\nA Windows 95-style desktop for Wayland.\n\n"
            + Ui.Wayland95Settings.osName + "\nQt " + Ui.Wayland95Settings.qtVersion
            + "\n\nPrograms started from the Start menu connect to WAYLAND_DISPLAY=" + ShellSession.socketName
            + (ShellSession.x11Display ? ", and X11 programs to DISPLAY=" + ShellSession.x11Display : "") + ".",
            "info", ["OK"]);
    }
    function confirmEmptyTrash() {
        shellMessage.show("Confirm Delete", "Are you sure you want to permanently delete everything in the Recycle Bin?",
                          "warning", ["Yes", "No"], function (index) {
                              if (index === 0) {
                                  TrashWatcher.empty();
                                  Ui.Wayland95Settings.playSound("emptyTrash");
                              }
                          });
    }

    // --- a window's menu (Restore, Move, Size, Minimize, Maximize, Close)
    function showWindowMenu(window, x, y, state) {
        var maximized = (state & 1) !== 0, minimized = (state & 2) !== 0;
        taskbar.closePopups();
        windowMenu.popup(x, y, [
            { text: "&Restore", enabled: maximized || minimized, action: function () { desktopKeys.windowAction(window, DesktopKeys.Restore); } },
            { text: "&Move", enabled: !maximized, action: function () { desktopKeys.windowAction(window, DesktopKeys.Move); } },
            { text: "&Size", enabled: !maximized && !minimized, action: function () { desktopKeys.windowAction(window, DesktopKeys.Size); } },
            { text: "Mi&nimize", enabled: !minimized, action: function () { desktopKeys.windowAction(window, DesktopKeys.Minimize); } },
            { text: "Ma&ximize", enabled: !maximized, action: function () { desktopKeys.windowAction(window, DesktopKeys.Maximize); } },
            { separator: true },
            { text: "&Close", shortcut: "Alt+F4", action: function () { desktopKeys.windowAction(window, DesktopKeys.Close); } },
        ]);
    }

    // --- Print Screen and the screen capture tool (Ctrl+Shift+5) --------
    // The tool is an overlay with the keyboard while it's open, gone while
    // the picture is taken (screencopy: ScreenCopy); its thumbnail has a
    // little panel of its own at the bottom right, so the desktop stays
    // usable while it shows.
    property Window captureLayer: Window {
        screen: ShellSession.mainScreen(Qt.application.screens, ShellSession.primaryOutput) // (first: before it is made)
        LayerShell.layer: LayerShell.Overlay
        LayerShell.anchors: LayerShell.AnchorTop | LayerShell.AnchorBottom | LayerShell.AnchorLeft | LayerShell.AnchorRight
        LayerShell.exclusiveZone: -1
        LayerShell.keyboard: LayerShell.KeyboardExclusive
        LayerShell.scope: "capture"
        title: "Screen Capture"
        color: "transparent"
        width: 640; height: 480
        visible: (screenCapture.active || screenCapture.countdown > 0) && !screenCapture.capturing
        Item {
            width: Screen.width
            height: Screen.height
            ScreenCapture {
                id: screenCapture
                thumbParent: thumbArea
                takePicture: function (r, destination) {
                    shell.captureId = ScreenCopy.take(Qt.rect(r.x, r.y, r.width, r.height),
                                                      destination === "Clipboard" ? "Clipboard" : ScreenCopy.folder(destination));
                }
                onWindowsWanted: ScreenCopy.listWindows("capture")
            }
        }
    }
    property Window captureThumbLayer: Window {
        screen: ShellSession.mainScreen(Qt.application.screens, ShellSession.primaryOutput) // (first: before it is made)
        LayerShell.layer: LayerShell.Overlay
        LayerShell.anchors: LayerShell.AnchorBottom | LayerShell.AnchorRight
        LayerShell.exclusiveZone: 0
        LayerShell.marginRight: 16
        LayerShell.marginBottom: 16
        LayerShell.keyboard: LayerShell.KeyboardNone
        LayerShell.scope: "capture-thumbnail"
        title: "Screenshot"
        color: "transparent"
        width: Math.max(1, screenCapture.thumbWidth)
        height: Math.max(1, screenCapture.thumbHeight)
        visible: screenCapture.thumbShowing
        Item { id: thumbArea; anchors.fill: parent }
    }
    property int captureId: 0
    property int printId: 0
    property Connections screenCopy: Connections {
        target: ScreenCopy
        function onTaken(id, path) {
            if (id === shell.captureId) {
                screenCapture.pictureTaken(path);
            } else if (id === shell.printId) {
                Ui.Wayland95Settings.playSound(path ? "notification" : "critical");
                Notifications.notify("Wayland 95", path ? "Screenshot saved" : "The screenshot couldn't be saved",
                                     path ? path : ScreenCopy.printFolder(), "", 1, 5000);
            }
        }
        function onWindowsListed(tag, windows) { if (tag === "capture") screenCapture.windowRects = windows; }
    }
    function printScreen() {
        shell.printId = ScreenCopy.take(Qt.rect(0, 0, 0, 0), ScreenCopy.printFolder());
    }

    // --- the screen saver ----------------------------------------------
    property ScreenSaver screenSaver: ScreenSaver {
        onActiveChanged: if (active) taskbar.closePopups()
    }
    property Accessibility accessibility: Accessibility {
        keys: desktopKeys
    }
    property PowerPolicy powerPolicy: PowerPolicy {
        onAskRequested: { taskbar.closePopups(); shutDownDialog.open(); }
    }

    // --- calendar reminders ----------------------------------------------
    // (the desktop owns the calendar: other programs' events come here,
    // and their reminders are notifications; clicking one opens that day)
    property var calendarNotifications: ({})
    property Connections calendarReminders: Connections {
        target: Ui.CalendarEvents
        function onReminderDue(o) {
            var when = o.allDay ? "Today" : Qt.formatTime(o.start, Ui.Wayland95Settings.clock24Hour ? "HH:mm" : "h:mm ap");
            if (o.allDay && o.start.toDateString() !== new Date().toDateString())
                when = Qt.formatDate(o.start, "dddd, MMMM d");
            else if (!o.allDay && o.start.toDateString() !== new Date().toDateString())
                when = Qt.formatDate(o.start, "dddd, MMMM d") + ", " + when;
            var body = when + (o.location ? " - " + o.location : "") + (o.source ? "\n(from " + o.source + ")" : "");
            var id = Notifications.notifyWithActions("Calendar", o.title, body, ["default", "Open"], 1, 0);
            var notes = shell.calendarNotifications;
            notes[id] = o.date;
            shell.calendarNotifications = notes;
        }
    }
    property Connections calendarActions: Connections {
        target: Notifications
        function onActionInvoked(id, key) {
            var date = shell.calendarNotifications[id];
            if (date === undefined)
                return;
            delete shell.calendarNotifications[id];
            Launcher.launch("win95calendar", ["--date", date, "--view", "day"]);
        }
    }

    // the "Start Wayland 95" sound
    // (not when the compositor started us again: nothing was started)
    Component.onCompleted: {
        if (!ShellSession.restarted)
            Ui.Wayland95Settings.playSound("startup");
        Ui.CalendarEvents.remindersEnabled = true;
    }
}
