// tests/studio/run.sh: PLAN 11e of Vinyl Ripper, in a test run of stereo.w95proj
// (stereo-project.py): a MediaPlayer's left and right meters (levelLeft, levelRight,
// holdLeft, holdRight, dbLeft, dbRight, clipLeft, clipRight), and the Waveform drawing
// an MP3 and a FLAC (the times its player's, its envelope kept out of the music's folder).
// The sounds are Test.makeSide's side, made into MP3s by App.audio.encodeMp3: one with
// the left 12 dB louder than the right, one clipping.
var f = Test.form("Main");
var player = Test.element(f, "player1"), vis = Test.element(f, "vis1"), wave = Test.element(f, "wave1");
var F = Test.folder;
var SIDE = Test.makeSide("side.wav");
var CLIPPY = Test.makeSide("clip.wav", { clip: [0] });
function near(v, want, by) { return Math.abs(v - want) <= by; }
function said(s) { return f.said.filter(function (x) { return x.indexOf(s) === 0; }); }
// (a Promise: when cond() is true, or ms have gone by)
function until(cond, ms) {
    return new Promise(function (resolve) {
        var waited = 0;
        (function poll() {
            if (cond() || waited >= ms)
                resolve(cond());
            else {
                waited += 50;
                Test.wait(50, poll);
            }
        })();
    });
}
// (a Promise: after ms)
function after(ms) { return new Promise(function (resolve) { Test.wait(ms, resolve); }); }
// the first 10 ms that's louder than `over`, from..to
function firstLoud(from, to, over) {
    for (var t = from; t < to; t += 10)
        if (wave.peakAt(t) > over)
            return t;
    return -1;
}
function load(path) {
    var before = said("loaded").length;
    wave.file = path;
    return until(function () { return said("loaded").length > before; }, 10000);
}
// (what follows answers later: the test waits until Test.done)
Test.wait(58000, function () { Test.check(false, "it took too long"); Test.done(); });

Test.equal(vis.style, "Stereo Meter", "a Visualizer can be a Stereo Meter");
Test.equal([player.levelLeft, player.levelRight, player.dbLeft, player.clipLeft], [0, 0, -140, false], "nothing playing: the meters at nothing");

