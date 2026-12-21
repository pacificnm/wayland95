import QtQuick
import Win95Ui

// Waveform: a sound file drawn (a WAV, an MP3 or a FLAC; left channel above
// the middle, right below), or a Recorder's as it records (Recorder: its
// Name). The file's envelope is worked out once and kept (a WAV's beside
// it, side.wav.peaks; an MP3's or a FLAC's in ~/.cache/wayland95/peaks), so a
// long side opens quickly the next time. An MP3's times are its player's:
// its encoder's delay and padding are left out. With a DataField it shows
// the file that field holds.
//
// Player (a MediaPlayer's Name): a playhead moves across it as that plays,
// and a click there plays from that point. Markers (splits, say) are lines
// with labels; with Editable on, a double-click adds one, dragging moves it,
// a right-click takes it away (its markersChanged event); dragging across
// the sound selects a stretch of it. The wheel zooms in and out where the
// pointer is; zoomed in, the bar under it scrolls.
//
//   wave1.file = "~/Music/side-a.wav"  (or "~/Music/Album/01 Song.mp3")   wave1.length = 1200000 (a timeline 20 minutes long)
//   wave1.markers = [{ time: 185000, label: "A2" }, ...]   (a color of its own: { time, label, color })
//   wave1.addMarker(ms, label)  removeMarker(i)  moveMarker(i, ms)  setMarkerLabel(i, label)  clearMarkers()
//   wave1.select(fromMs, toMs)  clearSelection()   wave1.selectionStart  selectionEnd (-1: none)
//   wave1.position (the playhead, ms)  seek(ms)    wave1.clickedTime (in clicked)
//   wave1.zoomIn()  zoomOut()  showAll()  zoomTo(fromMs, toMs)  scrollTo(ms)   viewStart  viewLength
//   wave1.duration  soundLength  loading  ready  errorString   timeAt(x)  xAt(ms)  peakAt(ms[, "left" | "right"])  quietestNear(ms, range)
AppElement {
    id: wave

    property string file: ""
    property string recorder: ""
    property string player: ""
    property int length: 0
    property bool editable: true
    property bool showTimes: true
    property bool snapToQuiet: false
    property bool follow: true
    property string markerColor: ""
    property string selectionColor: ""
    property string playheadColor: ""
    property string borderStyle: "Sunken"

    // [{ time, label, color }], in time order
    property var markers: []
    property real selectionStart: -1
    property real selectionEnd: -1
    property real clickedTime: -1
    // the playhead: the Player's position (else set it)
    property real position: -1
    readonly property real duration: view.duration
    readonly property real soundLength: view.soundLength
    readonly property real viewStart: view.viewStart
    readonly property real viewLength: view.shownLength
    readonly property bool loading: view.loading
    readonly property bool ready: view.ready || view.live
    readonly property bool live: view.live
    readonly property string errorString: view.errorString
    readonly property string shownFile: bound ? (fieldValue === undefined || fieldValue === null ? "" : String(fieldValue)) : file

    signal clicked()
    signal markersEdited()
    signal selectionEdited()
    signal loaded()

    defaultBack: "#000000"
    activeFocusOnTab: false

    function pathOf(s) {
        s = s === undefined || s === null ? "" : String(s).trim();
        if (s.indexOf("file://") === 0)
            s = decodeURIComponent(s.substring(7));
        if (s.charAt(0) === "~")
            s = Win95Fs.homePath() + s.substring(1);
        return s;
    }

    // the elements it follows (found once the form has made them all)
    property var recorderElement: null
    property var playerElement: null
    function attach() {
        if (designMode || !form)
            return;
        var r = recorder !== "" ? form.element(recorder) : null;
        recorderElement = r && r.analyzer !== undefined && r.isRecording !== undefined ? r : null;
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

    Connections {
        target: wave.playerElement
        function onPositionChanged() { wave.position = wave.playerElement.position; wave.keepInView(wave.position); }
    }

    // --- markers --------------------------------------------------------------
    function sorted(list) {
        return list.slice().sort(function (a, b) { return a.time - b.time; });
    }
    function copyOf(m) { return { time: Number(m.time), label: m.label === undefined ? "" : String(m.label), color: m.color === undefined ? "" : String(m.color) }; }
    function addMarker(ms, label, color) {
        var m = copyOf({ time: Math.max(0, Number(ms)), label: label, color: color });
        var list = sorted(markers.map(copyOf).concat([m]));
        markers = list;
        return list.indexOf(list.filter(function (x) { return x.time === m.time && x.label === m.label; })[0]);
    }
    function removeMarker(i) {
        if (i < 0 || i >= markers.length)
            return;
        var list = markers.map(copyOf);
        list.splice(i, 1);
        markers = list;
    }
    function moveMarker(i, ms) {
        if (i < 0 || i >= markers.length)
            return;
        var list = markers.map(copyOf);
        list[i].time = Math.max(0, Number(ms));
        markers = sorted(list);
    }
    function setMarkerLabel(i, label) {
        if (i < 0 || i >= markers.length)
            return;
        var list = markers.map(copyOf);
        list[i].label = String(label);
        markers = list;
    }
    function clearMarkers() { markers = []; }
    // the marker within a few pixels of x (-1: none)
    function markerNear(x) {
        var best = -1, dist = 5;
        for (var i = 0; i < markers.length; ++i) {
            var d = Math.abs(view.xAt(markers[i].time) - x);
            if (d < dist) { dist = d; best = i; }
        }
        return best;
    }

    // --- selection, playhead --------------------------------------------------
    function select(a, b) {
        selectionStart = Math.max(0, Math.min(a, b));
        selectionEnd = Math.max(a, b);
    }
    function clearSelection() { selectionStart = -1; selectionEnd = -1; }
    function seek(ms) {
        position = Math.max(0, ms);
        if (playerElement)
            playerElement.seek(Math.round(position));
    }

    // --- the view ---------------------------------------------------------------
    function zoomTo(a, b) {
        var from = Math.max(0, Math.min(a, b)), to = Math.max(a, b);
        if (to - from < 50 || to - from >= view.duration) {
            showAll();
            return;
        }
        view.viewLength = to - from;
        view.viewStart = Math.min(from, Math.max(0, view.duration - (to - from)));
    }
    function zoomAround(ms, factor) {
        var span = view.shownLength, d = view.duration;
        if (d <= 0)
            return;
        var next = Math.max(100, Math.min(d, span * factor));
        var frac = span > 0 ? (ms - view.viewStart) / span : 0.5;
        if (next >= d) {
            showAll();
            return;
        }
        view.viewLength = next;
        view.viewStart = Math.max(0, Math.min(d - next, ms - frac * next));
    }
    function zoomIn() { zoomAround(position >= 0 && position >= view.viewStart && position <= view.viewStart + view.shownLength ? position : view.viewStart + view.shownLength / 2, 0.5); }
    function zoomOut() { zoomAround(view.viewStart + view.shownLength / 2, 2); }
    function showAll() { view.viewLength = 0; view.viewStart = 0; }
    function scrollTo(ms) { view.viewStart = Math.max(0, Math.min(Math.max(0, view.duration - view.shownLength), ms)); }
    function keepInView(ms) {
        if (!follow || view.viewLength <= 0 || ms < 0)
            return;
        if (ms < view.viewStart || ms > view.viewStart + view.shownLength)
            scrollTo(ms - view.shownLength * 0.1);
    }
    function timeAt(x) { return view.timeAt(x); }
    function xAt(ms) { return view.xAt(ms); }
    function peakAt(ms, channel) { return view.peakAt(ms, channel === undefined ? "" : String(channel)); }
    function quietestNear(ms, range) { return view.quietestNear(ms, range === undefined ? 1000 : range); }
    function clock(ms) {
        var s = Math.floor(Math.max(0, ms) / 1000), m = Math.floor(s / 60);
        s = s % 60;
        return m + ":" + (s < 10 ? "0" : "") + s;
    }

    Rectangle {
        anchors.fill: parent
        color: wave.fillColor
        border.width: wave.borderStyle === "Single" ? 1 : 0
        border.color: Theme.text
    }

    Item {
        id: area
        anchors.fill: parent
        anchors.margins: wave.borderStyle === "None" ? 0 : 2
        clip: true
        readonly property int rulerH: wave.showTimes ? 13 : 0
        readonly property int barH: view.viewLength > 0 && view.viewLength < view.duration ? 8 : 0

        WaveformView {
            id: view
            width: parent.width
            height: parent.height - area.rulerH - area.barH
            file: wave.designMode ? "" : wave.pathOf(wave.shownFile)
            recorder: wave.recorderElement ? wave.recorderElement.analyzer : null
            length: wave.length
            color: wave.foreColor !== "" ? wave.foreColor : "#00c000"
            backColor: wave.fillColor
            onLoaded: wave.loaded()
            onSoundLengthChanged: {
                // (recording into a window narrower than the side: its end in view)
                if (wave.follow && live && viewLength > 0 && soundLength > viewStart + shownLength)
                    viewStart = Math.max(0, soundLength - shownLength * 0.9);
            }
        }
        // (the Studio's: a still picture of a waveform)
        Canvas {
            anchors.fill: view
            visible: wave.designMode
            onPaint: {
                var ctx = getContext("2d");
                ctx.reset();
                ctx.strokeStyle = wave.foreColor !== "" ? wave.foreColor : "#00c000";
                var mid = height / 2;
                ctx.beginPath();
                for (var x = 0; x < width; x += 1) {
                    var a = Math.abs(Math.sin(x / 9) * Math.sin(x / 53)) * (x % 97 < 6 ? 0.05 : 0.9);
                    ctx.moveTo(x + 0.5, mid - a * mid);
                    ctx.lineTo(x + 0.5, mid + a * mid * 0.9);
                }
                ctx.stroke();
            }
        }

        // the selection
        Rectangle {
            visible: wave.selectionEnd > wave.selectionStart && wave.selectionStart >= 0
            x: Math.max(0, view.xAt(wave.selectionStart))
            width: Math.max(1, Math.min(view.width, view.xAt(wave.selectionEnd)) - x)
            height: view.height
            color: wave.selectionColor !== "" ? wave.selectionColor : "#4060a0ff"
            opacity: 0.45
        }

        // the markers
        Repeater {
            model: wave.markers
            delegate: Item {
                id: mk
                required property var modelData
                required property int index
                readonly property color tint: modelData.color ? modelData.color : (wave.markerColor !== "" ? wave.markerColor : "#ffd000")
                x: Math.round(view.xAt(modelData.time))
                visible: x >= -40 && x <= view.width + 1
                height: view.height
                Rectangle { width: 1; height: parent.height; color: mk.tint }
                Rectangle {
                    visible: label.text !== ""
                    x: 1
                    width: label.implicitWidth + 4
                    height: label.implicitHeight + 1
                    color: mk.tint
                    Text {
                        id: label
                        x: 2
                        text: mk.modelData.label || ""
                        color: "#000000"
                        font.family: wave.family
                        font.pixelSize: 10
                    }
                }
            }
        }

        // the playhead
        Rectangle {
            visible: wave.position >= 0 && x >= 0 && x <= view.width
            x: Math.round(view.xAt(wave.position))
            width: 1
            height: view.height
            color: wave.playheadColor !== "" ? wave.playheadColor : "#ffffff"
        }

        MouseArea {
            id: mouse
            width: view.width
            height: view.height
            enabled: !wave.designMode && wave.enabled
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            hoverEnabled: true
            cursorShape: wave.editable && wave.markerNear(mouseX) >= 0 ? Qt.SizeHorCursor : Qt.IBeamCursor
            property int dragging: -1
            property real pressTime: 0
            property real pressX: 0
            property bool selecting: false
            onPressed: (m) => {
                pressX = m.x;
                pressTime = view.timeAt(m.x);
                selecting = false;
                dragging = -1;
                var near = wave.markerNear(m.x);
                if (m.button === Qt.RightButton) {
                    if (wave.editable && near >= 0) {
                        wave.removeMarker(near);
                        wave.markersEdited();
                    }
                    return;
                }
                if (wave.editable && near >= 0)
                    dragging = near;
            }
            onPositionChanged: (m) => {
                if (!pressed || m.buttons !== Qt.LeftButton)
                    return;
                var t = Math.min(view.duration, view.timeAt(Math.max(0, Math.min(width, m.x))));
                if (dragging >= 0) {
                    var list = wave.markers.map(wave.copyOf);
                    list[dragging].time = t;
                    wave.markers = list;
                } else if (selecting || Math.abs(m.x - pressX) > 3) {
                    selecting = true;
                    wave.select(pressTime, t);
                }
            }
            onReleased: (m) => {
                if (m.button === Qt.RightButton)
                    return;
                if (dragging >= 0) {
                    var list = wave.markers.map(wave.copyOf);
                    if (wave.snapToQuiet)
                        list[dragging].time = Math.round(view.quietestNear(list[dragging].time, 1000));
                    wave.markers = wave.sorted(list);
                    dragging = -1;
                    wave.markersEdited();
                } else if (selecting) {
                    selecting = false;
                    wave.selectionEdited();
                } else {
                    var hadSelection = wave.selectionStart >= 0;
                    wave.clearSelection();
                    if (hadSelection)
                        wave.selectionEdited();
                    wave.clickedTime = Math.round(pressTime);
                    wave.seek(wave.clickedTime);
                    wave.clicked();
                }
            }
            onDoubleClicked: (m) => {
                if (!wave.editable || m.button !== Qt.LeftButton || wave.markerNear(m.x) >= 0)
                    return;
                var t = view.timeAt(m.x);
                wave.addMarker(Math.round(wave.snapToQuiet ? view.quietestNear(t, 1000) : t), "");
                wave.markersEdited();
            }
            onWheel: (w) => {
                if (w.modifiers & Qt.ShiftModifier)
                    wave.scrollTo(view.viewStart - (w.angleDelta.y + w.angleDelta.x) / 120 * view.shownLength * 0.1);
                else
                    wave.zoomAround(view.timeAt(w.x), w.angleDelta.y > 0 ? 0.8 : 1.25);
            }
        }

        // the scroll bar (zoomed in)
        Rectangle {
            id: trough
            visible: area.barH > 0
            y: view.height
            width: view.width
            height: area.barH
            color: "#303030"
            Rectangle {
                id: thumb
                x: view.duration > 0 ? trough.width * view.viewStart / view.duration : 0
                width: Math.max(8, view.duration > 0 ? trough.width * view.shownLength / view.duration : trough.width)
                height: parent.height
                color: "#a0a0a0"
            }
            MouseArea {
                anchors.fill: parent
                enabled: !wave.designMode
                function go(x) { wave.scrollTo((x - thumb.width / 2) / trough.width * view.duration); }
                onPressed: (m) => go(m.x)
                onPositionChanged: (m) => { if (pressed) go(m.x); }
            }
        }

        // the times along the bottom
        Item {
            visible: wave.showTimes
            y: view.height + area.barH
            width: view.width
            height: area.rulerH
            readonly property real step: {
                var span = view.shownLength > 0 ? view.shownLength : 60000;
                var steps = [1000, 2000, 5000, 10000, 15000, 30000, 60000, 120000, 300000, 600000];
                var want = span / Math.max(1, width / 60);
                for (var i = 0; i < steps.length; ++i)
                    if (steps[i] >= want)
                        return steps[i];
                return 600000;
            }
            Repeater {
                model: view.shownLength > 0 ? Math.floor((view.viewStart + view.shownLength) / parent.step) - Math.ceil(view.viewStart / parent.step) + 1 : 0
                delegate: Item {
                    required property int index
                    readonly property real t: (Math.ceil(view.viewStart / parent.step) + index) * parent.step
                    x: Math.round(view.xAt(t))
                    Rectangle { width: 1; height: 3; color: "#a0a0a0" }
                    Text {
                        x: 2
                        text: wave.clock(parent.t)
                        color: wave.foreColor !== "" ? wave.foreColor : "#c0c0c0"
                        font.family: wave.family
                        font.pixelSize: 9
                    }
                }
            }
        }
    }
    Bevel {
        anchors.fill: parent
        visible: wave.borderStyle === "Sunken"
        style: "sunken"
        face: "transparent"
    }
}
