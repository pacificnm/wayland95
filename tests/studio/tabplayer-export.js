// A TabPlayer's pages, MIDI and sound files, from the little song in
// tests/studio/fixtures. run.sh sets DIR.
var DIR = "";
var f = Test.form("Main"), t = Test.element(f, "tabs1"), O = Test.folder;

function near(a, b, by, what) { Test.check(Math.abs(a - b) <= by, what + ": " + a + ", not " + b); }
function waitFor(ready, ms, what) {
    return new Promise(function (done) {
        (function look() {
            if (ready() || ms <= 0) { Test.check(ready(), what); done(); return; }
            ms -= 20;
            Test.wait(20, look);
        })();
    });
}
function size(p) { return App.fileInfo(p).size; }
function there(p) { return App.fileInfo(p).exists; }
var called = 0, fractions = [], full, first;
Test.wait(50000, function () { Test.check(false, "it got to the end"); });

waitFor(function () { return t.loaded; }, 5000, "the song is read").then(function () {
    full = t.duration;
    var p = t.printToPdf(O + "/tab.pdf", { paper: "A4" }, function (r) { called += 1; });
    Test.equal(t.exporting, true, "exporting");
    return p;
}).then(function (r) {
    Test.equal([r.ok, r.error, r.path, r.pages, r.allPages], [true, "", O + "/tab.pdf", 1, 1], "printToPdf");
    Test.equal([size(r.path) === r.bytes, r.bytes > 2000, there(r.path + ".part")], [true, true, false], "the file, whole");
    Test.equal([called, t.exporting], [1, false], "the callback, then the Promise");
    return t.printToPdf(O + "/big.pdf", { paper: "a5", landscape: true, zoom: 200, viewMode: "Tab", tracks: [0] });
}).then(function (r) {
    Test.equal(called, 1, "called once");
    Test.check(r.ok && r.pages > 1, "bigger, on smaller paper: " + r.pages + " pages");
    first = r.pages;
    return t.printToPdf(O + "/some.pdf", { paper: "A5", landscape: true, zoom: 200, viewMode: "Tab", tracks: [0], from: 2, to: 2 });
}).then(function (r) {
    Test.equal([r.pages, r.allPages], [1, first], "one page of them");
    return t.printToPdf(O + "/none.pdf", { from: 9 });
}).then(function (r) {
    Test.equal([r.ok, r.error, there(O + "/none.pdf")], [false, "Can't write none.pdf: there's no page 9: it has 1", false], "a page it hasn't");
    return t.printToPdf(O + "/none.pdf", { tracks: [] });
}).then(function (r) {
    Test.equal(r.ok, false, r.error);
    return t.printToPdf(O + "/chords.pdf", { chords: true });
}).then(function (r) {
    Test.equal([r.ok, r.pages], [true, 1], "the chords and words");

    // the Print dialog: a test's answer is where its pages go
    Test.choose(O + "/printed.pdf");
    return t.print();
}).then(function (r) {
    Test.equal([r.ok, r.cancelled, r.pages, there(O + "/printed.pdf")], [true, false, 1, true], "print");
    return t.printChords();
}).then(function (r) {
    Test.equal([r.ok, r.cancelled], [false, true], "printChords, cancelled");

    return t.exportMidi(O + "/riff.mid", {});
}).then(function (r) {
    Test.equal([r.ok, r.tracks, size(r.path) === r.bytes], [true, t.trackList.length, true], "exportMidi");
    first = r.bytes;
    t.setTrackMute(0, true);
    return t.exportMidi(O + "/less.mid", { onlyPlaying: true });
}).then(function (r) {
    Test.check(r.ok && r.tracks === t.trackList.length - 1 && r.bytes < first, "onlyPlaying leaves out the muted: " + r.tracks);
    t.resetMix();
    return t.exportMidi(DIR + "/riff.gp", {});
}).then(function (r) {
    Test.equal(r.error, "Can't write riff.gp: that's the song's own file", "never over the song itself");
    return t.exportMidi(O + "/nowhere/riff.mid", {});
}).then(function (r) {
    Test.equal(r.error, "Can't write riff.mid: the folder " + O + "/nowhere isn't there", "a folder that isn't there");
    if (t.soundFontName === "") {
        Test.log("no SoundFont here: no sound to render");
        return null;
    }
    return t.renderAudio(O + "/riff.wav", {}, function (p) { fractions.push(p); }, function (r) { called += 1; }).then(function (r) {
        Test.equal([r.ok, r.error, size(r.path) === r.bytes], [true, "", true], "renderAudio");
        var i = App.audio.info(r.path);
        Test.equal([i.format, i.sampleRate, i.channels, i.bits], ["WAV", 44100, 2, 16], "a WAV");
        near(i.duration, r.duration, 1, "as long as it says");
        Test.check(r.duration >= full && r.duration < full + 9000, "the song and its last notes: " + r.duration + " of " + full);
        Test.check(fractions.length > 3 && fractions.length <= 100 && fractions[fractions.length - 1] === 1, "progress: " + fractions.length + " times");
        var sorted = fractions.slice().sort(function (a, b) { return a - b; });
        Test.equal(fractions.join() === sorted.join(), true, "always onward");
        return App.audio.levelReport(r.path);
    }).then(function (r) {
        Test.check(r.peak.left < 0 && r.peak.left > -30, "there's music in it: peak " + r.peak.left + " dBFS");
        return t.renderAudio(O + "/fast.wav", { speed: 200, sampleRate: 22050 });
    }).then(function (r) {
        Test.check(r.duration >= full / 2 && r.duration < full, "twice as fast: " + r.duration);
        Test.equal(App.audio.info(r.path).sampleRate, 22050, "sampleRate");
        return t.renderAudio(O + "/quiet.wav", { mix: t.trackList.map(function (x) { return { index: x.index, volume: 100, mute: true, solo: false }; }) });
    }).then(function (r) {
        Test.equal(r.ok, true, "every track muted");
        return App.audio.levelReport(r.path);
    }).then(function (r) {
        Test.check(!(r.peak.left > -80), "silence: " + r.peak.left);
        var p = t.renderAudio(O + "/not.wav", { speed: 25, sampleRate: 96000 });
        Test.equal(t.cancelExports(), true, "cancelExports");
        return p;
    }).then(function (r) {
        Test.equal([r.ok, r.error, there(O + "/not.wav"), there(O + "/not.wav.part")], [false, "cancelled", false, false], "cancelled: no file left");
    });
}).then(function () {
    Test.equal([t.cancelExports(), t.exporting, t.isPlaying, t.position.tick], [false, false, false, 0], "nothing left going, and the player as it was");
    t.load(DIR + "/words.gp");
    return t.exportMidi(O + "/no.mid", {});
}).then(function (r) {
    Test.equal(r.error, "Can't write no.mid: there's no song loaded", "no song");
    Test.done();
}).catch(function (e) { Test.check(false, "an error: " + e + " " + (e && e.stack)); Test.done(); });
