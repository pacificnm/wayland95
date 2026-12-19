import QtQuick

// A month at a glance: ◄ Month Year ►, the day names, and six weeks of
// days in a white sunken box; today highlighted, the chosen day framed, and
// a dot under days that have calendar events (CalendarEvents). The week
// starts on the day Control Panel > Regional Settings chooses.
//
//   MiniCalendar95 {
//       selectedDate: window.day
//       onDayClicked: (date) => window.day = date
//   }
Item {
    id: mini

    property int viewYear: new Date().getFullYear()
    property int viewMonth: new Date().getMonth()
    property var selectedDate: null      // a Date, or null
    property date today: new Date()
    property bool showNavigation: true
    property bool markEvents: true
    property real cellHeight: 20

    signal dayClicked(date date)
    signal dayDoubleClicked(date date)

    function showMonth(year, month) {
        var d = new Date(year, month, 1);
        viewYear = d.getFullYear();
        viewMonth = d.getMonth();
    }
    function showDate(date) { showMonth(date.getFullYear(), date.getMonth()); }

    // 0 = Sunday
    readonly property int firstDay: {
        var r = Wayland95Settings.region;
        if (r.firstDayOfWeek >= 0)
            return r.firstDayOfWeek % 7;
        return Qt.locale(r.date || r.time || r.region || Qt.locale().name).firstDayOfWeek % 7;
    }
    readonly property date gridStart: {
        var first = new Date(viewYear, viewMonth, 1);
        var offset = (first.getDay() - firstDay + 7) % 7;
        return new Date(viewYear, viewMonth, 1 - offset);
    }
    function iso(d) { return Qt.formatDate(d, "yyyy-MM-dd"); }
    readonly property var eventDays: {
        if (!markEvents)
            return ({});
        CalendarEvents.revision; // (again on a change)
        var end = new Date(gridStart.getFullYear(), gridStart.getMonth(), gridStart.getDate() + 41);
        return CalendarEvents.byDay(iso(gridStart), iso(end));
    }

    implicitWidth: 7 * 30 + 4
    implicitHeight: (showNavigation ? nav.height + 6 : 0) + monthBox.height

    Item {
        id: nav
        visible: mini.showNavigation
        width: parent.width
        height: 22
        Button95 {
            width: 24
            height: 22
            implicitWidth: 24
            text: "◄"
            onClicked: mini.showMonth(mini.viewYear, mini.viewMonth - 1)
        }
        Text {
            anchors.centerIn: parent
            text: Qt.formatDate(new Date(mini.viewYear, mini.viewMonth, 1), "MMMM yyyy")
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSize
            font.bold: true
        }
        Button95 {
            anchors.right: parent.right
            width: 24
            height: 22
            implicitWidth: 24
            text: "►"
            onClicked: mini.showMonth(mini.viewYear, mini.viewMonth + 1)
        }
    }

    Bevel {
        id: monthBox
        y: mini.showNavigation ? nav.height + 6 : 0
        width: parent.width
        height: 7 * mini.cellHeight + 6
        style: "sunken"
        face: Theme.window

        readonly property real cellWidth: (width - 4) / 7

        Row {
            x: 2
            y: 3
            Repeater {
                model: 7
                Text {
                    required property int index
                    width: monthBox.cellWidth
                    horizontalAlignment: Text.AlignHCenter
                    text: Qt.locale().dayName((mini.firstDay + index) % 7, Locale.ShortFormat).substring(0, 2)
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSize
                    font.bold: true
                }
            }
        }
        Rectangle { x: 4; y: mini.cellHeight - 1; width: parent.width - 8; height: 1; color: Theme.shadow }

        Grid {
            x: 2
            y: mini.cellHeight + 2
            columns: 7
            Repeater {
                model: 42
                Item {
                    id: cell
                    required property int index
                    readonly property date day: new Date(mini.gridStart.getFullYear(), mini.gridStart.getMonth(),
                                                         mini.gridStart.getDate() + index)
                    readonly property bool inMonth: day.getMonth() === mini.viewMonth
                    function same(a, b) {
                        return a && b && a.getFullYear() === b.getFullYear() && a.getMonth() === b.getMonth()
                               && a.getDate() === b.getDate();
                    }
                    readonly property bool isToday: same(day, mini.today)
                    readonly property bool isSelected: same(day, mini.selectedDate)
                    readonly property bool hasEvents: !!mini.eventDays && mini.eventDays[mini.iso(day)] !== undefined
                    width: monthBox.cellWidth
                    height: mini.cellHeight
                    Rectangle {
                        anchors.centerIn: parent
                        width: 24
                        height: mini.cellHeight - 3
                        visible: cell.isToday
                        color: Theme.selection
                    }
                    Rectangle {
                        anchors.centerIn: parent
                        width: 26
                        height: mini.cellHeight - 1
                        visible: cell.isSelected && !cell.isToday
                        color: "transparent"
                        border.color: Theme.selection
                        border.width: 1
                    }
                    Text {
                        anchors.centerIn: parent
                        anchors.verticalCenterOffset: cell.hasEvents ? -1 : 0
                        text: cell.day.getDate()
                        color: cell.isToday ? Theme.selectionText : cell.inMonth ? Theme.text : Theme.shadow
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSize
                        font.bold: cell.hasEvents
                    }
                    Rectangle {
                        visible: cell.hasEvents
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 2
                        width: 3
                        height: 3
                        color: cell.isToday ? Theme.selectionText : "#c00000"
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: mini.dayClicked(cell.day)
                        onDoubleClicked: mini.dayDoubleClicked(cell.day)
                    }
                }
            }
        }
    }
}
