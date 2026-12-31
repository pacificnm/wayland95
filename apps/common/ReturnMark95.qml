import QtQuick

// A square skin's sign of the button Enter presses: a small return arrow at
// its right end, as NeXTSTEP's (in place of Windows 95's black frame). Only
// where the button's words leave room for it.
Pixels95 {
    property bool shown: false
    property real room: 0 // beside the words

    visible: Theme.square && shown && room >= width + 8
    anchors.right: parent.right
    anchors.rightMargin: 5
    anchors.verticalCenter: parent.verticalCenter
    rows: [
        "          ####",
        "    ##    #  W",
        "   #dd    #  W",
        "  #d d#####  W",
        " #d          W",
        "#d           W",
        " #           W",
        "  #  WWWWWWWWW",
        "   # W        ",
        "    #W        ",
    ]
}
