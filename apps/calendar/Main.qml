import QtQuick
import QtQuick.Window
import Win95Ui
import Win95Calendar

// Calendar: the desktop calendar's events by day, week or month (the clock's
// pop-up opens it). New Event (or a double-click on a day or an hour) adds
// one; clicking an event opens it. Events other programs add (a billing
// system, a to-do list: CalendarEvents, win95event) show here too, with who
// added them.
Window {
    id: window

    width: 820
    height: 600
    minimumWidth: 480
    minimumHeight: 360
    visible: true
    color: Theme.face
    title: "Calendar"

    // "day", "week" or "month"
    property string view: startView || "month"
    // the day shown (day view), in the week shown, or in the month shown
    property date day: startDate ? new Date(startDate + "T00:00:00") : new Date()
    property date now: new Date()

    readonly property bool modalOpen: editor.visible || msgBox.visible || popup.visible || about.visible

    // ------------------------------------------------------------ dates

    function iso(d) { return Qt.formatDate(d, "yyyy-MM-dd"); }
    function addDays(d, n) { return new Date(d.getFullYear(), d.getMonth(), d.getDate() + n); }
    function sameDay(a, b) {
        return a.getFullYear() === b.getFullYear() && a.getMonth() === b.getMonth() && a.getDate() === b.getDate();
    }
    readonly property bool hours24: Wayland95Settings.clock24Hour
    function timeText(d) { return Qt.formatTime(d, hours24 ? "HH:mm" : "h:mm ap"); }
    // short, for chips: "9:30a" / "09:30"
    function shortTime(d) {
        if (hours24)
            return Qt.formatTime(d, "HH:mm");
        var h = d.getHours() % 12 || 12, m = d.getMinutes();
        return h + (m ? ":" + (m < 10 ? "0" : "") + m : "") + (d.getHours() < 12 ? "a" : "p");
    }
    // 0 = Sunday (Control Panel > Regional Settings)
    readonly property int firstDay: {
        var r = Wayland95Settings.region;
        if (r.firstDayOfWeek >= 0)
            return r.firstDayOfWeek % 7;
        return Qt.locale(r.date || r.time || r.region || Qt.locale().name).firstDayOfWeek % 7;
    }
    function weekStart(d) { return addDays(d, -((d.getDay() - firstDay + 7) % 7)); }
    function monthGridStart(d) { return weekStart(new Date(d.getFullYear(), d.getMonth(), 1)); }

    readonly property date rangeStart: view === "day" ? new Date(day.getFullYear(), day.getMonth(), day.getDate())
                                     : view === "week" ? weekStart(day) : monthGridStart(day)
    readonly property int rangeDays: view === "day" ? 1 : view === "week" ? 7 : 42
    readonly property date rangeEnd: addDays(rangeStart, rangeDays - 1)
    // { "yyyy-MM-dd": [occurrence...] } for what's shown
    readonly property var days: {
        CalendarEvents.revision; // (again on any change)
        return CalendarEvents.byDay(iso(rangeStart), iso(rangeEnd));
    }

    readonly property string periodText: {
        if (view === "day")
            return Qt.formatDate(day, "dddd, MMMM d, yyyy");
        if (view === "month")
            return Qt.formatDate(day, "MMMM yyyy");
        var a = rangeStart, b = rangeEnd;
        if (a.getFullYear() !== b.getFullYear())
            return Qt.formatDate(a, "MMM d, yyyy") + " - " + Qt.formatDate(b, "MMM d, yyyy");
        if (a.getMonth() !== b.getMonth())
            return Qt.formatDate(a, "MMM d") + " - " + Qt.formatDate(b, "MMM d, yyyy");
        return Qt.formatDate(a, "MMMM d") + " - " + b.getDate() + ", " + b.getFullYear();
    }

    function go(step) {
        if (view === "day")
            day = addDays(day, step);
        else if (view === "week")
            day = addDays(day, 7 * step);
        else
            day = new Date(day.getFullYear(), day.getMonth() + step, Math.min(day.getDate(), 28));
    }
    function goToday() { now = new Date(); day = now; }
    function showDay(d) { day = d; view = "day"; }

    // ------------------------------------------------------------ colors

    readonly property var palette: ({
        blue: "#000080", green: "#008000", red: "#c00000", orange: "#c06000",
        purple: "#800080", teal: "#008080", gray: "#808080"
    })
    // an event's color: its own, or blue (teal for other programs')
    function colorOf(o) {
        var c = o.color || "";
        if (c.charAt(0) === "#")
            return c;
        return palette[c] || (o.source ? palette.teal : palette.blue);
    }

    // ------------------------------------------------------------ events

    // a new event at `start` (a Date; whole day if allDay)
    function newEvent(start, allDay) {
        if (!start) {
            // the day shown, at the next whole hour
            var base = (view === "day" || sameDay(day, now)) ? new Date(day) : new Date(day.getFullYear(), day.getMonth(), day.getDate(), 9);
            if (sameDay(base, now))
                base = new Date(now.getFullYear(), now.getMonth(), now.getDate(), now.getHours() + 1);
            else if (base.getHours() === 0)
                base.setHours(9);
            start = base;
            allDay = false;
        }
        editor.openNew(start, !!allDay);
    }
    function openOccurrence(o) { editor.openOccurrence(o); }

    Timer {
        // the current time line, and today, move on
        interval: 60000 - (Date.now() % 60000) + 10
        running: true
        repeat: true
        onTriggered: { window.now = new Date(); interval = 60000 - (Date.now() % 60000) + 10; }
    }

    Component.onCompleted: {
        if (startNew)
            Qt.callLater(function () { window.newEvent(null); });
        if (grabPath)
            grabTimer.start();
    }
    // (the tests: a picture of the window, then quit)
    Timer {
        id: grabTimer
        interval: 700
        onTriggered: {
            window.contentItem.grabToImage(function (result) {
                result.saveToFile(grabPath);
                Qt.quit();
            });
        }
    }

    // ------------------------------------------------------------ menus

    function fileMenu() {
        return [
            { text: "New Event...", shortcut: "Ctrl+N", action: function () { window.newEvent(null); } },
            { separator: true },
            { text: "Exit", action: window.close },
        ];
    }
    function viewMenu() {
        return [
            { text: "Day", shortcut: "Ctrl+1", checked: view === "day", action: function () { window.view = "day"; } },
            { text: "Week", shortcut: "Ctrl+2", checked: view === "week", action: function () { window.view = "week"; } },
            { text: "Month", shortcut: "Ctrl+3", checked: view === "month", action: function () { window.view = "month"; } },
            { separator: true },
            { text: "Today", shortcut: "Ctrl+T", action: window.goToday },
            { text: "Previous", shortcut: "PgUp", action: function () { window.go(-1); } },
            { text: "Next", shortcut: "PgDown", action: function () { window.go(1); } },
        ];
    }
    function helpMenu() {
        return [
            { text: "About Calendar", action: function () { about.show(); } },
        ];
    }

    Shortcut { sequence: "Ctrl+N"; enabled: !window.modalOpen; onActivated: window.newEvent(null) }
    Shortcut { sequence: "Ctrl+1"; enabled: !window.modalOpen; onActivated: window.view = "day" }
    Shortcut { sequence: "Ctrl+2"; enabled: !window.modalOpen; onActivated: window.view = "week" }
    Shortcut { sequence: "Ctrl+3"; enabled: !window.modalOpen; onActivated: window.view = "month" }
    Shortcut { sequence: "Ctrl+T"; enabled: !window.modalOpen; onActivated: window.goToday() }
    Shortcut { sequence: "PgUp"; enabled: !window.modalOpen; onActivated: window.go(-1) }
    Shortcut { sequence: "PgDown"; enabled: !window.modalOpen; onActivated: window.go(1) }

    // ------------------------------------------------------------ layout

    // (the window's color, also in a picture of it)
    Rectangle { anchors.fill: parent; color: Theme.face }

    MenuBar95 {
        id: menuBar
        x: 2
        y: 2
        width: parent.width - 4
        height: 20
        popupMenu: popup
        menus: [
            { title: "File", items: window.fileMenu },
            { title: "View", items: window.viewMenu },
            { title: "Help", items: window.helpMenu },
        ]
    }

    // the toolbar: New Event | ◄ Today ► | the period | Day Week Month
    Item {
        id: toolbar
        anchors.top: menuBar.bottom
        anchors.topMargin: 2
        x: 4
        width: parent.width - 8
        height: 28
        Rectangle { width: parent.width; height: 1; color: Theme.shadow }
        Rectangle { y: 1; width: parent.width; height: 1; color: Theme.highlight }

        Row {
            y: 4
            spacing: 4
            ToolButton95 {
                text: "New Event"
                glyph: "+"
                onClicked: window.newEvent(null)
            }
            Item { width: 6; height: 1 }
            ToolButton95 { glyph: "◄"; icon: "previous"; implicitWidth: 26; onClicked: window.go(-1) }
            ToolButton95 { text: "Today"; onClicked: window.goToday() }
            ToolButton95 { glyph: "►"; icon: "next"; implicitWidth: 26; onClicked: window.go(1) }
            Item { width: 8; height: 1 }
            Text {
                height: 22
                verticalAlignment: Text.AlignVCenter
                text: window.periodText
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: 14
                font.bold: true
            }
        }
        Row {
            anchors.right: parent.right
            y: 4
            spacing: 0
            ToolButton95 { text: "Day"; implicitWidth: 52; checked: window.view === "day"; onClicked: window.view = "day" }
            ToolButton95 { text: "Week"; implicitWidth: 52; checked: window.view === "week"; onClicked: window.view = "week" }
            ToolButton95 { text: "Month"; implicitWidth: 52; checked: window.view === "month"; onClicked: window.view = "month" }
        }
    }

    // the side: a month to jump about in, and what's coming up
    Item {
        id: side
        anchors.top: toolbar.bottom
        anchors.topMargin: 4
        anchors.bottom: statusBar.top
        anchors.bottomMargin: 4
        x: 6
        width: window.width >= 640 ? 214 : 0
        visible: width > 0

        MiniCalendar95 {
            id: mini
            width: parent.width
            selectedDate: window.day
            today: window.now
            Component.onCompleted: showDate(window.day)
            Connections {
                target: window
                function onDayChanged() { mini.showDate(window.day); }
            }
            onDayClicked: (date) => { window.day = date; }
            onDayDoubleClicked: (date) => window.showDay(date)
        }

        Text {
            id: upcomingTitle
            anchors.top: mini.bottom
            anchors.topMargin: 10
            text: "Coming up"
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSize
            font.bold: true
        }
        Bevel {
            id: upcomingBox
            anchors.top: upcomingTitle.bottom
            anchors.topMargin: 4
            anchors.bottom: parent.bottom
            width: parent.width
            style: "sunken"
            face: Theme.window
            clip: true

            // the next two weeks
            readonly property var upcoming: {
                CalendarEvents.revision;
                var start = new Date(window.now.getFullYear(), window.now.getMonth(), window.now.getDate());
                return CalendarEvents.occurrences(window.iso(start), window.iso(window.addDays(start, 13)))
                    .filter(function (o) { return o.allDay ? o.lastDate >= window.iso(window.now) : o.end > window.now; });
            }

            Text {
                visible: upcomingBox.upcoming.length === 0
                x: 6
                y: 6
                width: parent.width - 12
                wrapMode: Text.WordWrap
                text: "Nothing in the next two weeks."
                color: Theme.shadow
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSize
            }
            Flickable {
                id: upcomingFlick
                x: 2
                y: 2
                width: parent.width - 4 - (upcomingBar.visible ? upcomingBar.width : 0)
                height: parent.height - 4
                clip: true
                contentHeight: upcomingColumn.height
                boundsBehavior: Flickable.StopAtBounds
                Column {
                    id: upcomingColumn
                    width: parent.width
                    Repeater {
                        model: upcomingBox.upcoming
                        delegate: Item {
                            id: row
                            required property var modelData
                            width: upcomingColumn.width
                            height: 34
                            Rectangle {
                                anchors.fill: parent
                                color: rowMouse.containsMouse ? Theme.light : "transparent"
                            }
                            Rectangle {
                                x: 4
                                y: 5
                                width: 4
                                height: parent.height - 10
                                color: window.colorOf(row.modelData)
                            }
                            Text {
                                x: 12
                                y: 3
                                width: parent.width - 14
                                elide: Text.ElideRight
                                text: row.modelData.title
                                color: Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSize
                                font.bold: true
                            }
                            Text {
                                x: 12
                                y: 17
                                width: parent.width - 14
                                elide: Text.ElideRight
                                text: {
                                    var o = row.modelData, d = o.start;
                                    var when = window.sameDay(d, window.now) ? "Today"
                                             : window.sameDay(d, window.addDays(window.now, 1)) ? "Tomorrow"
                                             : Qt.formatDate(d, "ddd, MMM d");
                                    return when + (o.allDay ? "" : ", " + window.timeText(d));
                                }
                                color: Theme.shadow
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSize
                            }
                            MouseArea {
                                id: rowMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: window.openOccurrence(row.modelData)
                            }
                        }
                    }
                }
            }
            ScrollBar95 {
                id: upcomingBar
                flickable: upcomingFlick
                x: parent.width - width - 2
                y: 2
                height: parent.height - 4
            }
        }
    }

    // the day, week or month
    Bevel {
        id: well
        anchors.top: toolbar.bottom
        anchors.topMargin: 4
        anchors.left: side.visible ? side.right : parent.left
        anchors.leftMargin: 6
        anchors.right: parent.right
        anchors.rightMargin: 6
        anchors.bottom: statusBar.top
        anchors.bottomMargin: 4
        style: "sunken"
        face: Theme.window

        MonthView {
            id: monthView
            visible: window.view === "month"
            x: 2
            y: 2
            width: parent.width - 4
            height: parent.height - 4
            app: window
        }
        TimeGridView {
            id: timeView
            visible: window.view !== "month"
            x: 2
            y: 2
            width: parent.width - 4
            height: parent.height - 4
            app: window
            dayCount: window.view === "day" ? 1 : 7
        }
    }

    // the status bar
    Item {
        id: statusBar
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 2
        x: 2
        width: parent.width - 4
        height: 20
        Bevel {
            anchors.fill: parent
            style: "thinSunken"
            Text {
                x: 6
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 12
                elide: Text.ElideRight
                text: {
                    var n = 0, seen = {};
                    for (var k in window.days)
                        window.days[k].forEach(function (o) { if (!seen[o.key]) { seen[o.key] = true; ++n; } });
                    var what = n === 0 ? "No events" : n === 1 ? "1 event" : n + " events";
                    return what + (window.view === "day" ? " on this day" : window.view === "week" ? " this week" : " shown")
                           + "   -   Double-click " + (window.view === "month" ? "a day" : "an hour") + " to add one";
                }
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSize
            }
        }
    }

    EventEditor {
        id: editor
        app: window
        popupMenu: popup
        messageBox: msgBox
    }

    Dialog95 {
        id: about
        title: "About Calendar"
        dialogWidth: 320
        dialogHeight: 150
        Text {
            x: 14
            y: 12
            width: parent.width - 28
            wrapMode: Text.WordWrap
            text: "<b>Calendar</b><br><br>Your events, and those other programs add (with win95event or "
                  + "over D-Bus as org.wayland95.Calendar), by day, week or month."
            textFormat: Text.StyledText
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSize
        }
        Button95 {
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 10
            text: "OK"
            isDefault: true
            onClicked: about.close()
        }
    }

    Menu95 { id: popup }
    MessageBox95 { id: msgBox }
}
