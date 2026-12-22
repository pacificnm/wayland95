// The Tuner element, on steady tones the test feeds it (Test.tunerFeed), and on
// a prepared WAV in place of a device (Test.recordFrom).
var f = Test.form("Main"), t = Test.element(f, "tuner1");
function near(a, b, by, what) { Test.check(Math.abs(a - b) <= by, what + ": " + a + ", not " + b); }
function said() { var s = f.said.join(" | "); f.said = []; return s; }
function hears(hz, note, octave, cents, by) {
    Test.tunerFeed(f, "tuner1", hz, 600);
    Test.equal([t.note, t.octave], [note, octave], hz + " Hz");
    near(t.cents, cents, by, hz + " Hz, its cents");
}
Test.wait(25000, function () { Test.check(false, "it got to the end"); });

Test.wait(100, function () {
    var error = "";
    try { Test.tunerFeed(f, "tuner1", 440, 100); } catch (e) { error = String(e); }
    Test.check(error.indexOf("isn't listening") > 0, "it hears nothing until it listens");
    Test.equal([t.listening, t.frequency, t.note, t.midi, t.inTune], [false, 0, "", -1, false], "at first");
    Test.equal(t.start(), true, "start");

    hears(82.41, "E", 2, 0, 1);
    hears(110, "A", 2, 0, 1);
    hears(113, "A", 2, 46.6, 2);
    hears(41.2, "E", 1, 0, 1);
    hears(30.87, "B", 0, 0, 1);
    hears(277.18, "C#", 4, 0, 1);
    hears(1318.5, "E", 6, 0, 1);
    near(t.frequency, 1318.5, 1, "frequency");
    Test.check(t.confidence > 0.9 && t.level > 0.5, "confidence and level: " + t.confidence + ", " + t.level);
    var turns = said().split(" | "); // (it can go out and in again as one note gives way to the next)
    Test.equal([turns[0], turns[1], turns[turns.length - 1], turns.length % 2], ["in tune true", "in tune false", "in tune true", 1], "inTuneChanged");
    Test.check(f.readings >= 7 * 10 && f.readings <= 7 * 13, "pitchChanged about 20 times a second: " + f.readings + " in 4.2 s");

    Test.tunerFeed(f, "tuner1", 0, 300);
    Test.equal([t.frequency, t.note, t.inTune], [0, "", false], "silence");
    Test.check(t.confidence < 0.2, "and no confidence: " + t.confidence);
    said();

    // against a string, however far off it is
    t.target = 40;
    Test.equal([t.note, t.octave, t.cents], ["E", 2, 0], "a target, nothing heard");
    hears(80, "E", 2, -50, 0.01);
    hears(110, "E", 2, 50, 0.01);
    hears(82, "E", 2, -8.6, 1);
    Test.equal(t.inTune, false, "9 cents flat isn't in tune");
    t.inTuneCents = 10;
    Test.equal(t.inTune, true, "with 10 allowed, it is");
    t.target = -1;
    t.a4 = 445;
    hears(445, "A", 4, 0, 1);
    Test.equal([t.noteName(40), t.noteName(61), t.frequencyOf(69)], ["E2", "C#4", 445], "noteName, frequencyOf");
    t.a4 = 440;

    // samples of its own: one channel's worth
    var s = [];
    for (var i = 0; i < 22050; ++i)
        s.push(0.2 * Math.sin(2 * Math.PI * 196 * i / 44100) + 0.2 * Math.sin(4 * Math.PI * 196 * i / 44100));
    Test.tunerFeed(f, "tuner1", s);
    Test.equal([t.note, t.octave], ["G", 3], "samples");

    t.listening = false;
    Test.equal([t.frequency, t.listening], [0, false], "stopped");
    said();

    // a device's sound, as a Recorder's in a test: a made-up side of a record
    Test.recordFrom(Test.makeSide("side.wav", { gap: 1 }), 4);
    t.device = "Scarlett";
    Test.equal(t.start(), true, "from a device");
    Test.check(t.deviceName.indexOf("Scarlett") === 0, "deviceName: " + t.deviceName);
    Test.wait(800, function () {
        Test.check(t.level > 0, "it hears it: " + t.level);
        Test.unplugInput("Scarlett");
        Test.equal([t.listening, t.failure], [false, "unplugged"], "pulled out: it stops");
        Test.check(t.error.indexOf("was unplugged.") > 0, t.error);
        Test.equal(t.start(), false, "and can't start again");
        Test.equal(t.failure, "noDevice", "with no such device");
        Test.equal(said().replace(/in tune (true|false) \| /g, ""), "failed unplugged | failed noDevice", "failed, each time");
        Test.done();
    });
});
