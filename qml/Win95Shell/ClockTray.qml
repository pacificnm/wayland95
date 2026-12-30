import QtQuick
import Win95Ui as Ui
import Win95Shell

// The taskbar clock. Hover for the date; click for a month calendar with
// the chosen day's events (the desktop calendar: CalendarEvents); Open
// Calendar (or double-clicking a day) opens the whole Calendar program;
// double-click the clock for Control Panel > Date/Time.
TrayIcon {
    id: clockTray

    property date now: new Date()
    // the day whose events the pop-up lists
    property date chosenDay: new Date()
    readonly property string timeFormat: Ui.Wayland95Settings.clock24Hour ? "HH:mm" : "h:mm ap"

    function goToday() {
        now = new Date();
        chosenDay = now;
        month.showDate(now);
    }
    function iso(d) { return Qt.formatDate(d, "yyyy-MM-dd"); }
    // the Calendar program, on a day (day view) or as it opens
    function openCalendar(day) {
        clockTray.closePopup();
        Launcher.launch("win95calendar", day ? ["--date", iso(day), "--view", "day"] : ["--date", iso(chosenDay)]);
    }
    // the chosen day's events
    readonly property var dayEvents: {
        Ui.CalendarEvents.revision; // (again on a change)
        return popupOpen ? (Ui.CalendarEvents.byDay(iso(chosenDay), iso(chosenDay))[iso(chosenDay)] || []) : [];
    }
    readonly property int listRows: 4
    readonly property var palette: ({
        blue: "#000080", green: "#008000", red: "#c00000", orange: "#c06000",
        purple: "#800080", teal: "#008080", gray: "#808080"
    })
    function colorOf(o) {
        var c = o.color || "";
        return c.charAt(0) === "#" ? c : (palette[c] || (o.source ? palette.teal : palette.blue));
    }

    width: timeMetrics.advanceWidth + 12
    toolTip: Qt.formatDate(now, "dddd, MMMM d, yyyy")
    // (wide enough for its buttons, whose words are wider in some skins)
    popupWidth: Math.max(280, buttons.implicitWidth + 20)
    popupHeight: 380

    TextMetrics {
        id: timeMetrics
        font.family: Ui.Theme.clockFamily
        font.pixelSize: Theme.fontSize
        // a wide time, so the clock doesn't change width every minute
        text: Qt.formatTime(new Date(2000, 0, 1, 12, 58), clockTray.timeFormat)
    }

    icon: Component {
        Text {
            color: Theme.ink
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: Qt.formatTime(clockTray.now, clockTray.timeFormat)
            font.family: Ui.Theme.clockFamily
            font.pixelSize: Theme.fontSize
        }
    }

    // wakes when the minute turns; every second only while the pop-up (with
    // its seconds) is open
    function untilNextTick() {
        return popupOpen ? 1000 - (Date.now() % 1000) : 60000 - (Date.now() % 60000) + 10;
    }
    Timer {
        id: tick
        interval: clockTray.untilNextTick()
        running: true
        repeat: true
        onTriggered: { clockTray.now = new Date(); interval = clockTray.untilNextTick(); }
    }
    onPopupOpenChanged: { now = new Date(); tick.interval = untilNextTick(); tick.restart(); }
    // the time zone changed (Control Panel > Date/Time): the new time at once
    Connections {
        target: Ui.TimeZones
        function onCurrentChanged() { clockTray.now = new Date(); tick.interval = clockTray.untilNextTick(); tick.restart(); }
    }

    onPopupOpened: goToday()
    onDoubleClicked: Launcher.launch("win95control", ["--applet", "datetime"])

    // ------------------------------------------------------------ pop-up
    Text {
        color: Theme.ink
        x: 10
        y: 10
        text: Qt.formatDate(clockTray.now, "dddd, MMMM d, yyyy")
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
        font.bold: true
    }
    Text {
        color: Theme.ink
        x: 10
        y: 28
        text: Qt.formatTime(clockTray.now, Ui.Wayland95Settings.clock24Hour ? "HH:mm:ss" : "h:mm:ss ap")
        font.family: Theme.fontFamily
        font.pixelSize: 20
    }

    // the month (◄ ► to go back and forth); a dot under days with events;
    // click a day for its events below, double-click to open it in Calendar
    Ui.MiniCalendar95 {
        id: month
        x: 10
        y: 62
        width: parent.width - 20
        today: clockTray.now
        selectedDate: clockTray.chosenDay
        onDayClicked: (d) => { clockTray.chosenDay = d; }
        onDayDoubleClicked: (d) => clockTray.openCalendar(d)
    }

    // the chosen day's events
    Text {
        id: listTitle
        color: Theme.ink
        x: 10
        y: month.y + month.height + 8
        text: clockTray.chosenDay.toDateString() === clockTray.now.toDateString() ? "Today"
              : Qt.formatDate(clockTray.chosenDay, "dddd, MMMM d")
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
        font.bold: true
    }
    Column {
        x: 10
        y: listTitle.y + listTitle.height + 3
        width: parent.width - 20
        Text {
            visible: clockTray.dayEvents.length === 0
            height: 16
            text: "No events."
            color: Theme.shadow
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSize
        }
        Repeater {
            model: clockTray.dayEvents.slice(0, clockTray.dayEvents.length > clockTray.listRows
                                             ? clockTray.listRows - 1 : clockTray.listRows)
            delegate: Item {
                id: row
                required property var modelData
                width: parent.width
                height: 16
                Rectangle {
                    anchors.fill: parent
                    color: rowMouse.containsMouse ? Ui.Theme.selection : "transparent"
                }
                Rectangle {
                    x: 2
                    anchors.verticalCenter: parent.verticalCenter
                    width: 7
                    height: 7
                    color: clockTray.colorOf(row.modelData)
                }
                Text {
                    id: rowTime
                    x: 14
                    width: 62
                    anchors.verticalCenter: parent.verticalCenter
                    text: row.modelData.allDay || row.modelData.startsBefore ? "All day"
                          : Qt.formatTime(row.modelData.start, Ui.Wayland95Settings.clock24Hour ? "HH:mm" : "h:mm ap")
                    color: rowMouse.containsMouse ? Theme.selectionText : Theme.shadow
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSize
                }
                Text {
                    x: rowTime.x + rowTime.width
                    width: parent.width - x - 2
                    anchors.verticalCenter: parent.verticalCenter
                    elide: Text.ElideRight
                    text: row.modelData.title
                    color: rowMouse.containsMouse ? Theme.selectionText : Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSize
                }
                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: clockTray.openCalendar(clockTray.chosenDay)
                }
            }
        }
        Text {
            visible: clockTray.dayEvents.length > clockTray.listRows
            height: 16
            text: "and " + (clockTray.dayEvents.length - clockTray.listRows + 1) + " more..."
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSize
            font.underline: moreMouse.containsMouse
            MouseArea {
                id: moreMouse
                anchors.fill: parent
                hoverEnabled: true
                onClicked: clockTray.openCalendar(clockTray.chosenDay)
            }
        }
    }

    Row {
        id: buttons
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 10
        spacing: 6
        Ui.Button95 {
            text: "<u>T</u>oday"
            onClicked: clockTray.goToday()
        }
        Ui.Button95 {
            text: "<u>O</u>pen Calendar"
            onClicked: clockTray.openCalendar(null)
        }
        Ui.Button95 {
            text: "<u>D</u>ate/Time..."
            onClicked: {
                clockTray.closePopup();
                Launcher.launch("win95control", ["--applet", "datetime"]);
            }
        }
    }
}
