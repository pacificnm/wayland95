// Test.makeSide and Test.folder (tests/studio/run.sh): made-up record sides in
// the test's own folder, what App.audio finds in them, and makeFolder real
// inside Test.folder only. OUTSIDE: a folder that must not be made.
Test.check(Test.folder !== "" && App.system.makeFolder(Test.folder + "/album/sides"), "Test.folder: a real folder, makeFolder in it");
App.system.info({ paths: [Test.folder + "/album/sides", Test.folder + "/not-made"] }, function (info) {
    Test.equal([info.paths[Test.folder + "/album/sides"].exists, info.paths[Test.folder + "/not-made"].exists], [true, false],
               "inside Test.folder, info says what's really there");
});
Test.check(App.system.makeFolder(OUTSIDE), "outside it makeFolder only pretends (true)");
var SIDE = Test.makeSide("side.wav"), MONO = Test.makeSide("mono.wav", { mono: true }),
    CLIP = Test.makeSide("clip.wav", { clip: [1] }), QUIET = Test.makeSide("quiet.wav", { gain: -40 });
Test.equal(SIDE, Test.folder + "/side.wav", "makeSide's path: in Test.folder");
var i = App.audio.info(SIDE);
Test.equal([i.ok, i.sampleRate, i.channels, i.bits, i.duration], [true, 44100, 2, 16, 26000], "the side: 26 s, 44.1 kHz, 16-bit stereo");
var hi = App.audio.info(Test.makeSide("hi.wav", { bits: 24, rate: 48000, length: 5000, tracks: [[1000, 4000]], dips: [], clicks: [] }));
Test.equal([hi.sampleRate, hi.bits, hi.duration], [48000, 24, 5000], "options: 24-bit, 48 kHz, 5 s");
var bad = "";
try { Test.makeSide("../out.wav"); } catch (e) { bad = String(e); }
Test.check(/a file's name/.test(bad), "a name with a folder in it is refused: " + bad);
try { Test.makeSide("x.wav", { bits: 12 }); bad = ""; } catch (e) { bad = String(e); }
Test.check(/bits is 16 or 24/.test(bad), "a wrong option is said: " + bad);
App.audio.analyze(SIDE, function (r) {
    var g = r.gaps;
    Test.equal(g.length, 2, "analyze: 2 gaps");
    Test.check(g.length === 2 && g[0].time >= 8000 && g[0].time <= 10000 && g[1].time >= 16000 && g[1].time <= 17200,
               "one inside 8.0-10.0 s, one inside 16.0-17.2 s: " + JSON.stringify(g.map(function (x) { return x.time; })));
    Test.check(r.noiseFloor >= -69.9 && r.noiseFloor <= -60.0, "the noise floor between -69.9 and -60.0 dBFS: " + r.noiseFloor.toFixed(1));
    Test.check(Math.abs(r.leadIn - 2000) <= 100 && Math.abs(r.runOut - 22000) <= 100, "lead-in about 2000, run-out about 22000: " + r.leadIn + ", " + r.runOut);
    Test.check(Math.abs(r.peak + 6) < 0.5, "peak about -6 dBFS: " + r.peak.toFixed(2));
    App.audio.analyze(QUIET, function (q) {
        Test.check(q.peak < -40, "the quiet side 40 dB down: " + q.peak.toFixed(1));
        Test.done();
    });
});
