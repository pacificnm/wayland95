import QtQuick
import Win95Ui

// The month: six weeks of days, each with as many of its events as fit
// ("+3 more" for the rest, which opens the day). Click a day to choose it,
// double-click to add an event on it; click an event to open it.
Item {
    id: month

    required property var app

    readonly property real headerHeight: 20
    readonly property real cellWidth: width / 7
    readonly property real cellHeight: (height - headerHeight) / 6
    readonly property real chipHeight: 15

    // the day names
    Row {
        Repeater {
            model: 7
            Rectangle {
                required property int index
                width: month.cellWidth
                height: month.headerHeight
                color: Theme.face
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.shadow }
                Text {
                    anchors.centerIn: parent
                    text: Qt.locale().dayName((month.app.firstDay + index) % 7, Locale.ShortFormat)
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSize
                    font.bold: true
                }
            }
        }
    }

    Grid {
        y: month.headerHeight
        columns: 7
        Repeater {
            model: 42
            Item {
                id: cell
                required property int index
                readonly property date day: month.app.addDays(month.app.rangeStart, index)
                readonly property string key: month.app.iso(day)
                readonly property bool inMonth: day.getMonth() === month.app.day.getMonth()
                readonly property bool isToday: month.app.sameDay(day, month.app.now)
                readonly property bool isSelected: month.app.sameDay(day, month.app.day)
                readonly property var events: month.app.days[key] || []
                // rows for events, below the date (the last one says "+n more"
                // when they don't all fit)
                readonly property int rows: Math.max(0, Math.floor((height - 20) / month.chipHeight))
                readonly property int shown: events.length <= rows ? events.length : Math.max(0, rows - 1)

                width: month.cellWidth
                height: month.cellHeight
                clip: true

                Rectangle {
                    anchors.fill: parent
                    color: cell.inMonth ? Theme.window : Qt.darker(Theme.window, 1.06)
                }
                // grid lines
                Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.face }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.face }

                MouseArea {
                    anchors.fill: parent
                    onClicked: month.app.day = cell.day
                    onDoubleClicked: month.app.newEvent(new Date(cell.day.getFullYear(), cell.day.getMonth(),
                                                                 cell.day.getDate(), 9), false)
                }

                // the date
                Rectangle {
                    x: parent.width - width - 4
                    y: 2
                    width: dateText.implicitWidth + 8
                    height: 16
                    color: cell.isToday ? Theme.selection : "transparent"
                    Text {
                        id: dateText
                        anchors.centerIn: parent
                        text: cell.day.getDate() === 1 ? Qt.formatDate(cell.day, "MMM d") : cell.day.getDate()
                        color: cell.isToday ? Theme.selectionText : cell.inMonth ? Theme.text : Theme.shadow
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSize
                        font.bold: cell.isToday || cell.day.getDate() === 1
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: month.app.showDay(cell.day)
                    }
                }
                // the chosen day
                Rectangle {
                    anchors.fill: parent
                    anchors.rightMargin: 1
                    anchors.bottomMargin: 1
                    visible: cell.isSelected
                    color: "transparent"
                    border.color: Theme.selection
                    border.width: 2
                }

                Column {
                    x: 2
                    y: 19
                    width: parent.width - 5
                    Repeater {
                        model: cell.events.slice(0, cell.shown)
                        delegate: Item {
                            id: chip
                            required property var modelData
                            readonly property bool bar: modelData.allDay || modelData.startsBefore || modelData.endsAfter
                            readonly property color tint: month.app.colorOf(modelData)
                            width: parent.width
                            height: month.chipHeight
                            // whole days (and several days): a colored bar
                            Rectangle {
                                visible: chip.bar
                                anchors.fill: parent
                                anchors.bottomMargin: 1
                                color: chip.tint
                            }
                            // a time: a colored square, the time and title
                            Rectangle {
                                visible: !chip.bar
                                x: 2
                                anchors.verticalCenter: parent.verticalCenter
                                width: 6
                                height: 6
                                color: chip.tint
                            }
                            Text {
                                x: chip.bar ? 3 : 11
                                width: parent.width - x - 2
                                anchors.verticalCenter: parent.verticalCenter
                                elide: Text.ElideRight
                                text: (chip.bar ? (chip.modelData.startsBefore ? "◂ " : "")
                                       : month.app.shortTime(chip.modelData.start) + " ")
                                      + chip.modelData.title
                                color: chip.bar ? "#ffffff" : Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSize
                                font.bold: chip.bar
                            }
                            MouseArea {
                                anchors.fill: parent
                                onClicked: month.app.openOccurrence(chip.modelData)
                            }
                        }
                    }
                    Text {
                        visible: cell.events.length > cell.shown
                        height: month.chipHeight
                        x: 3
                        verticalAlignment: Text.AlignVCenter
                        text: "+" + (cell.events.length - cell.shown) + " more"
                        color: Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSize
                        font.underline: moreMouse.containsMouse
                        MouseArea {
                            id: moreMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: month.app.showDay(cell.day)
                        }
                    }
                }
            }
        }
    }
}
