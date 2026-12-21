import QtQuick
import Win95Ui

// TabPlayer: a Guitar Pro (3 to 8) or MusicXML file, shown as tab, as notation
// or both, with a cursor, the song's title, sections, tempos, chords and
// lyrics. It shows the music; it doesn't play it yet.
//
//   tabs1.source = "~/Music/Tabs/riff.gp"   (or tabs1.load(path), which reads it again)
//   tabs1.loaded  error  info  trackList  sections  barCount  duration   (after its loaded event)
//   tabs1.tracks = [0, 1]       the tracks shown, by their index in trackList
//   tabs1.viewMode = "Tab" | "Score" | "Tab + Score"   layout = "Page" | "Horizontal"   zoom = 50 to 200
//   tabs1.position              the cursor: { bar, beat, ms, tick } (bar and beat from 1)   tempo
//   tabs1.seekBar(bar)  seekMs(ms)  nextBeat()  prevBeat()  nextLine()  prevLine()  toStart()  stop()
//   tabs1.selection             { start, end } bars, or null   selectBarRange(start, end)  clearSelection()
//   tabs1.zoomIn()  zoomOut()  zoomReset()  scrollToCursor()
//
// Keys while it has the keyboard: the arrows, Home, End, Backspace, Ctrl+=,
// Ctrl+-, Ctrl+0. The mouse: a click puts the cursor on a beat, dragging across
// bars selects them, the wheel scrolls, Ctrl+wheel zooms.
AppElement {
    id: player

    property string source: ""
    property string viewMode: "Tab"
    property string layout: "Page"
    property int zoom: 100
    property string theme: "Light"
    property bool showChordDiagrams: true
    property bool showLyrics: true
    property bool selectBars: true
    property string borderStyle: "Sunken"

    readonly property bool loaded: view.ready
    readonly property bool loading: view.loading
    readonly property string error: view.error
    readonly property var info: view.info
    readonly property var trackList: view.trackList
    readonly property var sections: view.sections
    readonly property int barCount: view.barCount
    readonly property real duration: view.duration
    property alias tracks: view.tracks
    readonly property bool isPlaying: false
    readonly property var position: view.position
    readonly property real tempo: view.tempo
    readonly property var selection: view.selection

    signal opened()
    signal failed()
    signal rendered()
    signal cursorMoved()
    signal barEntered()
    signal selectionEdited()
    signal beatClicked()

    activeFocusOnTab: !designMode

    readonly property var zoomSteps: [50, 75, 90, 100, 110, 125, 150, 200]

    function pathOf(s) {
        s = s === undefined || s === null ? "" : String(s).trim();
        if (s.indexOf("file://") === 0)
            s = decodeURIComponent(s.substring(7));
        if (s.charAt(0) === "~")
            s = Win95Fs.homePath() + s.substring(1);
        return s;
    }

    // --- the file ---------------------------------------------------------------
    property bool started: false
    property bool announced: false // (its loaded event comes before its first rendered)
    function read() {
        if (!designMode && started) {
            lastBar = 1;
            announced = false;
            view.load(pathOf(source));
        }
    }
    onSourceChanged: read()
    function load(path) {
        path = path === undefined || path === null ? "" : String(path);
        started = true;
        if (path === source)
            read();
        else
            source = path;
    }
    // (once the form is made, so its loaded event has everything to work with)
    Component.onCompleted: Qt.callLater(function () {
        if (!player.started) {
            player.started = true;
            if (player.source !== "")
                player.read();
        }
    })

    // --- the cursor -------------------------------------------------------------
    property int lastBar: 1
    function seekBar(bar) { bar = Math.round(Number(bar)); if (!isNaN(bar)) go(view.seekBar(bar)); }
    function seekMs(ms) { go(view.seekMs(Number(ms))); }
    function nextBeat() { go(view.moveBeats(1)); }
    function prevBeat() { go(view.moveBeats(-1)); }
    function nextLine() { go(view.moveLines(1)); }
    function prevLine() { go(view.moveLines(-1)); }
    function toStart() { go(view.seekMs(0)); }
    function stop() { toStart(); }
    function go(there) { if (there) scrollToCursor(); }
    function scrollToCursor() { scrollTo(view.scrollForCursor()); }
    function scrollTo(p) {
        flick.contentX = Math.max(0, Math.min(p.x, flick.contentWidth - flick.width));
        flick.contentY = Math.max(0, Math.min(p.y, flick.contentHeight - flick.height));
    }

    // --- selection ----------------------------------------------------------------
    function selectBarRange(start, end) { view.select(Math.round(Number(start)) || 0, Math.round(Number(end === undefined ? start : end)) || 0); }
    function clearSelection() { view.select(0, 0); }

    // --- zoom ---------------------------------------------------------------------
    function zoomIn() {
        var next = zoomSteps.filter(function (z) { return z > player.zoom; });
        zoom = next.length ? next[0] : zoomSteps[zoomSteps.length - 1];
    }
    function zoomOut() {
        var next = zoomSteps.filter(function (z) { return z < player.zoom; });
        zoom = next.length ? next[next.length - 1] : zoomSteps[0];
    }
    function zoomReset() { zoom = 100; }

    // a beat clicked, as the mouse does it (x, y in the music), and by a test: a bar, and a beat of it
    function clickAt(x, y) {
        if (view.selection !== null) {
            view.select(0, 0);
            selectionEdited();
        }
        if (view.seekPoint(x, y))
            beatClicked();
    }
    function clickBar(bar) {
        if (!view.seekBar(bar))
            return false;
        scrollToCursor();
        beatClicked();
        return true;
    }

    Keys.onPressed: (event) => {
        if (designMode || !view.ready)
            return;
        var ctrl = (event.modifiers & Qt.ControlModifier) !== 0;
        if (event.modifiers & (Qt.AltModifier | Qt.MetaModifier))
            return;
        if (ctrl) {
            if (event.key === Qt.Key_Equal || event.key === Qt.Key_Plus)
                zoomIn();
            else if (event.key === Qt.Key_Minus)
                zoomOut();
            else if (event.key === Qt.Key_0)
                zoomReset();
            else
                return;
            event.accepted = true;
            return;
        }
        if (event.modifiers & Qt.ShiftModifier)
            return;
        switch (event.key) {
        case Qt.Key_Right: nextBeat(); break;
        case Qt.Key_Left: prevBeat(); break;
        case Qt.Key_Down: nextLine(); break;
        case Qt.Key_Up: prevLine(); break;
        case Qt.Key_Home: case Qt.Key_Backspace: toStart(); break;
        case Qt.Key_End: seekBar(barCount); break;
        default: return;
        }
        event.accepted = true;
    }

    Item {
        id: area
        anchors.fill: parent
        anchors.margins: player.borderStyle === "None" ? 0 : player.borderStyle === "Single" ? 1 : 2
        clip: true

        Item {
            id: page
            // (the bar's place is kept in either case, so showing it doesn't draw it all again)
            width: parent.width - vbar.width
            height: parent.height - (hbar.needed ? hbar.height : 0)
            clip: true

            TabPlayerView {
                id: view
                anchors.fill: parent
                sample: player.designMode
                viewMode: player.viewMode
                horizontal: player.layout === "Horizontal"
                zoom: player.zoom
                dark: player.theme === "Dark"
                chordDiagrams: player.showChordDiagrams
                lyrics: player.showLyrics
                scrollX: flick.contentX
                scrollY: flick.contentY
                onLoaded: { flick.contentX = 0; flick.contentY = 0; player.announced = true; player.opened(); player.rendered(); }
                onFailed: player.failed()
                onLaidOut: (p) => { player.scrollTo(p); if (player.announced && ready) player.rendered(); }
                onMoved: {
                    player.cursorMoved();
                    if (position.bar !== player.lastBar) {
                        player.lastBar = position.bar;
                        player.barEntered();
                    }
                }
            }

            // the bar the cursor is in, and the cursor
            Rectangle {
                visible: view.ready && width > 0
                x: view.cursorBarRect.x - flick.contentX
                y: view.cursorBarRect.y - flick.contentY
                width: view.cursorBarRect.width
                height: view.cursorBarRect.height
                color: "#18ffb000"
            }
            Rectangle {
                visible: view.ready && view.cursorRect.height > 0
                x: Math.round(view.cursorRect.x - flick.contentX) - 1
                y: view.cursorRect.y - flick.contentY
                width: 2
                height: view.cursorRect.height
                color: "#e04000"
                opacity: 0.8
            }

            // (only its scrolling: the bars drive it, and the wheel)
            Flickable {
                id: flick
                anchors.fill: parent
                interactive: false
                contentWidth: view.contentWidth
                contentHeight: view.contentHeight
            }

            MouseArea {
                anchors.fill: parent
                enabled: !player.designMode && player.enabled
                property real pressX: 0
                property real pressY: 0
                property int pressBar: 0
                property bool selecting: false
                onPressed: (m) => {
                    player.forceActiveFocus();
                    pressX = m.x + flick.contentX;
                    pressY = m.y + flick.contentY;
                    pressBar = view.barAtPoint(pressX, pressY);
                    selecting = false;
                }
                onPositionChanged: (m) => {
                    var x = m.x + flick.contentX, y = m.y + flick.contentY;
                    if (!player.selectBars || pressBar === 0 || (!selecting && Math.abs(x - pressX) < 6 && Math.abs(y - pressY) < 6))
                        return;
                    selecting = true;
                    var bar = view.barAtPoint(x, y);
                    if (bar > 0)
                        view.select(pressBar, bar);
                }
                onReleased: {
                    if (selecting)
                        player.selectionEdited();
                    else
                        player.clickAt(pressX, pressY);
                    selecting = false;
                }
                onWheel: (w) => {
                    var steps = (w.angleDelta.y !== 0 ? w.angleDelta.y : w.angleDelta.x) / 120;
                    if (w.modifiers & Qt.ControlModifier) {
                        if (steps > 0)
                            player.zoomIn();
                        else if (steps < 0)
                            player.zoomOut();
                    } else if (w.modifiers & Qt.ShiftModifier || player.layout === "Horizontal" || w.angleDelta.y === 0) {
                        player.scrollTo(Qt.point(flick.contentX - steps * 80, flick.contentY));
                    } else {
                        player.scrollTo(Qt.point(flick.contentX, flick.contentY - steps * 80));
                    }
                }
            }
        }

        ScrollBar95 {
            id: vbar
            flickable: flick
            stepSize: 40
            anchors.right: parent.right
            height: page.height
            enabled: !player.designMode
        }
        ScrollBar95 {
            id: hbar
            flickable: flick
            orientation: Qt.Horizontal
            stepSize: 40
            anchors.bottom: parent.bottom
            width: page.width
            enabled: !player.designMode
        }
        Rectangle {
            z: -1
            anchors.fill: parent
            color: view.paper
        }
    }

    Rectangle {
        anchors.fill: parent
        visible: player.borderStyle === "Single"
        color: "transparent"
        border.width: 1
        border.color: Theme.text
    }
    Bevel {
        anchors.fill: parent
        visible: player.borderStyle === "Sunken"
        style: "sunken"
        face: "transparent"
    }
}
