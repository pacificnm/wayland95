import QtQuick
import Win95Ui

// Waveform: a sound's outline, left to right, to see where it's loud and
// where it's quiet: a WAV file (Source), or what a Recorder on the form is
// recording, drawn as it comes in (Recorder). With a Player (a MediaPlayer
// on the form) a line shows where it's playing, and a click plays from there.
//
// Markers: lines at times, each with a label (A1, A2...), that code sets and,
// with Editable, the person drags (snapping to the nearest quiet moment if
// code gives the quiet times), adds (a double-click) and takes away (a
// right-click); each such change is its markerMoved event.
//
//   wave1.source = "/home/me/side-a.wav"        wave1.duration (ms, once it's read)
//   wave1.markers = [{ time: 192000, label: "A2" }, { time: 410500, label: "A3", color: "#0000ff" }]
//   wave1.addMarker(ms, label, color)  removeMarker(i)  clearMarkers()     wave1.movedMarker (its index)
//   wave1.zoomTo(startMs, endMs)  zoomAll()   (the wheel zooms too; Shift+wheel scrolls)
//   wave1.position (the line, ms; a Player's own)  wave1.clickedTime (ms)  clock(ms) ("3:05")
//   wave1.selectionStart, selectionEnd (ms; Shift+drag; -1 none)  wave1.snapTimes = [...] (ms)
AppElement {
    id: wave

    property string source: ""
    property string recorder: ""
    property string player: ""
    property real position: 0
    property real viewStart: 0
    property real viewLength: 0          // ms shown; 0: all of it
    property var markers: []
    property bool editable: false
    property bool showTime: true
    property string markerColor: ""
    property string playheadColor: ""
    property string borderStyle: "Sunken"
    property var snapTimes: []
    property real clickedTime: 0
    property int movedMarker: -1
    property real selectionStart: -1
    property real selectionEnd: -1
    signal clicked()
    signal markerMoved()

    defaultBack: "#000000"
    activeFocusOnTab: false

    // the elements it follows (found once the form has made all of them)
    property var recorderElement: null
    property var playerElement: null
    function attach() {
        if (designMode || !form)
            return;
        var r = recorder !== "" ? form.element(recorder) : null;
        recorderElement = r && r.analyzer !== undefined && r.analyzer.columns !== undefined ? r : null;
        if (recorder !== "" && !recorderElement)
            console.warn(form.formName + ", " + objectName + ": there's no Recorder named " + recorder + " on the form");
        var p = player !== "" ? form.element(player) : null;
        playerElement = p && p.seek !== undefined ? p : null;
        if (player !== "" && !playerElement)
            console.warn(form.formName + ", " + objectName + ": there's no MediaPlayer named " + player + " on the form");
    }
    onRecorderChanged: Qt.callLater(attach)
    onPlayerChanged: Qt.callLater(attach)
    onFormChanged: Qt.callLater(attach)
    Component.onCompleted: Qt.callLater(attach)

    WaveformData {
        id: fileData
        source: wave.designMode || wave.recorder !== "" ? "" : wave.source
    }
    readonly property var outline: recorderElement ? recorderElement.analyzer : fileData
    readonly property real duration: outline ? outline.durationMs : 0
    readonly property bool loading: !recorderElement && fileData.loading
    readonly property string errorString: recorderElement ? "" : fileData.errorString
    function reload() { fileData.reload(); }

    // what's shown: viewStart for viewLength (a Recorder's: its newest part)
    readonly property real shownLength: viewLength > 0 ? viewLength : Math.max(1000, duration)
    readonly property real shownStart: recorderElement && viewLength > 0 ? Math.max(0, duration - viewLength)
                                        : Math.max(0, Math.min(viewStart, Math.max(0, duration - shownLength)))
    readonly property real playhead: playerElement ? playerElement.position : position

    function zoomTo(startMs, endMs) {
        var a = Math.max(0, Number(startMs) || 0), b = Number(endMs) || 0;
        if (b <= a + 10) return;
        viewStart = a;
        viewLength = b - a;
    }
    function zoomAll() { viewStart = 0; viewLength = 0; }
    function addMarker(ms, label, color) {
        var m = markers.slice();
        m.push({ time: Number(ms) || 0, label: label === undefined ? "" : String(label), color: color || "" });
        m.sort(function (x, y) { return x.time - y.time; });
        markers = m;
        for (var i = 0; i < m.length; ++i)
            if (m[i].time === (Number(ms) || 0)) return i;
        return -1;
    }
    function removeMarker(i) {
        if (i < 0 || i >= markers.length) return;
        var m = markers.slice();
        m.splice(i, 1);
        markers = m;
    }
    function clearMarkers() { markers = []; }
    function clock(ms) {
        var t = Math.max(0, Number(ms) || 0), s = Math.floor(t / 1000), m = Math.floor(s / 60);
        s = s % 60;
        return m + ":" + (s < 10 ? "0" : "") + s;
    }
    function timeAt(x) { return shownStart + Math.max(0, Math.min(1, (x - area.x) / Math.max(1, area.width))) * shownLength; }
    function xOf(ms) { return area.x + (ms - shownStart) / shownLength * area.width; }
    function snapped(ms) {
        var best = ms, d = 1e12;
        for (var i = 0; i < snapTimes.length; ++i) {
            var dd = Math.abs(snapTimes[i] - ms);
            if (dd < d && dd < shownLength / 40) { d = dd; best = snapTimes[i]; }
        }
        return best;
    }
    function markerNear(x) {
        for (var i = 0; i < markers.length; ++i)
            if (Math.abs(xOf(markers[i].time) - x) <= 4) return i;
        return -1;
    }

    Rectangle {
        anchors.fill: parent
        color: wave.fillColor
        border.width: wave.borderStyle === "Single" ? 1 : 0
        border.color: Theme.text
    }
    Bevel {
        anchors.fill: parent
        visible: wave.borderStyle === "Sunken"
        style: "sunken"
        face: "transparent"
    }

    Item {
        id: area
        anchors.fill: parent
        anchors.margins: wave.borderStyle === "None" ? 0 : 2
        clip: true

        Canvas {
            id: canvas
            anchors.fill: parent
            property var deps: [wave.shownStart, wave.shownLength, wave.markers, wave.playhead, wave.selectionStart,
                                wave.selectionEnd, wave.duration, wave.foreColor, wave.backColor]
            onDepsChanged: requestPaint()
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            Connections {
                target: wave.outline
                ignoreUnknownSignals: true
                function onOutlineChanged() { canvas.requestPaint(); }
            }
            onPaint: {
                var ctx = getContext("2d");
                ctx.reset();
                var w = width, timeH = wave.showTime ? 14 : 0, h = height - timeH, mid = h / 2;
                var cols = Math.max(1, Math.floor(w));
                var vals = [];
                if (wave.designMode) {
                    for (var d = 0; d < cols; ++d)
                        vals.push(Math.abs(Math.sin(d / 9) * Math.sin(d / 53)) * ((d % 120) < 8 ? 0.05 : 0.9));
                } else if (wave.outline && wave.duration > 0) {
                    vals = wave.outline.columns(wave.shownStart, wave.shownStart + wave.shownLength, cols);
                }
                // the selection
                if (wave.selectionStart >= 0 && wave.selectionEnd > wave.selectionStart) {
                    ctx.fillStyle = "#404080";
                    var sx = wave.xOf(wave.selectionStart) - area.x, ex = wave.xOf(wave.selectionEnd) - area.x;
                    ctx.fillRect(sx, 0, ex - sx, h);
                }
                // the outline: a bar for each column, as loud up as down
                ctx.fillStyle = wave.foreColor !== "" ? wave.foreColor : "#00d000";
                for (var i = 0; i < vals.length; ++i) {
                    var v = Math.max(vals[i], 0.004) * (mid - 1);
                    ctx.fillRect(i, mid - v, 1, v * 2);
                }
                ctx.fillStyle = "#006000";
                ctx.fillRect(0, Math.floor(mid), w, 1);
                // the time along the bottom
                if (timeH > 0) {
                    ctx.fillStyle = Theme.face;
                    ctx.fillRect(0, h, w, timeH);
                    var steps = [1000, 5000, 10000, 15000, 30000, 60000, 120000, 300000, 600000];
                    var step = steps[steps.length - 1];
                    for (var k = 0; k < steps.length; ++k)
                        if (wave.shownLength / steps[k] <= w / 60) { step = steps[k]; break; }
                    ctx.fillStyle = Theme.text;
                    ctx.font = "11px \"" + Theme.fontFamily + "\"";
                    for (var t = Math.ceil(wave.shownStart / step) * step; t <= wave.shownStart + wave.shownLength; t += step) {
                        var tx = (t - wave.shownStart) / wave.shownLength * w;
                        ctx.fillRect(tx, h, 1, 3);
                        ctx.fillText(wave.clock(t), tx + 2, h + 11);
                    }
                }
                // the markers
                ctx.font = "bold 11px \"" + Theme.fontFamily + "\"";
                for (var m = 0; m < wave.markers.length; ++m) {
                    var mk = wave.markers[m], mx = Math.round((mk.time - wave.shownStart) / wave.shownLength * w);
                    if (mx < -40 || mx > w + 1) continue;
                    var c = mk.color ? mk.color : (wave.markerColor !== "" ? wave.markerColor : "#ffff00");
                    ctx.fillStyle = c;
                    ctx.fillRect(mx, 0, 1, h);
                    if (mk.label) {
                        var tw = ctx.measureText(mk.label).width + 6;
                        ctx.fillRect(mx, 0, tw, 14);
                        ctx.fillStyle = "#000000";
                        ctx.fillText(mk.label, mx + 3, 11);
                    }
                }
                // where it's playing
                if (wave.playerElement || wave.position > 0) {
                    var px = Math.round((wave.playhead - wave.shownStart) / wave.shownLength * w);
                    if (px >= 0 && px <= w) {
                        ctx.fillStyle = wave.playheadColor !== "" ? wave.playheadColor : "#ff3030";
                        ctx.fillRect(px, 0, 2, h);
                    }
                }
            }
        }

        Text {
            anchors.centerIn: parent
            visible: !wave.designMode && (wave.loading || wave.errorString !== "")
            text: wave.loading ? "Reading the sound..." : wave.errorString
            color: "#c0c0c0"
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSize
        }
    }

    MouseArea {
        anchors.fill: parent
        enabled: !wave.designMode
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        property int dragging: -1
        property bool selecting: false
        property bool moved: false
        property real pressX: 0
        onPressed: function (mouse) {
            moved = false;
            pressX = mouse.x;
            dragging = -1;
            selecting = false;
            if (mouse.button === Qt.RightButton) {
                var r = wave.editable ? wave.markerNear(mouse.x) : -1;
                if (r >= 0) {
                    wave.removeMarker(r);
                    wave.movedMarker = r;
                    wave.markerMoved();
                }
                return;
            }
            if (mouse.modifiers & Qt.ShiftModifier) {
                selecting = true;
                wave.selectionStart = wave.timeAt(mouse.x);
                wave.selectionEnd = wave.selectionStart;
                return;
            }
            if (wave.editable)
                dragging = wave.markerNear(mouse.x);
        }
        onPositionChanged: function (mouse) {
            if (Math.abs(mouse.x - pressX) > 2)
                moved = true;
            if (selecting) {
                var t = wave.timeAt(mouse.x), a = wave.timeAt(pressX);
                wave.selectionStart = Math.min(a, t);
                wave.selectionEnd = Math.max(a, t);
            } else if (dragging >= 0 && moved) {
                var m = wave.markers.slice();
                m[dragging] = Object.assign({}, m[dragging], { time: Math.round(wave.timeAt(mouse.x)) });
                wave.markers = m;
            }
        }
        onReleased: function (mouse) {
            if (mouse.button === Qt.RightButton)
                return;
            if (selecting) {
                if (!moved) { wave.selectionStart = -1; wave.selectionEnd = -1; }
                selecting = false;
                return;
            }
            if (dragging >= 0 && moved) {
                var m = wave.markers.slice(), t = wave.snapped(m[dragging].time);
                var label = m[dragging].label;
                m[dragging] = Object.assign({}, m[dragging], { time: Math.round(t) });
                m.sort(function (x, y) { return x.time - y.time; });
                wave.markers = m;
                for (var i = 0; i < m.length; ++i)
                    if (m[i].label === label && m[i].time === Math.round(t)) wave.movedMarker = i;
                dragging = -1;
                wave.markerMoved();
                return;
            }
            dragging = -1;
            wave.clickedTime = Math.round(wave.timeAt(mouse.x));
            if (wave.playerElement)
                wave.playerElement.seek(wave.clickedTime);
            else
                wave.position = wave.clickedTime;
            wave.clicked();
        }
        onDoubleClicked: function (mouse) {
            if (!wave.editable)
                return;
            wave.movedMarker = wave.addMarker(Math.round(wave.snapped(wave.timeAt(mouse.x))), "", "");
            wave.markerMoved();
        }
        onWheel: function (wheel) {
            if (wave.duration <= 0)
                return;
            var at = wave.timeAt(wheel.x), len = wave.shownLength, start = wave.shownStart;
            if (wheel.modifiers & Qt.ShiftModifier) {
                var shift = (wheel.angleDelta.y + wheel.angleDelta.x) > 0 ? -len / 8 : len / 8;
                wave.viewStart = Math.max(0, Math.min(wave.duration - len, start + shift));
                wave.viewLength = len;
                return;
            }
            var f = wheel.angleDelta.y > 0 ? 0.7 : 1 / 0.7;
            var nl = Math.max(1000, Math.min(wave.duration, len * f));
            if (nl >= wave.duration) { wave.zoomAll(); return; }
            var ns = at - (at - start) * nl / len;
            wave.viewStart = Math.max(0, Math.min(wave.duration - nl, ns));
            wave.viewLength = nl;
        }
    }
}
