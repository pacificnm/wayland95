// tests/studio/run.sh: the Recorder, the Waveform and App.audio.analyze, in a
// test run of recorder.w95proj (recorder-project.py), recording from the
// prepared sides make-side.py makes: SIDE (stereo, left and right differ),
// MONO, CLIP (track 2 at full scale); OUT is where it records to.
// (Each recording plays its side 8 times as fast as it would.)
var f = Test.form("Main");
var rec = Test.element(f, "recorder1"), live = Test.element(f, "liveWave"), wave = Test.element(f, "fileWave");
var vis = Test.element(f, "vis1"), player = Test.element(f, "player1");
function near(v, want, by) { return Math.abs(v - want) <= by; }
function said(s) { return f.said.filter(function (x) { return x.indexOf(s) === 0; }); }

// --- no device in a test run, until it's given a WAV
Test.equal(rec.start(OUT), false, "a test run with no WAV to record from: start() is false");
Test.check(/Test\.recordFrom/.test(rec.errorString), "... and says how: " + rec.errorString);
Test.equal(said("failed").length, 1, "... and its failed event");
Test.check(rec.sources.length >= 1 && /Scarlett/.test(rec.sources[0].description), "sources: a test run's made-up devices, the USB interface first");
Test.check(vis.analyzer === rec.analyzer, "a Visualizer with the Recorder as its Player shows it");

// --- a take with nowhere to write: pause, resume
Test.recordFrom(MONO, 8);
Test.equal(rec.start(""), true, "start(\"\"): the meters and the numbers, no file");
Test.equal([rec.status, rec.isRecording, rec.fromFile], ["recording", true, true], "recording, from the prepared WAV");
Test.wait(700, function () {
    Test.check(rec.elapsed > 2500, "elapsed goes on (8 times as fast): " + rec.elapsed);
    Test.check(rec.levelLeft > 0.6 && rec.levelRight > 0.6, "the meters move: " + rec.levelLeft.toFixed(2) + " " + rec.levelRight.toFixed(2));
    Test.check(rec.levels.some(function (v) { return v > 0.3; }), "the spectrum (levels) moves");
    rec.pause();
    var at = rec.elapsed;
    Test.equal([rec.status, rec.isPaused, said("paused").length], ["paused", true, 1], "pause(): paused, and its event");
    Test.wait(300, function () {
        Test.equal(rec.elapsed, at, "paused: elapsed stands still");
        rec.resume();
        Test.equal(rec.status, "recording", "resume(): recording again");
        Test.wait(300, function () {
            rec.stop();
            Test.check(rec.correlation > 0.99, "a mono side: left and right the same (correlation " + rec.correlation.toFixed(3) + ")");
            Test.equal([rec.status, rec.clipped], ["stopped", 0], "stop(): stopped; nothing clipped");
            clipTake();
        });
    });
});

// --- a side recorded too hot
function clipTake() {
    Test.recordFrom(CLIP, 8);
    rec.start("");
    Test.wait(1700, function () {
        Test.check(rec.clipped > 100, "clipped: the samples at full scale (" + rec.clipped + ")");
        Test.check(rec.clipLeft && !rec.clipRight, "the left clip light is on (the right channel isn't at full scale)");
        Test.check(rec.peak > -0.1, "peak: 0 dBFS (" + rec.peak.toFixed(2) + ")");
        rec.stop();
        sideTake();
    });
}