var wavStart = 0;
var mp3Info;
load(SIDE).then(function (ok) {
    Test.check(ok && wave.ready, "the side's WAV drawn: " + wave.errorString);
    wavStart = firstLoud(1500, 2500, 0.05);
    return App.audio.encodeMp3(SIDE, F + "/left.mp3", { balance: -12, gain: -6, fadeIn: 0, fadeOut: 0, limit: false });
}).then(function (r) {
    Test.check(r.ok, "an MP3 with the left louder: " + (r.error || "ok"));
    mp3Info = App.audio.info(F + "/left.mp3");
    return load(F + "/left.mp3");
}).then(function (ok) {
    // --- the Waveform: an MP3
    Test.check(ok && wave.ready && wave.errorString === "", "an MP3's Waveform: its loaded event, ready (" + wave.errorString + ")");
    Test.check(near(wave.soundLength, mp3Info.duration, 30) && near(wave.soundLength, 26000, 30),
               "soundLength: the MP3's own, its encoder's delay and padding left out (" + wave.soundLength + ", info " + mp3Info.duration + ")");
    var l = wave.peakAt(5000, "left"), rr = wave.peakAt(5000, "right");
    // (the side: 440 Hz at -6 dBFS on the left, 660 Hz at -9.1 on the right; gain -6, balance
    // -12: left -6 dBFS, 0.5; right -21.1, 0.088)
    Test.check(near(l, 0.5, 0.05) && near(rr, 0.088, 0.015), "peakAt(ms, \"left\" | \"right\"): each channel's own (" + l.toFixed(3) + ", " + rr.toFixed(3) + ")");
    Test.check(near(wave.peakAt(5000), l, 0.0001), "peakAt(ms): the louder channel");
    Test.check(wave.peakAt(9500) < 0.02, "quiet in a gap (" + wave.peakAt(9500).toFixed(4) + ")");
    var mp3Start = firstLoud(1500, 2500, 0.05);
    Test.check(wavStart > 0 && near(mp3Start, wavStart, 20), "a track starts where it does in the WAV it was made from (" + mp3Start + " ms, the WAV's " + wavStart + ")");
    var peaks = App.listFiles(F, "*.peaks", false).map(function (p) { return p.replace(/^.*\//, ""); });
    Test.equal(peaks, ["side.wav.peaks"], "a WAV's envelope is kept beside it; an MP3's isn't left among the music");
    // (again: from what was kept)
    return load("");
}).then(function () {
    return load(F + "/left.mp3");
}).then(function (ok) {
    Test.check(ok && near(wave.soundLength, mp3Info.duration, 30) && near(wave.peakAt(5000, "left"), 0.5, 0.06), "the MP3 again, from what was kept: the same");
    return App.audio.render(SIDE, F + "/side.flac", { fadeIn: 0, fadeOut: 0 });
}).then(function (r) {
    Test.check(r.ok, "a FLAC: " + (r.error || "ok"));
    return load(F + "/side.flac");
}).then(function (ok) {
    Test.check(ok && wave.ready && near(wave.soundLength, 26000, 30), "a FLAC's Waveform (" + wave.soundLength + " " + wave.errorString + ")");
    Test.check(near(wave.peakAt(5000), 0.5, 0.06) && near(firstLoud(1500, 2500, 0.05), wavStart, 20), "... loud where the WAV is (" + wave.peakAt(5000).toFixed(3) + ")");
    App.writeTextFile(F + "/notes.mp3", "not a sound");
    return load(F + "/notes.mp3");
}).then(function () {
    Test.check(!wave.ready && wave.errorString.indexOf("isn't a WAV, an MP3 or a FLAC") >= 0, "a file that isn't a sound: errorString (" + wave.errorString + ")");
    return load(F + "/nothing-here.mp3");
}).then(function () {
    Test.check(!wave.ready && wave.errorString.indexOf("isn't there") >= 0, "a file that isn't there: errorString (" + wave.errorString + ")");

    // --- the player's meters: the left 12 dB louder
    wave.file = F + "/left.mp3";
    player.source = F + "/left.mp3";
    player.seek(3000);
    player.play();
    return until(function () { return player.isPlaying && player.position > 4000; }, 8000);
}).then(function (ok) {
    Test.check(ok, "playing, in the first track (" + player.position + " ms)");
    var L = player.levelLeft, R = player.levelRight;
    Test.check(near(player.dbLeft, -6, 1.5) && near(player.dbRight, -21.1, 1.5), "dbLeft, dbRight: each channel's loudest now (" + player.dbLeft.toFixed(1) + ", " + player.dbRight.toFixed(1) + " dBFS)");
    Test.check(near(L - R, 0.25, 0.05), "levelLeft, levelRight: 15 dB apart on a 60 dB meter (" + L.toFixed(2) + ", " + R.toFixed(2) + ")");
    Test.check(player.holdLeft >= L - 0.001 && player.holdRight >= R - 0.001 && player.holdLeft > player.holdRight, "holdLeft, holdRight: the peak lines, at the meters or over");
    Test.check(!player.clipLeft && !player.clipRight, "no clip lights");
    Test.check(near(wave.position, player.position, 300), "the Waveform's playhead follows the player (" + wave.position + ", " + player.position + ")");
    // into the gap between tracks 1 and 2 (its quiet 9.2 to 10 s): the meters fall
    player.seek(9150);
    return after(800);
}).then(function () {
    Test.check(player.levelLeft < 0.2 && player.dbLeft < -40, "in a gap: the meters fall (" + player.levelLeft.toFixed(2) + ", " + player.dbLeft.toFixed(1) + " dBFS)");
    player.stop();
    return after(2500);
}).then(function () {
    Test.equal([player.levelLeft, player.levelRight, player.holdLeft, player.holdRight, player.dbLeft, player.dbRight],
               [0, 0, 0, 0, -140, -140], "stopped: the meters and their peak lines fall to nothing");
    return App.audio.encodeMp3(CLIPPY, F + "/clip.mp3", { fadeIn: 0, fadeOut: 0, limit: false });
}).then(function (r) {
    Test.check(r.ok && r.peak > -0.1, "an MP3 that clips (" + (r.error || r.peak + " dBFS") + ")");
    player.source = F + "/clip.mp3";
    player.seek(3000);
    player.play();
    return until(function () { return player.clipLeft; }, 6000);
}).then(function (ok) {
    // (the side's right is 3 dB under its left)
    Test.check(ok && !player.clipRight, "full scale on the left: clipLeft, and not clipRight (" + player.dbLeft.toFixed(2) + " dBFS)");
    player.stop();
    return after(2600);
}).then(function () {
    Test.check(!player.clipLeft && !player.clipRight, "the clip lights go out 2 s after");
    player.source = SIDE;
    player.seek(3000);
    player.play();
    return until(function () { return player.isPlaying && player.position > 4000; }, 8000);
}).then(function () {
    // (the side as it is: -6 dBFS on the left, -9.1 on the right)
    Test.check(near(player.dbLeft, -6, 1) && near(player.dbRight, -9.1, 1) && near(player.levelLeft - player.levelRight, 0.05, 0.03),
               "a WAV: each channel as it is (" + player.dbLeft.toFixed(1) + ", " + player.dbRight.toFixed(1) + ")");
    player.stop();
    Test.done();
}).catch(function (e) {
    Test.check(false, "it went wrong: " + e);
    Test.done();
});
