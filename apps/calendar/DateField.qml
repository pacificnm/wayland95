import QtQuick
import Win95Ui

// A date: typed (in the regional short format, or yyyy-MM-dd) or picked
// from a month that drops down from the ▼ button.
FocusScope {
    id: field

    property date date: new Date()
    // false while what's typed isn't a date
    readonly property bool valid: parse(edit.text) !== null
    signal edited()

    implicitWidth: 112
    implicitHeight: 21

    // the locale's short date, always with the whole year
    readonly property string format: {
        var f = Qt.locale().dateFormat(Locale.ShortFormat);
        if (f.indexOf("yyyy") < 0)
            f = f.replace("yy", "yyyy");
        return f;
    }
    function show(d) { edit.text = Qt.formatDate(d, format); }
    onDateChanged: if (!edit.input.activeFocus) show(date)
    Component.onCompleted: show(date)

    // a Date, or null
    function parse(text) {
        text = text.trim();
        var m = /^(\d{4})-(\d{1,2})-(\d{1,2})$/.exec(text);
        if (m)
            return check(+m[1], +m[2], +m[3]);
        // as it's shown (month names too)
        var shown = Date.fromLocaleDateString(Qt.locale(), text, format);
        if (shown instanceof Date && !isNaN(shown.getTime()))
            return new Date(shown.getFullYear(), shown.getMonth(), shown.getDate());
        var nums = text.split(/[^0-9]+/).filter(function (s) { return s.length > 0; });
        if (nums.length !== 3)
            return null;
        // in the order the format has them
        var order = [["d", format.indexOf("d")], ["M", format.indexOf("M")], ["y", format.indexOf("y")]]
            .sort(function (a, b) { return a[1] - b[1]; }).map(function (p) { return p[0]; });
        var parts = {};
        for (var i = 0; i < 3; ++i)
            parts[order[i]] = parseInt(nums[i], 10);
        if (parts.y < 100)
            parts.y += 2000;
        return check(parts.y, parts.M, parts.d);
    }
    function check(y, mo, d) {
        var date = new Date(y, mo - 1, d);
        return date.getFullYear() === y && date.getMonth() === mo - 1 && date.getDate() === d ? date : null;
    }
    function commit() {
        var d = parse(edit.text);
        if (d) {
            date = d;
            show(d);
            edited();
        }
    }

    TextField95 {
        id: edit
        width: parent.width - 18
        height: parent.height
        focus: true
        onAccepted: field.commit()
        Connections {
            target: edit.input
            function onActiveFocusChanged() { if (!edit.input.activeFocus) field.commit(); }
            function onTextEdited() { var d = field.parse(edit.text); if (d) { field.date = d; field.edited(); } }
        }
    }
    Item {
        id: dropButton
        anchors.right: parent.right
        width: 18
        height: parent.height
        Bevel { anchors.fill: parent; style: dropMouse.pressed ? "pressed" : "raised" }
        Mark95 {
            anchors.centerIn: parent
            text: "▼"
            font.pixelSize: 7
            color: Theme.text
        }
        MouseArea {
            id: dropMouse
            anchors.fill: parent
            onClicked: {
                if (!drop.visible)
                    picker.showDate(field.date);
                drop.visible = !drop.visible;
            }
        }
    }

    // the month, below the field (over what's under it)
    Item {
        id: drop
        visible: false
        y: field.height + 1
        z: 100
        width: picker.width + 8
        height: picker.height + 8
        Bevel { anchors.fill: parent; style: "raised" }
        MiniCalendar95 {
            id: picker
            x: 4
            y: 4
            width: 7 * 26 + 4
            markEvents: false
            selectedDate: field.date
            onDayClicked: (d) => {
                field.date = d;
                field.show(d);
                field.edited();
                drop.visible = false;
            }
        }
    }
    onActiveFocusChanged: if (!activeFocus) drop.visible = false
}
