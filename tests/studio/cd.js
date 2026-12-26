// tests/studio/run.sh: App.cd on made-up CD drives (Test.fakeCd): drives and watch, read (the toc and
// disc ID with and without a data track, CD-Text, barcode), rip (the WAV, progress, bad spots, a track
// that can't be read, data, busy, cancel, the CD taken out), eject. tests/studio/cd-real.js: a real one.
var F = Test.folder;
Test.wait(40000, function () { Test.check(false, "it took too long"); Test.done(); });
function parts() { return App.listFiles(F, "*.part", true).length; }

var calls = [];
var watch = App.cd.watch(function (d) { calls.push(d.map(function (x) { return x.state; }).join()); });
Test.equal(App.cd.drives(), [], "a test run has no CD drives of its own");
var cd = Test.fakeCd({ tracks: [2000, 3000, 1000], data: true, mcn: "5012345678900", badSectors: { 2: 3 }, unreadable: [3],
                       cdText: { title: "Album", artist: "Band", tracks: [{ title: "One" }, { title: "Two", artist: "Guest" }] } });
Test.equal(App.cd.drives().map(function (d) { return [d.id, d.vendor, d.state, d.problem]; }), [[cd.id, "HL-DT-ST", "mixed", ""]], "the made-up drive, with music and data");
cd.remove();
cd.insert();
Test.equal(calls, ["mixed", "empty", "mixed"], "watch: called as the CD comes and goes");

var steps = [], progress = [];
App.cd.read(cd.id).then(function (r) {
    Test.equal([r.ok, r.error, r.mcn], [true, "", "5012345678900"], "read: its barcode");
    Test.equal(r.tracks.map(function (t) { return [t.number, t.audio, t.start, t.sectors, t.duration]; }), [[1, true, 150, 150, 2000], [2, true, 300, 225, 3000],
                          [3, true, 525, 75, 1000], [4, false, 12000, 750, 10000]],
               "its tracks: the gap before the data isn't track 3's");
    Test.equal(r.toc, "1 3 600 150 300 525", "the toc: the music's only, its lead-out before the data");
    Test.check(/^[A-Za-z0-9._]{27}-$/.test(r.discId), "a disc ID: " + r.discId);
    Test.equal([r.cdText.title, r.cdText.tracks[1].title, r.cdText.tracks[1].artist, r.cdText.tracks.length], ["Album", "Two", "Guest", 4], "its CD-Text");
    Test.fakeCd({ tracks: [2000, 3000, 1000] });
    return App.cd.read("fake-cd-2").then(function (plain) {
        Test.equal([plain.toc, plain.discId, plain.cdText, plain.mcn], [r.toc, r.discId, null, ""], "the same music without the data: the same disc ID");
    });
}).then(function () {
    return App.cd.rip(cd.id, 1, F + "/a b/01.wav", { careful: true }, function (p) { progress.push(p.fraction); });
}).then(function (r) {
    Test.equal([r.ok, r.error, r.cancelled, r.path, r.bytes, r.duration, r.badSectors], [true, "", false, F + "/a b/01.wav", 150 * 2352 + 44, 2000, 0], "rip: track 1, its folder made");
    var i = App.audio.info(r.path);
    Test.equal([i.sampleRate, i.channels, i.duration, App.fileInfo(r.path).size], [44100, 2, 2000, r.bytes], "a CD-quality WAV");
    Test.check(/^[0-9A-F]{8}$/.test(r.crc), "its CRC: " + r.crc);
    Test.equal([progress[0], progress[progress.length - 1]], [0, 1], "progress from 0 to 1, all of it before the answer");
    var crc = r.crc;
    return App.cd.rip(cd.id, 1, F + "/again.wav").then(function (r2) {
        Test.equal(r2.crc, crc, "again: the same sound");
        return App.cd.rip(cd.id, 2, F + "/a b/02.wav");
    });
}).then(function (r) {
    Test.equal([r.ok, r.badSectors], [true, 3], "a track with bad spots: ripped, and said");
    App.writeTextFile(F + "/a b/03.wav", "the one before");
    return App.cd.rip(cd.id, 3, F + "/a b/03.wav");
}).then(function (r) {
    Test.equal([r.ok, r.error, App.readTextFile(F + "/a b/03.wav").text, parts()], [false, "the disc can't be read at 0:00", "the one before", 0], "a track that can't be read: what was there stays, no .part");
    return App.cd.rip(cd.id, 4, F + "/x.wav");
}).then(function (r) {
    Test.equal(r.error, "track 4 is data, not music", "a data track");
    return App.cd.rip(cd.id, 9, F + "/x.wav");
}).then(function (r) {
    Test.equal(r.error, "there's no track 9 on the CD", "no such track");
    return App.cd.rip(cd.id, 1, "/tmp/not-in-test-folder.wav");
}).then(function (r) {
    Test.check(!r.ok && /only into Test.folder/.test(r.error) && !App.fileInfo("/tmp/not-in-test-folder.wav").exists, r.error);
    return App.cd.read("sr99");
}).then(function (r) {
    Test.equal(r.error, "the CD drive was unplugged (or there's no drive \"sr99\")", "no such drive");
    Test.equal(App.cd.cancel(), false, "cancel with nothing going on");
    // a slow drive: cancelled, busy, the CD taken out
    cd.insert({ tracks: [20000], speed: 4 });
    var p = App.cd.rip(cd.id, 1, F + "/slow.wav");
    App.cd.rip(cd.id, 1, F + "/two.wav").then(function (b) { Test.equal(b.error, "busy: the drive is ripping a track", "one thing at a time"); });
    App.cd.eject(cd.id).then(function (b) { Test.equal(b.error, "busy: the drive is ripping a track", "eject waits too"); });
    Test.wait(400, function () { Test.equal([parts(), App.cd.cancel()], [1, true], "ripping into a .part; cancelled"); });
    return p;
}).then(function (r) {
    Test.equal([r.ok, r.cancelled, App.fileInfo(F + "/slow.wav").exists, parts()], [false, true, false, 0], "cancel: nothing left behind");
    var p = App.cd.rip(cd.id, 1, F + "/slow.wav");
    Test.wait(300, function () { cd.remove(); });
    return p;
}).then(function (r) {
    Test.equal([r.ok, r.cancelled, r.error, parts()], [false, false, "the CD was taken out", 0], "the CD taken out in the middle");
    return App.cd.read(cd.id);
}).then(function (r) {
    Test.equal(r.error, "there's no CD in the drive", "read with no CD");
    cd.insert({ data: true });
    Test.equal(App.cd.drives()[0].state, "data", "a data disc");
    return App.cd.read(cd.id);
}).then(function (r) {
    Test.equal(r.error, "there's no music on it (a data disc)", r.error);
    calls = [];
    return App.cd.eject(cd.id, function (e) { steps.push(e.ok); });
}).then(function (r) {
    Test.equal([r.ok, steps, App.cd.drives()[0].state], [true, [true], "open"], "eject: the function called too; the drive's open");
    Test.wait(50, function () {
        Test.equal(calls, ["open,audio"], "watch: said");
        watch.stop();
        Test.done();
    });
}).catch(function (e) { Test.check(false, "threw: " + e); Test.done(); });
