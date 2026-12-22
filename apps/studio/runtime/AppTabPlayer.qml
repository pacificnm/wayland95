import QtQuick
import Win95Ui

// TabPlayer: a Guitar Pro (3 to 8) or MusicXML file, shown as tab, as notation
// or both, with a cursor, the song's title, sections, tempos, chords and
// lyrics; and played through a SoundFont.
//
//   tabs1.source = "~/Music/Tabs/riff.gp"   (or tabs1.load(path), which reads it again)
//   tabs1.loaded  error  info  trackList  sections  barCount  duration   (after its loaded event)
//   tabs1.tracks = [0, 1]       the tracks shown, by their index in trackList
//   tabs1.viewMode = "Tab" | "Score" | "Tab + Score"   layout = "Page" | "Horizontal"   zoom = 50 to 200
//   tabs1.position              the cursor: { bar, beat, ms, tick } (bar and beat from 1)   tempo
//   tabs1.seekBar(bar)  seekMs(ms)  nextBeat()  prevBeat()  nextLine()  prevLine()  toStart()  stop()
//   tabs1.play()  pause()  toggle()  stop()   isPlaying   speed = 25 to 200   transpose = -12 to 12
//   tabs1.countIn  metronome  metronomeVolume  volume  autoSwitch   scrollMode = "Smart" | "Continuous" | "Off"
//   tabs1.setLoop(start, end)  loopBar()  extendLoop(n)  clearLoop()   loop { start, end }  looping  loopCount
//   tabs1.setTrackVolume(i, v)  setTrackMute(i, on)  setTrackSolo(i, on)  resetMix()   mix
//   tabs1.soundFont  soundFontName  soundFontError  playNote(midi, ms)
//   tabs1.selection             { start, end } bars, or null   selectBarRange(start, end)  clearSelection()
//   tabs1.zoomIn()  zoomOut()  zoomReset()  scrollToCursor()
//   tabs1.print(options, done)  printChords(options, done)   the Print dialog; options { tracks, viewMode, paper, landscape, zoom }
//   tabs1.printToPdf(path, options, done)   the same into a PDF ({ chords: true }: the chords and words); r.pages
//   tabs1.exportMidi(path, options, done)   { tracks, onlyPlaying, speed, transpose }
//   tabs1.renderAudio(path, options, progress, done)   a WAV: { speed, transpose, mix, volume, sampleRate }; r.duration
//   tabs1.exporting  cancelExports()        (each also gives a Promise of its r: { ok, error, path, bytes })
//
// Keys while it has the keyboard: Space (play or pause), the arrows, Home, End,
// Backspace, Shift+Left and Shift+Right (the loop's end), Ctrl+=, Ctrl+-, Ctrl+0.
// The mouse: a click puts the cursor on a beat, a double-click plays from it,
// dragging across bars selects them, the wheel scrolls, Ctrl+wheel zooms.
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
    property string soundFont: ""
    property string scrollMode: "Smart"
    property alias speed: view.speed
    property alias transpose: view.transpose
    property alias transposeNotation: view.transposeNotation
    property alias countIn: view.countIn
    property alias metronome: view.metronome
    property alias metronomeVolume: view.metronomeVolume
    property alias volume: view.volume
    property alias autoSwitch: view.autoSwitch

    readonly property bool loaded: view.ready
    readonly property bool loading: view.loading
    property string playError: "" // (why it can't play)
    readonly property string error: view.error !== "" ? view.error : playError
    readonly property var info: view.info
    readonly property var trackList: view.trackList
    readonly property var sections: view.sections
    readonly property int barCount: view.barCount
    readonly property real duration: view.duration
    property alias tracks: view.tracks
    readonly property bool isPlaying: view.playing
    readonly property var loop: view.loop
    property alias looping: view.looping
    readonly property int loopCount: view.loopCount
    readonly property var mix: view.mix
    readonly property string soundFontName: view.soundFontName
    readonly property string soundFontError: view.soundFontError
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
    signal playStarted()
    signal playPaused()
    signal playStopped()
    signal playFinished()
    signal wentRound()
    signal trackSwitched()
    signal soundFontLoaded()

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
            playError = "";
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
    function toStart() { go(view.toStart()); }
    function go(there) { if (there) scrollToCursor(); }
    function scrollToCursor() { heldAt = 0; scrollTo(view.scrollForCursor()); }
    property bool scrolling: false // (it's this that scrolls, not a person)
    function scrollTo(p) {
        scrolling = true;
        flick.contentX = Math.max(0, Math.min(p.x, flick.contentWidth - flick.width));
        flick.contentY = Math.max(0, Math.min(p.y, flick.contentHeight - flick.height));
        scrolling = false;
    }

    // --- playing ----------------------------------------------------------------
    function play() {
        if (!view.ready || view.playing)
            return;
        playError = "";
        view.play();
        if (view.playing && scrollMode !== "Off")
            scrollToCursor();
    }
    function pause() { view.pause(); }
    function toggle() { if (view.playing) pause(); else play(); }
    function stop() {
        view.stop();
        scrollToCursor();
    }
    function testAdvance(ms) { view.advance(ms); } // (Test.tabsAdvance)
    function playNote(midi, ms) { view.playNote(Math.round(Number(midi)), Math.round(Number(ms)) || 1000); }

    // the page after the cursor as it plays; not for 5 seconds after a person scrolls it
    property real heldAt: 0
    function scrolledByHand() { if (!scrolling && view.playing) heldAt = Date.now(); }
    function follow() {
        if (scrollMode === "Off" || (heldAt > 0 && Date.now() - heldAt < 5000))
            return;
        if (scrollMode === "Continuous") {
            // eased, so a new line slides in
            var c = view.cursorRect, across = layout === "Horizontal";
            var x = across ? c.x - flick.width * 0.3 : flick.contentX, y = across ? flick.contentY : c.y - flick.height * 0.25;
            scrollTo(Qt.point(across && Math.abs(x - flick.contentX) < flick.width ? flick.contentX + (x - flick.contentX) * 0.15 : x,
                              !across && Math.abs(y - flick.contentY) < flick.height ? flick.contentY + (y - flick.contentY) * 0.08 : y));
        } else {
            scrollTo(view.scrollForCursor());
        }
    }

    // --- the loop, and the mixer ----------------------------------------------------
    function setLoop(start, end) {
        var a = Math.round(Number(start)), b = Math.round(Number(end === undefined ? start : end));
        if (!isNaN(a) && !isNaN(b))
            view.setLoop(a, b);
    }
    function loopBar() {
        var s = view.selection;
        if (s !== null)
            view.setLoop(s.start, s.end);
        else if (view.ready)
            view.setLoop(view.position.bar, view.position.bar);
    }
    function extendLoop(n) {
        var l = view.loop, on = view.looping, by = n === undefined ? 1 : Math.round(Number(n));
        if (l === null || !by)
            return;
        view.setLoop(l.start, Math.max(l.start, l.end + by));
        view.looping = on;
    }
    function clearLoop() { view.clearLoop(); }
    function setTrackVolume(i, v) { view.setTrackVolume(Number(i), Math.round(Number(v)) || 0); }
    function setTrackMute(i, on) { view.setTrackMute(Number(i), on === undefined || !!on); }
    function setTrackSolo(i, on) { view.setTrackSolo(Number(i), on === undefined || !!on); }
    function resetMix() { view.resetMix(); }

    // --- onto paper, and into files ------------------------------------------------
    property var jobs: ({}) // by the view's number: { done, progress, resolve }
    property int jobCount: 0
    readonly property bool exporting: jobCount > 0
    function job(id, done, progress) {
        return new Promise(function (resolve) {
            jobs[id] = { done: done, progress: progress, resolve: resolve };
            jobCount += 1;
        });
    }
    function finishJob(id, r) {
        var j = jobs[id];
        if (j === undefined)
            return;
        delete jobs[id];
        jobCount -= 1;
        j.resolve(r);
        if (typeof j.done === "function")
            j.done(r);
    }
    // (path, done), or (path, options, done)
    function exportMidi(path, options, done) {
        if (typeof options === "function") { done = options; options = {}; }
        return job(view.exportMidi(pathOf(path), options || {}), done);
    }
    // (path, done), (path, options, done) or (path, options, progress, done)
    function renderAudio(path, options, progress, done) {
        if (typeof options === "function") { done = options; options = {}; progress = undefined; }
        else if (done === undefined) { done = progress; progress = undefined; }
        return job(view.renderAudio(pathOf(path), options || {}), done, progress);
    }
    function printToPdf(path, options, done) {
        if (typeof options === "function") { done = options; options = {}; }
        return job(view.printPdf(pathOf(path), options || {}), done);
    }
    function cancelExports() { return view.cancelExports(); }

    property var printWindow: null
    function print(options, done) {
        if (typeof options === "function") { done = options; options = {}; }
        return printWith(options || {}, "Print", done);
    }
    function printChords(options, done) {
        if (typeof options === "function") { done = options; options = {}; }
        return printWith(Object.assign({}, options || {}, { chords: true }), "Print Chords", done);
    }
    function printWith(options, title, done) {
        var app = form && form.app ? form.app : null;
        return new Promise(function (resolve) {
            function end(r) {
                resolve(r);
                if (typeof done === "function")
                    done(r);
                else if (!r.ok && !r.cancelled && app)
                    app.msgBox(r.error, "error", ["OK"]);
            }
            function cancelled() { end({ ok: false, cancelled: true, error: "cancelled", pages: 0, path: "", printer: "" }); }
            function intoFile(how) {
                var name = [view.info.artist, view.info.title].filter(function (s) { return !!s; }).join(" - ").replace(/[\/\x00-\x1f]/g, "_") || "Song";
                app.chooseSaveFile({ title: title, name: name + (options.chords ? " (chords)" : "") + ".pdf", suffix: "pdf", filters: ["PDF files (*.pdf)"] }, function (path) {
                    if (path === "")
                        cancelled();
                    else
                        printToPdf(path, how, function (r) { end(Object.assign({ cancelled: false, printer: "" }, r)); });
                });
            }
            if (!view.ready || !app) {
                end({ ok: false, cancelled: false, error: "There's no song loaded to print.", pages: 0, path: "", printer: "" });
                return;
            }
            if (app.testing) { // (nothing is printed: Test.choose says where its pages go)
                intoFile(options);
                return;
            }
            if (printWindow) {
                printWindow.requestActivate();
                cancelled();
                return;
            }
            printWindow = printDialog.createObject(player, { title: title, landscape: !!options.landscape, what: view.info.title, transientParent: form });
            printWindow.answered.connect(function (choice) {
                printWindow.destroy();
                printWindow = null;
                if (choice === null) {
                    cancelled();
                    return;
                }
                var how = Object.assign({}, options, { from: choice.from, to: choice.to, paper: choice.paper, landscape: choice.landscape });
                if (choice.printer === "") {
                    intoFile(how);
                    return;
                }
                var file = printerList.temporaryFile(), song = String(view.info.title);
                printToPdf(file, how, function (r) {
                    function told(ok, error) { end({ ok: ok, cancelled: false, error: error, pages: ok ? r.pages : 0, path: "", printer: choice.printer }); }
                    if (!r.ok) {
                        printerList.removeFile(file);
                        told(false, r.error);
                        return;
                    }
                    function sent(ok, error) {
                        printerList.sent.disconnect(sent);
                        printerList.removeFile(file);
                        told(ok, ok ? "" : choice.printer + ": " + error);
                    }
                    printerList.sent.connect(sent);
                    printerList.print(file, choice.printer, choice.copies, choice.paper, song);
                });
            });
            printWindow.visible = true;
        });
    }
    PrinterList { id: printerList }
    Component { id: printDialog; AppPrintWindow { printers: printerList } }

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
        if (event.modifiers & Qt.ShiftModifier) {
            if (event.key !== Qt.Key_Left && event.key !== Qt.Key_Right)
                return;
            extendLoop(event.key === Qt.Key_Right ? 1 : -1);
            event.accepted = true;
            return;
        }
        switch (event.key) {
        case Qt.Key_Space: if (!event.isAutoRepeat) toggle(); break;
        case Qt.Key_Right: nextBeat(); break;
        case Qt.Key_Left: prevBeat(); break;
        case Qt.Key_Down: nextLine(); break;
        case Qt.Key_Up: prevLine(); break;
        case Qt.Key_Home: seekBar(1); break;
        case Qt.Key_Backspace: toStart(); break;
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
                testing: !!(player.form && player.form.app && player.form.app.testing)
                soundFont: player.pathOf(player.soundFont)
                scrollX: flick.contentX
                scrollY: flick.contentY
                onLoaded: { flick.contentX = 0; flick.contentY = 0; player.announced = true; player.opened(); player.rendered(); }
                onFailed: player.failed()
                onLaidOut: (p) => { player.scrollTo(p); if (player.announced && ready) player.rendered(); }
                onCursorChanged: if (playing) player.follow()
                onStarted: player.playStarted()
                onPaused: player.playPaused()
                onStopped: player.playStopped()
                onFinished: player.playFinished()
                onLoopPassed: player.wentRound()
                onTrackSwitched: player.trackSwitched()
                onSoundFontLoaded: player.soundFontLoaded()
                onExportDone: (id, r) => player.finishJob(id, r)
                onExportProgress: (id, fraction) => {
                    var j = player.jobs[id];
                    if (j !== undefined && typeof j.progress === "function")
                        j.progress(fraction);
                }
                onPlayFailed: (why) => { player.playError = why; player.failed(); }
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
                onContentXChanged: player.scrolledByHand()
                onContentYChanged: player.scrolledByHand()
            }

            MouseArea {
                anchors.fill: parent
                enabled: !player.designMode && player.enabled
                property real pressX: 0
                property real pressY: 0
                property int pressBar: 0
                property bool selecting: false
                property bool doubled: false // (a double-click ends with a release too)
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
                onDoubleClicked: { doubled = true; player.play(); }
                onReleased: {
                    if (doubled) {
                        doubled = false;
                        selecting = false;
                        return;
                    }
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
                    if (view.playing && !(w.modifiers & Qt.ControlModifier))
                        player.heldAt = Date.now();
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