// --- a whole side, into OUT, stopping itself in the run-out groove
function sideTake() {
    Test.recordFrom(SIDE, 8);
    f.said = [];
    Test.equal(rec.start(OUT), true, "start(path): recording a side");
    Test.check(live.live, "the Waveform with it as its Recorder draws it as it records");
    Test.wait(1200, function () {
        Test.check(live.soundLength > 5000 && live.duration === 30000, "... growing (" + live.soundLength + " ms of its 30 s Length)");
        Test.check(rec.waveform.length > 40, "waveform: the take so far, 10 points a second (" + rec.waveform.length + ")");
        Test.check(App.fileInfo(OUT).size > 44 + 44100 * 6, "the WAV is written as it records (" + App.fileInfo(OUT).size + " bytes)");
        var head = App.audio.info(OUT);
        Test.check(head.ok && head.duration > 2000, "... and it's a WAV already, its header made right as it goes (" + head.duration + " ms)");
        waitStopped(0);
    });
}
function waitStopped(n) {
    if (rec.status === "stopped" || n > 40)
        return afterSide();
    Test.wait(200, function () { waitStopped(n + 1); });
}
function afterSide() {
    var s = said("silence");
    Test.equal(s.length, 1, "the silence event: 2 s under -50 dBFS after 20 s");
    var at = s.length ? Number(s[0].split(" ")[2]) : 0;
    Test.check(at >= 23500 && at <= 25500, "... in the run-out groove (at " + at + " ms; it starts at 22 s)");
    var info = App.audio.info(OUT);
    Test.equal([info.sampleRate, info.bits, info.channels], [44100, 24, 2], "the WAV: 44.1 kHz, 24-bit, stereo");
    Test.check(near(info.duration, rec.elapsed, 30), "... as long as elapsed (" + info.duration + ", " + rec.elapsed + ")");
    Test.check(near(rec.peakLeft, -6, 0.3) && near(rec.peakRight, -9.1, 0.4), "peaks: left -6, right -9 dBFS (" + rec.peakLeft.toFixed(1) + ", " + rec.peakRight.toFixed(1) + ")");
    Test.check(rec.rmsLeft > -20 && rec.rmsRight > -25, "rms: signal on both channels (" + rec.rmsLeft.toFixed(1) + ", " + rec.rmsRight.toFixed(1) + ")");
    Test.check(Math.abs(rec.correlation) < 0.2, "left and right differ (correlation " + rec.correlation.toFixed(3) + ")");
    Test.equal(rec.clipped, 0, "nothing clipped");
    Test.check(App.fileInfo(OUT + ".peaks").exists, "its peaks file is written beside it (side.wav.peaks)");

    App.audio.analyze(OUT, { minGap: 800 }).then(function (r) {
        Test.check(r.ok, "App.audio.analyze: " + (r.error || "ok"));
        Test.check(near(r.noiseFloor, -60, 2), "the noise floor, from the lead-in groove: " + r.noiseFloor + " dBFS");
        Test.check(near(r.leadIn, 2000, 100) && near(r.runOut, 22000, 100), "the music from " + r.leadIn + " to " + r.runOut + " ms");
        Test.equal(r.gaps.length, 2, "two gaps (not the 0.4 s dip in track 2, not the lead-in or run-out)");
        var g = r.gaps;
        Test.check(g.length === 2 && g[0].start >= 7900 && g[0].end <= 10100 && g[0].time > 8000 && g[0].time < 10000,
                   "the first, 8 to 10 s, the pop in it let go: " + JSON.stringify(g[0]));
        Test.check(g.length === 2 && near(g[1].length, 1200, 100) && g[1].time > 16000 && g[1].time < 17200, "the second, 16 to 17.2 s: " + JSON.stringify(g[1]));
        Test.check(g.length === 2 && g[0].score > g[1].score && g[0].depth > 30, "scores: the longer gap's higher; depth in dB under the music");
        Test.check(r.envelope.length === Math.ceil(r.duration / 50) && r.windowMs === 50, "the envelope: each 50 ms, in dBFS (" + r.envelope.length + ")");
        App.audio.analyze("/nowhere/side.wav", function (bad) {
            Test.check(!bad.ok && bad.error !== "" && bad.gaps.length === 0, "a file that isn't there: ok false and why");
            waveformChecks(r);
        });
    });
}

// --- the Waveform of the file
function waveformChecks(r) {
    wave.file = OUT;
    Test.wait(800, function () {
        Test.check(wave.ready && said("loaded").length === 1, "a WAV's Waveform: its loaded event");
        Test.check(near(wave.soundLength, r.duration, 20), "soundLength: the file's (" + wave.soundLength + ")");
        Test.check(wave.peakAt(5000) > 0.4 && wave.peakAt(9500) < 0.05, "peakAt: loud in a track, quiet in a gap");
        var q = wave.quietestNear(9600, 1000);
        Test.check(q >= 8600 && q <= 10000 && Math.abs(q - 9000) > 30, "quietestNear: a quiet point near, not the pop (" + q + ")");
        Test.check(near(wave.timeAt(wave.xAt(12345)), 12345, 60), "timeAt and xAt");
        wave.markers = r.gaps.map(function (gp, i) { return { time: gp.time, label: "A" + (i + 2) }; });
        var i = wave.addMarker(20000, "A4");
        Test.equal([wave.markers.length, i, wave.markers[2].label], [3, 2, "A4"], "markers: set, and one added");
        wave.addMarker(1000, "lead");
        Test.equal(wave.markers[0].label, "lead", "... kept in time order");
        wave.moveMarker(0, 21000);
        Test.equal(wave.markers.map(function (m) { return m.label; }), ["A2", "A3", "A4", "lead"], "moveMarker: moved, and in order again");
        wave.setMarkerLabel(3, "end");
        wave.removeMarker(2);
        Test.equal(wave.markers.map(function (m) { return m.label; }), ["A2", "A3", "end"], "setMarkerLabel, removeMarker");
        wave.select(12000, 4000);
        Test.equal([wave.selectionStart, wave.selectionEnd], [4000, 12000], "select: a stretch");
        wave.zoomTo(4000, 12000);
        Test.equal([wave.viewStart, wave.viewLength], [4000, 8000], "zoomTo: that stretch fills it");
        wave.zoomOut();
        Test.check(near(wave.viewLength, 16000, 1), "zoomOut: twice as much (" + wave.viewLength + ")");
        wave.showAll();
        Test.equal(wave.viewLength, wave.duration, "showAll");
        player.source = OUT;
        Test.click(f, "fileWave", 3000);
        Test.equal([wave.clickedTime, wave.position], [3000, 3000], "clicked: the playhead there (and the Player told)");
        unplugChecks();
    });
}

