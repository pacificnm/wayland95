// Playing in the TabPlayer element: the little song in tests/studio/fixtures
// (4 bars: bars 2 and 3 are repeated, so it plays 1 2 3 2 3 4). A test run is
// silent, and Test.tabsAdvance is its clock. run.sh sets DIR.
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
function on(ms) { Test.tabsAdvance(f, "tabs1", ms); }
function near(a, b, by, what) { Test.check(Math.abs(a - b) <= by, what + ": " + a + ", not " + b); }
// what was said, without the many positions
function said() {
    var s = f.said.filter(function (x) { return x.indexOf("at ") !== 0; }).join(" | ");
    f.said = [];
    return s;
}
var full, bar1;

Test.wait(40000, function () { Test.check(false, "it got to the end"); });

t.load(DIR + "/riff.gp");
t.play();
Test.equal(t.isPlaying, false, "still reading: play does nothing");
waitFor(function () { return t.loaded; }, 5000, "the form's Source is read").then(function () {
    said();
    full = t.duration;
    on(1000);
    Test.equal(t.position.ms, 0, "it doesn't move until it's played");

    // through, round the repeat
    t.play();
    Test.equal(t.isPlaying, true, "isPlaying");
    on(500);
    near(t.position.ms, 500, 12, "half a second on");
    var moves = f.said.filter(function (x) { return x.indexOf("at ") === 0; }).length;
    Test.check(moves >= 8 && moves <= 12, "positionChanged about 20 times a second: " + moves + " in half a second");
    t.pause();
    var at = t.position.ms;
    on(500);
    Test.equal([t.isPlaying, t.position.ms], [false, at], "paused, it stays");
    t.toggle();
    on(full + 100);
    Test.equal(said(), "started | paused | started | bar 2 | bar 3 | bar 2 | bar 3 | bar 4 | finished", "its events, to the end");
    Test.equal([t.isPlaying, t.position.bar], [false, 4], "at the end");
    t.play();
    on(100);
    Test.equal(t.position.bar, 1, "played again: from the beginning");
    t.stop();
    Test.equal([t.isPlaying, t.position.tick], [false, 0], "stop: at the beginning");
    Test.equal(said(), "started | bar 1 | stopped", "stopped");

    // speed: the pitch isn't ours to hear, but the time is
    t.speed = 50;
    near(t.duration, full * 2, 2, "half the speed: twice as long");
    Test.equal(t.info.durationMs, full, "info says how long it is as written");
    t.play();
    on(1000);
    near(t.position.ms, 1000, 12, "position.ms at the speed set");
    t.speed = 100;
    near(t.position.ms, 500, 8, "changed while it plays");
    t.speed = 500;
    Test.equal(t.speed, 200, "200 at the most");
    t.speed = 3;
    Test.equal(t.speed, 25, "25 at the least");
    t.speed = 100;
    t.seekBar(4);
    Test.equal([t.position.bar, t.isPlaying], [4, true], "a jump while it plays");
    on(100);
    Test.equal(t.position.bar, 4, "and it plays on from there");
    t.stop();

    // the loop
    said();
    t.setLoop(3, 2);
    Test.equal([t.loop, t.looping, t.loopCount], [{ end: 3, start: 2 }, true, 0], "setLoop");
    t.play();
    Test.equal(t.position.bar, 2, "outside the loop: from its start");
    t.countIn = true; // (only when it starts)
    on(full * 2);
    Test.check(t.loopCount >= 2, "round and round: " + t.loopCount);
    var s = said();
    Test.check(s.indexOf("round 1") > 0 && s.indexOf("round 2") > 0, "loopPassed");
    Test.check(s.indexOf("bar 4") < 0 && s.indexOf("bar 1") < 0 && s.indexOf("finished") < 0, "it stays in the loop");
    t.extendLoop(1);
    Test.equal(t.loop, { end: 4, start: 2 }, "extendLoop");
    t.extendLoop(-9);
    Test.equal(t.loop, { end: 2, start: 2 }, "never less than a bar");
    t.stop();
    Test.equal(t.position.bar, 2, "stop: the loop's start");
    t.looping = false;
    Test.equal([t.looping, t.loop], [false, { end: 2, start: 2 }], "looping off keeps the loop");
    t.toStart();
    Test.equal(t.position.bar, 1, "toStart, not looping: the beginning");
    t.clearLoop();
    Test.equal([t.loop, t.looping], [null, false], "clearLoop");
    t.looping = true;
    Test.equal(t.looping, false, "nothing to loop");
    t.selectBarRange(1, 2);
    t.loopBar();
    Test.equal(t.loop, { end: 2, start: 1 }, "loopBar: the bars selected");
    t.clearSelection();
    t.seekBar(3);
    t.loopBar();
    Test.equal(t.loop, { end: 3, start: 3 }, "or the cursor's");
    t.clearLoop();
    t.toStart();

    // count-in: a bar of clicks first (the fixture's first bar at 96 BPM)
    t.play();
    bar1 = 60000 / 96;
    on(bar1 * 2);
    Test.equal([t.isPlaying, t.position.tick], [true, 0], "counting in, the cursor waits");
    on(bar1 * 3);
    Test.check(t.position.tick > 0, "then it plays");
    t.stop();
    t.countIn = false;
    t.metronome = true;
    t.metronomeVolume = 500;
    t.volume = -3;
    Test.equal([t.metronomeVolume, t.volume], [100, 0], "volumes are 0 to 100");

    // the mixer
    Test.equal(t.mix.length, t.trackList.length, "a mixer channel a track");
    t.setTrackVolume(0, 40); t.setTrackMute(1, true); t.setTrackSolo(0, true); t.setTrackVolume(99, 1);
    Test.equal(t.mix[0], { index: 0, mute: false, solo: true, volume: 40 }, "a track's volume and solo");
    Test.equal(t.mix[1].mute, true, "a track muted");
    t.resetMix();
    Test.equal(t.mix[0], { index: 0, mute: false, solo: false, volume: 100 }, "resetMix");

    // transpose: only the sound, then the notes too
    said();
    t.transpose = 40;
    Test.equal(t.transpose, 12, "12 semitones at the most");
    t.transpose = 2;
    return wait(100);
}).then(function () {
    Test.equal(said(), "", "transpose alone draws nothing");
    t.transposeNotation = true;
    return wait(100);
}).then(function () {
    Test.equal(said(), "rendered", "transposeNotation does");
    return waitFor(function () { return t.soundFontName !== "" || t.soundFontError !== ""; }, 5000, "a SoundFont, or why not");
}).then(function () {
    if (t.soundFontName === "")
        return; // (none on this computer)
    t.soundFont = DIR + "/words.gp";
    return waitFor(function () { return t.soundFontError !== ""; }, 5000, "a SoundFont that isn't one").then(function () {
        Test.equal(t.soundFontError, "The SoundFont words.gp can't be read.", "says so");
        Test.check(/\.sf[23]$/.test(t.soundFontName), "and the installed one is used: " + t.soundFontName);
        t.soundFont = "";
        return waitFor(function () { return t.soundFontError === ""; }, 5000, "back to that");
    });
}).then(function () {
    // code in its events: a speed trainer, and stopping from one
    said();
    Test.doubleClick(f, "tabs1", 3);
    Test.equal([t.isPlaying, t.position.bar], [true, 3], "a double-click plays from there");
    t.setLoop(1, 1);
    on(200);

    // another file while it plays
    t.load(DIR + "/riff.gp5");
    Test.equal([t.isPlaying, t.loop, t.mix], [false, null, []], "another file: stopped, no loop, no mix");
    Test.check(said().indexOf("stopped") > 0, "and it says so");
    return waitFor(function () { return t.loaded; }, 5000, "riff.gp5");
}).then(function () {
    Test.equal(t.speed, 100, "the speed is kept");
    t.play();
    t.scrollMode = "Continuous";
    on(300);
    t.scrollMode = "Off";
    on(300);
    near(t.position.ms, 600, 12, "each way of scrolling");
    t.autoSwitch = true;
    on(t.duration);
    Test.equal(t.isPlaying, false, "to the end with autoSwitch");
    Test.done();
}).catch(function (e) { Test.check(false, "an error: " + e + " " + (e && e.stack)); Test.done(); });
