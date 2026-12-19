import QtQuick
import Win95Ui

// A day or a week by the hour: a column for each day, whole-day events in
// a strip at the top, timed ones as blocks at their hours (side by side
// where they overlap). Double-click an hour to add an event then; click an
// event to open it; click a day's heading to show just that day.
Item {
    id: grid

    required property var app
    property int dayCount: 7

    readonly property real gutter: 54
    readonly property real hourHeight: 42
    readonly property real columnWidth: (width - gutter - (vbar.visible ? vbar.width : 0)) / dayCount
    readonly property var columns: {
        var list = [];
        for (var i = 0; i < dayCount; ++i) {
            var d = app.addDays(app.rangeStart, i);
            var key = app.iso(d);
            var all = app.days[key] || [];
            list.push({
                date: d,
                key: key,
                allDay: all.filter(function (o) { return o.allDay; }),
                timed: layoutDay(all.filter(function (o) { return !o.allDay; })),
            });
        }
        return list;
    }
    readonly property int allDayRows: {
        var n = 0;
        for (var i = 0; i < columns.length; ++i)
            n = Math.max(n, columns[i].allDay.length);
        return n;
    }
    readonly property int allDayShown: Math.min(allDayRows, 4)

    // side by side where they overlap: [{ o, top, bottom (minutes), lane, lanes }]
    function layoutDay(list) {
        var items = list.map(function (o) {
            return { o: o, top: o.dayStart, bottom: Math.max(o.dayEnd, o.dayStart + 20), lane: 0, lanes: 1 };
        });
        items.sort(function (a, b) { return a.top - b.top || (b.bottom - b.top) - (a.bottom - a.top); });
        var cluster = [], laneEnds = [], clusterEnd = -1;
        function finish() {
            cluster.forEach(function (it) { it.lanes = laneEnds.length; });
            cluster = [];
            laneEnds = [];
        }
        items.forEach(function (it) {
            if (it.top >= clusterEnd)
                finish();
            var lane = 0;
            while (lane < laneEnds.length && laneEnds[lane] > it.top)
                ++lane;
            laneEnds[lane] = it.bottom;
            it.lane = lane;
            cluster.push(it);
            clusterEnd = Math.max(clusterEnd, it.bottom);
        });
        finish();
        return items;
    }

    function hourLabel(h) {
        if (app.hours24)
            return (h < 10 ? "0" : "") + h + ":00";
        return (h % 12 || 12) + (h < 12 ? " AM" : " PM");
    }

    // to the morning, or the first event if it's earlier
    function scrollToStart() {
        var first = 8 * 60;
        for (var i = 0; i < columns.length; ++i)
            columns[i].timed.forEach(function (it) { first = Math.min(first, it.top); });
        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height,
                                               first / 60 * hourHeight - hourHeight / 2));
    }
    Component.onCompleted: Qt.callLater(scrollToStart)
    onVisibleChanged: if (visible) Qt.callLater(scrollToStart)
    onDayCountChanged: Qt.callLater(scrollToStart)

    // ---------------------------------------------------------- headings
    Rectangle {
        id: header
        width: parent.width
        height: 36
        color: Theme.face
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.shadow }
        Repeater {
            model: grid.columns
            delegate: Item {
                id: head
                required property var modelData
                required property int index
                readonly property bool isToday: grid.app.sameDay(modelData.date, grid.app.now)
                x: grid.gutter + index * grid.columnWidth
                width: grid.columnWidth
                height: header.height
                Rectangle { width: 1; height: parent.height; color: Theme.shadow }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 2
                    text: Qt.formatDate(head.modelData.date, grid.dayCount === 1 ? "dddd" : "ddd")
                    color: head.isToday ? Theme.selection : Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSize
                    font.bold: head.isToday
                }
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 16
                    width: dayNumber.implicitWidth + 10
                    height: 18
                    color: head.isToday ? Theme.selection : "transparent"
                    Text {
                        id: dayNumber
                        anchors.centerIn: parent
                        text: head.modelData.date.getDate()
                        color: head.isToday ? Theme.selectionText : Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        font.bold: true
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: grid.dayCount > 1
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: grid.app.showDay(head.modelData.date)
                }
            }
        }
    }

    // ---------------------------------------------------------- whole days
    Rectangle {
        id: allDayStrip
        anchors.top: header.bottom
        width: parent.width
        height: Math.max(1, grid.allDayShown) * 17 + 6 + (grid.allDayRows > grid.allDayShown ? 14 : 0)
        color: Theme.window
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.shadow }
        Text {
            x: 4
            y: 4
            text: "All day"
            color: Theme.shadow
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSize
        }
        Repeater {
            model: grid.columns
            delegate: Item {
                id: dayStrip
                required property var modelData
                required property int index
                x: grid.gutter + index * grid.columnWidth
                width: grid.columnWidth
                height: allDayStrip.height
                Rectangle { width: 1; height: parent.height; color: Theme.face }
                MouseArea {
                    anchors.fill: parent
                    onDoubleClicked: grid.app.newEvent(dayStrip.modelData.date, true)
                }
                Column {
                    x: 3
                    y: 3
                    width: parent.width - 6
                    spacing: 1
                    Repeater {
                        model: dayStrip.modelData.allDay.slice(0, grid.allDayShown)
                        delegate: Rectangle {
                            id: bar
                            required property var modelData
                            width: parent.width
                            height: 16
                            color: grid.app.colorOf(modelData)
                            Text {
                                x: 4
                                width: parent.width - 8
                                anchors.verticalCenter: parent.verticalCenter
                                elide: Text.ElideRight
                                text: (bar.modelData.startsBefore ? "◂ " : "") + bar.modelData.title
                                      + (bar.modelData.endsAfter ? " ▸" : "")
                                color: "#ffffff"
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSize
                                font.bold: true
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: grid.app.openOccurrence(bar.modelData)
                            }
                        }
                    }
                    Text {
                        visible: dayStrip.modelData.allDay.length > grid.allDayShown
                        text: "+" + (dayStrip.modelData.allDay.length - grid.allDayShown) + " more"
                        color: Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSize
                        MouseArea { anchors.fill: parent; onClicked: grid.app.showDay(dayStrip.modelData.date) }
                    }
                }
            }
        }
    }

    // ---------------------------------------------------------- the hours
    Flickable {
        id: flick
        anchors.top: allDayStrip.bottom
        anchors.bottom: parent.bottom
        width: parent.width - (vbar.visible ? vbar.width : 0)
        clip: true
        contentHeight: 24 * grid.hourHeight
        boundsBehavior: Flickable.StopAtBounds
        interactive: false

        WheelHandler {
            onWheel: (event) => vbar.scrollBy(-event.angleDelta.y / 120 * grid.hourHeight)
        }

        // the hour lines and labels
        Repeater {
            model: 24
            Item {
                required property int index
                y: index * grid.hourHeight
                width: flick.width
                height: grid.hourHeight
                Rectangle { x: grid.gutter - 6; width: parent.width; height: 1; color: Theme.face; visible: parent.index > 0 }
                // the half hour
                Rectangle {
                    x: grid.gutter
                    y: grid.hourHeight / 2
                    width: parent.width
                    height: 1
                    color: Qt.lighter(Theme.face, 1.12)
                }
                Text {
                    x: 4
                    y: 2
                    width: grid.gutter - 12
                    horizontalAlignment: Text.AlignRight
                    text: grid.hourLabel(parent.index)
                    color: Theme.shadow
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSize
                }
            }
        }

        Repeater {
            model: grid.columns
            delegate: Item {
                id: column
                required property var modelData
                required property int index
                readonly property bool isToday: grid.app.sameDay(modelData.date, grid.app.now)
                x: grid.gutter + index * grid.columnWidth
                width: grid.columnWidth
                height: flick.contentHeight
                Rectangle { width: 1; height: parent.height; color: Theme.shadow }
                Rectangle {
                    anchors.fill: parent
                    anchors.leftMargin: 1
                    visible: column.isToday && grid.dayCount > 1
                    color: Theme.selection
                    opacity: 0.05
                }

                // double-click: a new event at that half hour
                MouseArea {
                    anchors.fill: parent
                    onDoubleClicked: (mouse) => {
                        var minutes = Math.floor(mouse.y / grid.hourHeight * 2) * 30;
                        var d = column.modelData.date;
                        grid.app.newEvent(new Date(d.getFullYear(), d.getMonth(), d.getDate(), 0, minutes), false);
                    }
                }

                Repeater {
                    model: column.modelData.timed
                    delegate: Rectangle {
                        id: block
                        required property var modelData
                        readonly property var o: modelData.o
                        readonly property real laneWidth: (column.width - 6) / modelData.lanes
                        x: 2 + modelData.lane * laneWidth
                        y: modelData.top / 60 * grid.hourHeight + 1
                        width: laneWidth - 2
                        height: Math.max(16, (modelData.bottom - modelData.top) / 60 * grid.hourHeight - 2)
                        color: grid.app.colorOf(o)
                        border.color: Qt.darker(color, 1.5)
                        border.width: 1
                        clip: true
                        Column {
                            x: 4
                            y: 2
                            width: parent.width - 8
                            Text {
                                width: parent.width
                                elide: Text.ElideRight
                                text: block.o.title
                                color: "#ffffff"
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSize
                                font.bold: true
                            }
                            Text {
                                width: parent.width
                                visible: block.height > 30
                                elide: Text.ElideRight
                                text: grid.app.timeText(block.o.start) + " - " + grid.app.timeText(block.o.end)
                                      + (block.o.location ? ", " + block.o.location : "")
                                color: "#ffffff"
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSize
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: grid.app.openOccurrence(block.o)
                        }
                    }
                }

                // now
                Rectangle {
                    visible: column.isToday
                    y: (grid.app.now.getHours() * 60 + grid.app.now.getMinutes()) / 60 * grid.hourHeight
                    width: parent.width
                    height: 2
                    color: "#c00000"
                    Rectangle { x: -3; y: -2; width: 6; height: 6; radius: 3; color: "#c00000" }
                }
            }
        }
    }
    ScrollBar95 {
        id: vbar
        flickable: flick
        anchors.right: parent.right
        anchors.top: flick.top
        anchors.bottom: parent.bottom
        stepSize: grid.hourHeight / 2
    }
}