// --- the device pulled out (Test.unplugInput, a pretend unplug): while it
// records, and before it starts; App.system's lists and its watchers
function unplugChecks() {
    var heard = [];
    var watch = App.system.watch(function (sound) {
        heard.push(sound.inputs.map(function (d) { return d.description; }));
    });
    var names = function (list) { return list.map(function (d) { return d.description; }); };
    var took = OUT.replace(/\.wav$/, "-unplugged.wav"), none = OUT.replace(/\.wav$/, "-none.wav");
    Test.recordFrom(SIDE, 8);
    rec.source = "Scarlett";
    Test.check(rec.available, "available: the Scarlett is plugged in");
    f.said = [];
    Test.equal(rec.start(took), true, "recording from the Scarlett");
    Test.wait(600, function () {
        Test.check(rec.elapsed > 2000, "... for a while (" + rec.elapsed + " ms)");
        Test.unplugInput("Scarlett");
        Test.equal([rec.status, rec.failure], ["stopped", "unplugged"], "pulled out while recording: it stops, failure \"unplugged\"");
        Test.check(/Scarlett.*unplugged/.test(rec.errorString), "... errorString says so: " + rec.errorString);
        Test.equal([said("stopped").length, said("failed").length], [1, 1], "... its stopped event, then failed");
        var info = App.audio.info(took);
        Test.check(info.ok && near(info.duration, rec.elapsed, 30) && info.duration > 2000,
                   "the WAV so far is kept, finished (" + info.duration + " ms, elapsed " + rec.elapsed + ")");
        Test.check(App.fileInfo(took + ".peaks").exists, "... its peaks file too");
        Test.equal(rec.available, false, "available: false");
        Test.equal(names(rec.sources), ["Built-in Audio Analog Stereo"], "sources: without it");

        f.said = [];
        Test.equal(rec.start(none), false, "start() with it gone: false (and nothing crashes)");
        Test.equal(rec.failure, "noDevice", "... failure \"noDevice\"");
        Test.check(/^No such device/.test(rec.errorString) && /Scarlett/.test(rec.errorString), "... errorString: " + rec.errorString);
        Test.equal([said("failed").length, said("started").length], [1, 0], "... failed, not started");
        Test.equal(App.fileInfo(none).exists, false, "... and no WAV made");

        App.system.info(function (sys) {
            Test.equal(names(sys.sound.inputs), ["Built-in Audio Analog Stereo"], "App.system.info: the Scarlett isn't in sound.inputs");
            Test.equal(sys.sound.defaultInput.description, "Built-in Audio Analog Stereo", "... the default input moved to the one left");
            Test.equal(names(App.system.sound().inputs), ["Built-in Audio Analog Stereo"], "App.system.sound(): the same, at once");
            Test.wait(100, function () {
                Test.equal(heard, [["Built-in Audio Analog Stereo"]], "App.system.watch: called once, without it");
                Test.plugInput("Scarlett");
                Test.wait(100, function () {
                    Test.equal(heard.length, 2, "... and again when it's plugged back in");
                    Test.check(heard.length === 2 && heard[1].indexOf("Scarlett 2i2 USB Analog Stereo") >= 0, "... with it");
                    Test.check(rec.available, "available again");
                    f.said = [];
                    Test.equal(rec.start(none), true, "start() records again");
                    rec.stop();
                    Test.equal([rec.failure, said("failed").length], ["", 0], "... failure cleared");
                    watch.stop();
                    Test.unplugInput("Built-in");
                    Test.wait(100, function () {
                        Test.equal(heard.length, 2, "a stopped watch isn't called");
                        Test.plugInput("Built-in");
                        rec.source = "";
                        Test.done();
                    });
                });
            });
        });
    });
}
