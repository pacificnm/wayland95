import QtQuick
import Win95Ui

// ProgressBar: how far along something is, from Min to Max, in the desktop's
// look (Win95's blocks, or the skin's bar). Busy: blocks sweep across while
// how far along isn't known. ShowPercent writes "42%" after it. With a
// DataField it shows a number field.
//
//   progress1.value = done;  progress1.max = files.length
//   progress1.percent  0-100    progress1.busy = true
AppElement {
    id: progress

    property real min: 0
    property real max: 100
    property real value: 0
    property bool busy: false
    property bool showPercent: false

    resetProperties: ["value", "busy"]

    readonly property real shownValue: {
        var v = Number(bound ? fieldValue : value);
        return isNaN(v) ? min : v;
    }
    // (a Max that isn't above Min: nothing to do yet, so nothing done)
    readonly property real percent: max > min ? Math.max(0, Math.min(100, (shownValue - min) / (max - min) * 100)) : 0

    ProgressBar95 {
        width: parent.width - (progress.showPercent ? figure.width + 6 : 0)
        height: parent.height
        // (100 only when it's done; the Studio's canvas doesn't sweep)
        value: progress.busy && !progress.designMode ? -1 : progress.percent
        barColor: progress.foreColor !== "" ? progress.foreColor : Theme.progress
        opacity: progress.enabled ? 1 : 0.5
    }
    Text {
        id: figure
        visible: progress.showPercent
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: widest.width
        horizontalAlignment: Text.AlignRight
        text: progress.busy ? "" : Math.floor(progress.percent) + "%"
        color: progress.enabled ? Theme.text : Theme.disabledText
        font: widest.font
    }
    TextMetrics {
        id: widest
        text: "100%"
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
    }
}
