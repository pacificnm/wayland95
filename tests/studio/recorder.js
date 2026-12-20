// tests/studio/run.sh: the Recorder, the Waveform and App.audio on a made-up side of a
// record (make-side.py: 2 s of lead-in groove, songs of 6, 5 and 4 s with gaps of 2 and
// 1.2 s, 3 s of run-out): recorded from it (Test.recordFrom, 20 times real time) until
// the run-out's silence, its meters; the gaps found; the file's outline; markers
Test.recordFrom("side.wav", { speed: 20 });
var form1 = App.form("Form1");
var rec = form1.element("rec1"), live = form1.element("live"), file = form1.element("file");
Test.equal(rec.devices.length, 1, "a test run's one device: the WAV");
Test.check(rec.start("out/a.wav"), "start: recording");
Test.equal([rec.recording, rec.listening], [true, true], "recording, and listening");
Test.wait(2500, function () {
    Test.equal(form1.said.slice(-1)[0], "stopped", "the silence event after the last song: stopped there");
    Test.check(rec.elapsed > 20500 && rec.elapsed < 24500, "about 22 s recorded (" + rec.elapsed + ")");
    Test.check(Math.abs(rec.peakLeftDb + 12) < 0.3, "the left's peak: -12 dBFS (" + rec.peakLeftDb.toFixed(2) + ")");
    Test.check(rec.peakRightDb < rec.peakLeftDb - 1, "the right is quieter (" + rec.peakRightDb.toFixed(2) + ")");
    Test.equal(rec.clipped, 0, "nothing clipped");
    Test.check(rec.correlation > 0.2 && rec.correlation < 0.95, "stereo: the two sides alike but not the same (" + rec.correlation.toFixed(2) + ")");
    Test.check(live.duration > 20000, "the live Waveform has its outline (" + live.duration + " ms)");
    var info = App.audio.info("out/a.wav");
    Test.equal([info.ok, info.channels, info.bits, info.sampleRate], [true, 2, 24, 44100], "the WAV: 24-bit stereo, 44.1 kHz");
    Test.equal(info.durationMs, rec.elapsed, "the WAV is as long as what was recorded");
    App.audio.analyze("side.wav", function (r) {
        Test.equal(r.ok, true, "analyze: ok");
        Test.equal(r.gaps.length, 2, "two gaps between three songs");
        Test.check(Math.abs(r.gaps[0].splitMs - 9000) <= 100 && Math.abs(r.gaps[1].splitMs - 15600) <= 100,
                   "split in the middle of each (" + r.gaps.map(function (g) { return g.splitMs; }) + ")");
        Test.equal([r.gaps[0].lengthMs, r.gaps[1].lengthMs], [2000, 1200], "their lengths");
        Test.check(r.gaps[0].score > r.gaps[1].score, "the longer gap is the surer");
        Test.check(r.noiseFloorDb < -55 && r.noiseFloorDb > -65, "the noise floor from the lead-in (" + r.noiseFloorDb + ")");
        Test.equal([r.musicStartMs, r.musicEndMs], [2000, 20200], "where the music starts and ends");
        Test.equal(r.envelope.length, 464, "a loudness each 50 ms");
        App.audio.analyze("side.wav", { minGapMs: 1500 }, function (r2) {
            Test.equal(r2.gaps.length, 1, "minGapMs 1500: only the 2 s gap");
            App.audio.analyze("nope.wav", function (r3) {
                Test.equal(r3.ok, false, "a file that isn't there: not ok, " + r3.error);
                file.source = "side.wav";
                Test.wait(700, function () {
                    Test.equal(file.duration, 23200, "the Waveform read the file");
                    Test.equal(App.fileInfo("side.wav.peaks").exists, true, "its outline kept beside it");
                    Test.equal(file.addMarker(9000, "A2"), 0, "a marker added");
                    file.addMarker(2000, "A1");
                    Test.equal(file.markers.map(function (m) { return m.label; }), ["A1", "A2"], "markers in time order");
                    file.removeMarker(0);
                    Test.equal(file.markers.length, 1, "a marker taken away");
                    file.zoomTo(5000, 10000);
                    Test.equal([file.viewStart, file.viewLength], [5000, 5000], "zoomed in");
                    file.zoomAll();
                    Test.equal(file.viewLength, 0, "all of it again");
                    Test.done();
                });
            });
        });
    });
});
