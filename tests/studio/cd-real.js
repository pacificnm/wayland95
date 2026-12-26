// tests/studio/run.sh: App.cd on a real CD drive with a music CD in it (W95_CD_REAL=1): what's on
// it, and its shortest track ripped twice, carefully and fast: the same sound both times.
var out = Test.folder + "/rip/";
Test.wait(240000, function () { Test.check(false, "it took too long"); Test.done(); });
var d = App.cd.drives().filter(function (x) { return x.state === "audio" || x.state === "mixed"; })[0];
Test.check(!!d, "a drive with a music CD in it: " + JSON.stringify(App.cd.drives()));
App.cd.read(d.id).then(function (r) {
    Test.check(r.ok, "read: " + r.error);
    Test.log("disc " + r.discId + "  toc " + r.toc + "  mcn \"" + r.mcn + "\"  cd-text " + JSON.stringify(r.cdText));
    Test.check(/^[A-Za-z0-9._]{27}-$/.test(r.discId), "its MusicBrainz disc ID");
    Test.check(r.tracks.every(function (t) { return t.sectors > 0; }), r.tracks.length + " tracks, each with a length");
    var t = r.tracks.filter(function (x) { return x.audio; }).sort(function (a, b) { return a.sectors - b.sectors; })[0];
    var said = [];
    App.cd.rip(d.id, t.number, out + "a.wav", { careful: true }, function (p) { said.push(p); }).then(function (a) {
        Test.check(a.ok, "track " + t.number + " ripped carefully: " + a.error);
        Test.log(JSON.stringify(a) + "  " + (said[said.length - 1] || {}).speed);
        Test.equal([a.bytes, App.fileInfo(a.path).size], [t.sectors * 2352 + 44, t.sectors * 2352 + 44], "every sector of it");
        Test.check(said.length > 2 && said[said.length - 1].fraction === 1, "its progress: " + said.length + " times");
        Test.equal(App.audio.info(a.path).duration, t.duration, "its length");
        App.cd.rip(d.id, t.number, out + "b.wav", { careful: false }).then(function (b) {
            Test.log(JSON.stringify(b));
            Test.equal([b.ok, b.crc], [true, a.crc], "ripped again, fast: the same sound");
            Test.equal(App.listFiles(out, "*.part", true).length, 0, "no .part left");
            Test.done();
        });
    });
});
