// tests/studio/run.sh: App.tabs on the test files (tests/studio/fixtures): the same song in every
// format says the same, a piano part, files that aren't tabs, many at once, a cancel.
var DIR = "";   // (run.sh fills it in)
Test.wait(80000, function () { Test.check(false, "it took too long"); });

Test.equal(App.tabs.formats, ["gp3", "gp4", "gp5", "gpx", "gp", "musicxml", "xml", "mxl"], "formats");
Test.check(App.tabs.patterns.indexOf("*.gp5") >= 0, "patterns");
Test.check(App.tabs.isTabFile("~/a/Song.GP5") && App.tabs.isTabFile("b.mxl"), "isTabFile: by its name, any case");
Test.check(!App.tabs.isTabFile("song.mp3") && !App.tabs.isTabFile("gp5"), "isTabFile: not others");

var FORMATS = { "riff.gp3": "GP3", "riff.gp4": "GP4", "riff.gp5": "GP5", "riff.gpx": "GPX", "riff.gp": "GP8", "riff.musicxml": "MusicXML", "riff.mxl": "MusicXML" };
function checkRiff(name, r) {
    Test.check(r.ok && r.error === "", name + ": read (" + r.error + ")");
    if (!r.ok) return;
    Test.equal([r.format, r.path, r.title, r.subtitle, r.artist, r.words, r.tabber, r.copyright],
               [FORMATS[name], DIR + "/" + name, "Fixture Riff", "For the tests", "The Test Tones", "A. Writer", "C. Tabber", "Public domain"], name + ": its words");
    Test.equal([r.tempo, r.timeSignature, r.bars, r.instruments], [96, "4/4", 4, "Guitar, Bass, Drums"], name + ": tempo, time, bars, instruments");
    Test.equal(r.sections, [{ bar: 1, letter: "", text: "Intro" }, { bar: 2, letter: "", text: "Verse" }, { bar: 4, letter: "", text: "Outro" }], name + ": sections");
    var g = r.tracks[0], d = r.tracks[2];
    Test.equal([g.index, g.name, g.family, g.strings, g.tuning, g.tuningName, g.tuningLabel, g.capo, g.program, g.percussion],
               [0, "Lead Guitar", "Guitar", 6, [38, 45, 50, 55, 59, 64], "D A D G B E", "Drop D", 0, 29, false], name + ": the guitar");
    Test.equal([d.family, d.strings, d.tuning, d.tuningName, d.percussion], ["Drums", 0, [], "", true], name + ": the drums");
    Test.equal([r.embeddedAudio, r.embeddedSyncPoints], [false, 0], name + ": no recording in it");
    Test.check(r.size > 0 && /^\d{4}-\d\d-\d\dT/.test(r.modified), name + ": size and modified");
}

var here = true;
function each(names, then) {
    if (!names.length) { then(); return; }
    App.tabs.readInfo(DIR + "/" + names[0], function (r) {
        checkRiff(names[0], r);
        each(names.slice(1), then);
    });
    Test.check(here, "readInfo doesn't wait");
}

each(Object.keys(FORMATS), function () {
    App.tabs.readInfo(DIR + "/piano.xml").then(function (r) {
        Test.equal([r.ok, r.title, r.tracks.length, r.tracks[0].family, r.tracks[0].strings, r.timeSignature], [true, "Fixture Waltz", 1, "Keys", 0, "3/4"], "a piano part: Keys (and a Promise)");
        return App.tabs.readInfo(DIR + "/words.gp");
    }).then(function (r) {
        Test.check(!r.ok && r.error !== "" && r.format === "", "a text file named .gp: " + r.error);
        return App.tabs.readInfo(DIR + "/page.xml");
    }).then(function (r) {
        Test.check(!r.ok && r.error !== "" && r.format === "", "an .xml that isn't music: " + r.error);
        return App.tabs.readInfo(DIR + "/not-there.gp5");
    }).then(function (r) {
        Test.check(!r.ok && r.error !== "", "a file that isn't there: " + r.error);
        many();
    });
});

function many() {
    var paths = ["riff.gp5", "words.gp", "riff.mxl"].map(function (n) { return DIR + "/" + n; });
    var seen = [];
    App.tabs.readInfoMany(paths, function (p) { seen.push([p.index, p.count, p.path, p.info.ok]); }, function (r) {
        Test.equal(seen, [[0, 3, paths[0], true], [1, 3, paths[1], false], [2, 3, paths[2], true]], "readInfoMany: each in turn");
        Test.equal([r.ok, r.read, r.failed.length, r.failed[0].path, r.cancelled], [true, 2, 1, paths[1], false], "and what came of them");
        Test.check(r.failed[0].error !== "", "why one failed: " + r.failed[0].error);
        Test.check(!App.tabs.cancel(), "cancel(): nothing going on");
        App.tabs.readInfoMany([]).then(function (r) {
            Test.equal([r.ok, r.read, r.failed, r.cancelled], [true, 0, [], false], "none at all (a Promise)");
            stopped();
        });
    });
}

function stopped() {
    var files = App.listFiles(DIR + "/many", App.tabs.patterns, true), n = 0;
    Test.equal(files.length, 1000, "1,000 files to read");
    App.tabs.readInfoMany(files, function (p) {
        if (++n === 3) Test.check(App.tabs.cancel(), "cancel(): there was one");
    }, function (r) {
        Test.equal([n, r.ok, r.read, r.cancelled], [3, false, 3, true], "stopped after the third");
        var from = Date.now(), inTime = 0;
        App.tabs.readInfoMany(files, function (p) { ++inTime; }, function (r) {
            var s = (Date.now() - from) / 1000;
            Test.equal([inTime, r.read, r.failed.length], [1000, 1000, 0], "all 1,000 read");
            Test.check(s < 60, "in " + s.toFixed(1) + " s");
            Test.done();
        });
        App.tabs.readInfo(DIR + "/riff.gp", function (one) { Test.check(one.ok && inTime < 1000, "a single file doesn't wait for them (" + inTime + " read)"); });
    });
}
