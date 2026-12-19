import QtQuick
import Win95Ui

// New Event / an event's properties: what, where, when (or all day), how it
// repeats (every N days, weeks on chosen days, months or years; until a
// date or N times), a reminder, a color and notes. A repeating event's
// changes apply to every time it happens; Delete asks whether to take out
// just the one that was clicked, or all of them.
Dialog95 {
    id: editor

    required property var app
    property Menu95 popupMenu
    property MessageBox95 messageBox

    property string eventId: ""          // "" for a new one
    property string occurrenceDate: ""   // the one clicked (yyyy-MM-dd)
    property bool recurringEvent: false  // (as it was opened)
    property string source: ""
    property string link: ""

    title: eventId ? "Event Properties" : "New Event"
    dialogWidth: 452
    dialogHeight: 500

    readonly property var repeatKeys: ["none", "daily", "weekly", "monthly", "yearly"]
    readonly property var repeatUnits: ["", "day(s)", "week(s)", "month(s)", "year(s)"]
    property var reminderValues: [-1, 0, 5, 10, 15, 30, 60, 120, 1440, 2880, 10080]
    function reminderLabel(m) {
        if (m < 0) return "None";
        if (m === 0) return "At the start";
        if (m % 10080 === 0) return (m / 10080) + (m === 10080 ? " week" : " weeks") + " before";
        if (m % 1440 === 0) return (m / 1440) + (m === 1440 ? " day" : " days") + " before";
        if (m % 60 === 0) return (m / 60) + (m === 60 ? " hour" : " hours") + " before";
        return m + " minutes before";
    }
    readonly property var colorKeys: ["", "blue", "green", "red", "orange", "purple", "teal", "gray"]
    readonly property var colorLabels: ["Automatic", "Blue", "Green", "Red", "Orange", "Purple", "Teal", "Gray"]

    // ------------------------------------------------------------ opening

    function isoWeekday(d) { return d.getDay() || 7; }

    function fill(ev) {
        titleField.text = ev.title || "";
        locationField.text = ev.location || "";
        notesEdit.text = ev.notes || "";
        allDayBox.checked = !!ev.allDay;
        startDate.date = ev.start;
        startTime.text = app.timeText(ev.start);
        endDate.date = ev.end;
        endTime.text = app.timeText(ev.end);
        var r = repeatKeys.indexOf(ev.repeat || "none");
        repeatCombo.currentIndex = r < 0 ? 0 : r;
        everySpin.setValue(ev.interval || 1);
        weekdays = (ev.weekdays && ev.weekdays.length) ? ev.weekdays.slice() : [isoWeekday(ev.start)];
        untilDate.date = ev.until ? new Date(ev.until + "T00:00:00") : app.addDays(ev.start, 30);
        countSpin.setValue(ev.count > 0 ? ev.count : 10);
        endsMode = ev.until ? 1 : ev.count > 0 ? 2 : 0;
        var rem = ev.reminder === undefined ? -1 : ev.reminder;
        var values = [-1, 0, 5, 10, 15, 30, 60, 120, 1440, 2880, 10080];
        if (values.indexOf(rem) < 0)
            values.push(rem);
        reminderValues = values;
        reminderCombo.currentIndex = values.indexOf(rem);
        var c = colorKeys.indexOf(ev.color || "");
        colorCombo.currentIndex = c < 0 ? 0 : c;
        source = ev.source || "";
        link = ev.link || "";
    }

    function openNew(start, allDay) {
        eventId = "";
        occurrenceDate = "";
        recurringEvent = false;
        fill({
            start: start,
            end: allDay ? start : new Date(start.getTime() + 60 * 60 * 1000),
            allDay: allDay,
            repeat: "none",
            reminder: -1,
        });
        show();
        titleField.forceActiveFocus();
    }

    function openOccurrence(o) {
        var ev = CalendarEvents.event(o.id);
        if (!ev.id)
            return;
        eventId = ev.id;
        occurrenceDate = o.date;
        recurringEvent = ev.repeat !== "none";
        fill(ev);
        show();
        titleField.forceActiveFocus();
    }

    // ------------------------------------------------------------ saving

    property var weekdays: []
    property int endsMode: 0 // 0 never, 1 on a date, 2 after N times

    // minutes since midnight, or -1
    function parseTime(text) {
        var m = /^\s*(\d{1,2})(?:\s*[:.]\s*(\d{2}))?\s*([ap])?\.?\s*m?\.?\s*$/i.exec(text);
        if (!m)
            return -1;
        var h = parseInt(m[1], 10), min = m[2] ? parseInt(m[2], 10) : 0;
        if (m[3]) {
            if (h < 1 || h > 12)
                return -1;
            h = h % 12 + (m[3].toLowerCase() === "p" ? 12 : 0);
        }
        if (h > 23 || min > 59)
            return -1;
        return h * 60 + min;
    }
    function two(n) { return (n < 10 ? "0" : "") + n; }
    function stamp(date, minutes) {
        return app.iso(date) + "T" + two(Math.floor(minutes / 60)) + ":" + two(minutes % 60);
    }

    function complain(text, then) {
        messageBox.show(title, text, "warning", ["OK"], then || null);
    }

    function accept() {
        if (!titleField.text.trim()) {
            complain("Type a title for the event.", function () { titleField.forceActiveFocus(); });
            return;
        }
        if (!startDate.valid || !endDate.valid) {
            complain("Type the dates as " + Qt.formatDate(new Date(2027, 2, 31), startDate.format) + ".");
            return;
        }
        var fields = {
            title: titleField.text.trim(),
            location: locationField.text.trim(),
            notes: notesEdit.text,
            allDay: allDayBox.checked,
            reminder: reminderValues[reminderCombo.currentIndex],
            color: colorKeys[colorCombo.currentIndex],
            repeat: repeatKeys[repeatCombo.currentIndex],
            interval: everySpin.value,
            weekdays: weekdays,
            until: endsMode === 1 ? app.iso(untilDate.date) : "",
            count: endsMode === 2 ? countSpin.value : 0,
        };
        if (allDayBox.checked) {
            fields.start = app.iso(startDate.date);
            fields.end = app.iso(endDate.date);
        } else {
            var s = parseTime(startTime.text), e = parseTime(endTime.text);
            if (s < 0 || e < 0) {
                complain("Type the times as " + app.timeText(new Date(2027, 0, 1, 9, 30)) + ".",
                         function () { (s < 0 ? startTime : endTime).forceActiveFocus(); });
                return;
            }
            fields.start = stamp(startDate.date, s);
            fields.end = stamp(endDate.date, e);
        }
        if (fields.end < fields.start) {
            complain("The event ends before it starts.");
            return;
        }
        if (fields.repeat === "weekly" && weekdays.length === 0) {
            complain("Choose the days of the week it repeats on.");
            return;
        }
        var ok = eventId ? CalendarEvents.update(eventId, fields) : CalendarEvents.add(fields) !== "";
        if (!ok) {
            complain(CalendarEvents.lastError || "The event couldn't be saved.");
            return;
        }
        // the new one's day, so it's seen
        if (!eventId)
            app.day = startDate.date;
        close();
    }

    function askDelete() {
        var name = "\"" + titleField.text.trim() + "\"";
        if (recurringEvent) {
            var when = Qt.formatDate(new Date(occurrenceDate + "T00:00:00"), "dddd, MMMM d");
            messageBox.show("Delete Event", name + " repeats.\n\nDelete only the one on " + when
                            + ", or every one?", "question", ["This One", "All", "Cancel"], function (i) {
                                if (i === 0)
                                    CalendarEvents.removeOccurrence(editor.eventId, editor.occurrenceDate);
                                else if (i === 1)
                                    CalendarEvents.remove(editor.eventId);
                                if (i < 2)
                                    editor.close();
                            });
        } else {
            messageBox.show("Delete Event", "Delete " + name + "?", "question", ["Yes", "No"], function (i) {
                if (i === 0) {
                    CalendarEvents.remove(editor.eventId);
                    editor.close();
                }
            });
        }
    }

    function openLink() {
        var url = link;
        if (url.charAt(0) === "/")
            url = "file://" + url;
        Qt.openUrlExternally(url);
    }


    // ------------------------------------------------------------ layout

    component Label: Text {
        width: 64
        height: 21
        verticalAlignment: Text.AlignVCenter
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
    }

    Column {
        x: 12
        y: 12
        width: parent.width - 24
        spacing: 7

        Row {
            Label { text: "Title:" }
            TextField95 { id: titleField; width: 364; onAccepted: editor.accept() }
        }
        Row {
            Label { text: "Location:" }
            TextField95 { id: locationField; width: 364; onAccepted: editor.accept() }
        }
        Row {
            Item { width: 64; height: 18 }
            CheckBox95 { id: allDayBox; text: "<u>A</u>ll day"; onToggled: (on) => { if (on && endDate.date < startDate.date) endDate.date = startDate.date; } }
        }
        Row {
            z: 3
            spacing: 6
            Label { text: "Starts:" }
            DateField {
                id: startDate
                // the end moves with the start
                property date previous
                onDateChanged: {
                    if (previous && previous.getTime && endDate.date) {
                        var shift = Math.round((date - previous) / 86400000);
                        if (shift)
                            endDate.date = editor.app.addDays(endDate.date, shift);
                    }
                    previous = date;
                }
            }
            TextField95 { id: startTime; width: 76; visible: !allDayBox.checked; onAccepted: editor.accept() }
        }
        Row {
            z: 2
            spacing: 6
            Label { text: "Ends:" }
            DateField { id: endDate }
            TextField95 { id: endTime; width: 76; visible: !allDayBox.checked; onAccepted: editor.accept() }
        }

        Rectangle { width: parent.width; height: 1; color: Theme.shadow }

        Row {
            spacing: 6
            Label { text: "Repeat:" }
            ComboBox95 {
                id: repeatCombo
                width: 110
                model: ["Never", "Daily", "Weekly", "Monthly", "Yearly"]
                popupMenu: editor.popupMenu
            }
            Text {
                visible: repeatCombo.currentIndex > 0
                height: 21
                verticalAlignment: Text.AlignVCenter
                text: "every"
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSize
            }
            SpinBox95 { id: everySpin; visible: repeatCombo.currentIndex > 0; width: 52; from: 1; to: 999; value: 1 }
            Text {
                visible: repeatCombo.currentIndex > 0
                height: 21
                verticalAlignment: Text.AlignVCenter
                text: editor.repeatUnits[repeatCombo.currentIndex]
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSize
            }
        }
        Row {
            visible: repeatCombo.currentIndex === 2
            spacing: 4
            Label { text: "On:" }
            Repeater {
                model: 7
                CheckBox95 {
                    required property int index
                    // in the week's order (Regional Settings), as 1 Monday .. 7 Sunday
                    readonly property int jsDay: (editor.app.firstDay + index) % 7
                    readonly property int isoDay: jsDay || 7
                    text: Qt.locale().dayName(jsDay, Locale.ShortFormat).substring(0, 2)
                    checked: editor.weekdays.indexOf(isoDay) >= 0
                    onToggled: (on) => {
                        var days = editor.weekdays.filter(function (d) { return d !== isoDay; });
                        if (on)
                            days.push(isoDay);
                        editor.weekdays = days.sort();
                    }
                }
            }
        }
        Row {
            z: 1
            visible: repeatCombo.currentIndex > 0
            spacing: 6
            Label { text: "Until:" }
            RadioButton95 {
                text: "Forever"
                height: 21
                checked: editor.endsMode === 0
                onClicked: editor.endsMode = 0
            }
            RadioButton95 {
                text: "Until"
                height: 21
                checked: editor.endsMode === 1
                onClicked: editor.endsMode = 1
            }
            DateField { id: untilDate; enabled: editor.endsMode === 1; opacity: enabled ? 1 : 0.5 }
            RadioButton95 {
                text: "For"
                height: 21
                checked: editor.endsMode === 2
                onClicked: editor.endsMode = 2
            }
            SpinBox95 { id: countSpin; width: 48; from: 1; to: 999; value: 10; enabled: editor.endsMode === 2; opacity: enabled ? 1 : 0.5 }
        }

        Rectangle { width: parent.width; height: 1; color: Theme.shadow }

        Row {
            spacing: 6
            Label { text: "Reminder:" }
            ComboBox95 {
                id: reminderCombo
                width: 140
                model: editor.reminderValues.map(editor.reminderLabel)
                popupMenu: editor.popupMenu
            }
            Item { width: 10; height: 1 }
            Text {
                height: 21
                verticalAlignment: Text.AlignVCenter
                text: "Color:"
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSize
            }
            ComboBox95 {
                id: colorCombo
                width: 100
                model: editor.colorLabels
                popupMenu: editor.popupMenu
            }
            Rectangle {
                width: 14
                height: 14
                anchors.verticalCenter: parent.verticalCenter
                border.color: Theme.dark
                color: editor.app.colorOf({ color: editor.colorKeys[colorCombo.currentIndex], source: editor.source })
            }
        }
        Row {
            Label { text: "Notes:"; verticalAlignment: Text.AlignTop }
            Bevel {
                width: 364
                height: 74
                style: "sunken"
                face: Theme.window
                Flickable {
                    id: notesFlick
                    x: 3
                    y: 2
                    width: parent.width - 6
                    height: parent.height - 4
                    clip: true
                    contentHeight: notesEdit.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    TextEdit {
                        id: notesEdit
                        width: notesFlick.width
                        wrapMode: TextEdit.Wrap
                        selectByMouse: true
                        color: Theme.text
                        selectionColor: Theme.selection
                        selectedTextColor: Theme.selectionText
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSize
                        onCursorRectangleChanged: {
                            if (cursorRectangle.y < notesFlick.contentY)
                                notesFlick.contentY = cursorRectangle.y;
                            else if (cursorRectangle.y + cursorRectangle.height > notesFlick.contentY + notesFlick.height)
                                notesFlick.contentY = cursorRectangle.y + cursorRectangle.height - notesFlick.height;
                        }
                    }
                }
            }
        }
        Text {
            width: parent.width
            visible: text.length > 0
            wrapMode: Text.WordWrap
            text: {
                var lines = [];
                if (editor.source)
                    lines.push("Added by " + editor.source + ".");
                if (editor.recurringEvent)
                    lines.push("This event repeats: changes apply to every time it happens.");
                return lines.join(" ");
            }
            color: Theme.shadow
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSize
        }
    }

    Row {
        x: 12
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 10
        visible: editor.eventId !== ""
        spacing: 6
        Button95 { text: "<u>D</u>elete"; onClicked: editor.askDelete() }
        Button95 { text: "<u>O</u>pen"; visible: editor.link !== ""; onClicked: editor.openLink() }
    }
    Row {
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 10
        spacing: 6
        Button95 { text: "OK"; isDefault: true; onClicked: editor.accept() }
        Button95 { text: "Cancel"; onClicked: editor.close() }
    }
}
