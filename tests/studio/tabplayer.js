// The TabPlayer element on the little song in tests/studio/fixtures (4 bars:
// bars 2 and 3 are repeated, so it plays 1 2 3 2 3 4), in every format.
// run.sh sets DIR; tabplayer-project.py makes the form.
var DIR = "";

function wait(ms) { return new Promise(function (done) { Test.wait(ms, done); }); }
function waitFor(ready, ms, what) {
    return new Promise(function (done) {
        (function look() {
            if (ready() || ms <= 0) { Test.check(ready(), what); done(); return; }
            ms -= 20;
            Test.wait(20, look);
        })();
    });
}

var f = Test.form("Main"), t = Test.element(f, "tabs1");
function said() { var s = f.said.join(" | "); f.said = []; return s; }

// (held open until Test.done(): between two promises nothing's waiting, which would end it)
Test.wait(40000, function () { Test.check(false, "it got to the end"); });

waitFor(function () { return t.loaded; }, 5000, "the form's Source is read").then(function () {
    Test.check(said().indexOf("loaded 4") >= 0, "its loaded event, with 4 bars");
    Test.equal(t.error, "", "no error");
    Test.equal(t.info.title, "Fixture Riff", "info.title");
    Test.equal(t.info.format, "GP8", "info.format");
    Test.check(t.info.durationMs > 0 && t.info.durationMs === t.duration, "how long it is: " + t.duration);
    Test.equal(t.sections.map(function (s) { return s.bar; }), [1, 2, 4], "sections");
    Test.equal(t.trackList[0].tuning, [38, 45, 50, 55, 59, 64], "the first track's tuning");
    Test.equal(t.trackList[0].hasLyrics, true, "it has lyrics");
    Test.equal(t.tracks, [0], "the first track is shown");
    Test.equal(t.position, { bar: 1, beat: 1, ms: 0, tick: 0 }, "the cursor is at the beginning");
    Test.equal(t.tempo, 96, "the tempo there");

    // the cursor
    t.nextBeat();
    Test.equal([t.position.bar, t.position.beat, t.position.ms], [1, 2, 625], "a beat on");
    Test.equal(said().indexOf("at 1.2") >= 0, true, "positionChanged");
    t.prevBeat(); t.prevBeat();
    Test.equal(t.position.tick, 0, "and back, not past the beginning");
    t.seekBar(2);
    Test.check(said().indexOf("bar 2") >= 0, "seekBar: barChanged");
    var bars = [];
    for (var i = 0; i < 40; ++i) {
        if (bars[bars.length - 1] !== t.position.bar) bars.push(t.position.bar);
        t.nextBeat();
    }
    Test.equal(bars, [2, 3, 2, 3, 4], "beat by beat it goes round the repeat");
    t.seekBar(99);
    Test.equal(t.position.bar, 4, "seekBar past the end: the last bar");
    Test.equal(t.tempo, 120, "the tempo there");
    t.seekMs(-5);
    Test.equal(t.position.tick, 0, "seekMs before the beginning");
    t.seekMs(1e12);
    Test.equal(t.position.bar, 4, "seekMs past the end");
    t.seekMs(NaN); t.seekBar("x");
    Test.equal(t.position.bar, 4, "not a number: it stays");
    t.stop();
    Test.equal(t.position.bar, 1, "stop: the beginning");
    said();
    Test.click(f, "tabs1", 3);
    Test.equal(said(), "at 3.1 | bar 3 | clicked 3.1", "a click on bar 3");

    // selection
    Test.equal(t.selection, null, "nothing is selected");
    t.selectBarRange(3, 2);
    Test.equal([t.selection.start, t.selection.end], [2, 3], "bars selected");
    t.clearSelection();
    Test.equal(t.selection, null, "and not");

    // how it's shown: each is drawn once however many things change
    f.said = [];
    t.viewMode = "Tab + Score"; t.layout = "Horizontal"; t.theme = "Dark"; t.zoomIn(); t.tracks = [0, 1];
    Test.equal(t.zoom, 110, "zoomIn");
    return wait(100);
}).then(function () {
    Test.equal(said(), "rendered", "several changes, one rendered");
    Test.equal(t.tracks, [0, 1], "two tracks");
    Test.equal(t.position.bar, 3, "the cursor stays");
    t.zoomReset(); t.zoomOut();
    Test.equal(t.zoom, 90, "zoomOut");
    t.tracks = [7, 1, 1];
    Test.equal(t.tracks, [1], "a track that isn't there is left out");
    t.tracks = [];
    return wait(50);
}).then(function () {
    t.nextBeat(); t.nextLine(); t.scrollToCursor();
    Test.check(true, "no track shown: nothing goes wrong");

    // files that can't be opened
    f.said = [];
    t.load(DIR + "/words.gp");
    Test.equal([t.loaded, t.barCount, t.selection], [false, 0, null], "another file: the last one is gone at once");
    return waitFor(function () { return t.error !== ""; }, 5000, "a file that isn't a tab");
}).then(function () {
    Test.check(t.error.indexOf("Can't open words.gp: ") === 0, t.error);
    Test.check(said().indexOf("failed Can't open words.gp") >= 0, "its failed event");
    t.source = DIR + "/not-there.gp";
    return waitFor(function () { return t.error.indexOf("not-there") > 0; }, 5000, "a file that isn't there");
}).then(function () {
    // every format; the last of several asked for at once is the one that's shown
    f.said = [];
    ["gp3", "gp4", "gp5", "gpx", "musicxml", "mxl"].forEach(function (x) { t.load(DIR + "/riff." + x); });
    return waitFor(function () { return t.loaded; }, 5000, "the last of six files");
}).then(function () {
    Test.equal(t.info.format, "MusicXML", "the last one's shown");
    Test.equal(f.said.filter(function (s) { return s.indexOf("loaded") === 0; }).length, 1, "loaded once");
    var next = ["gp3", "gp4", "gp5", "gpx"];
    function one() {
        if (!next.length) return;
        var x = next.shift();
        t.load(DIR + "/riff." + x);
        return waitFor(function () { return t.loaded; }, 5000, x).then(function () {
            Test.equal([t.barCount, t.error], [4, ""], x + " after a file that failed");
        }).then(one);
    }
    return one();
}).then(function () {
    t.source = "";
    Test.equal([t.loaded, t.barCount, t.error], [false, 0, ""], "no Source: empty");
    Test.done();
}).catch(function (e) { Test.check(false, "an error: " + e + " " + (e && e.stack)); Test.done(); });
