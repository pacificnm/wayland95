// tests/studio/run.sh: a side whose second song reaches full scale: the Recorder counts it
Test.recordFrom("clip.wav", { speed: 40 });
var rec = App.form("Form1").element("rec1");
rec.start("out/clip.wav");
Test.wait(1500, function () {
    Test.check(rec.clipped > 1000, "clipped samples counted (" + rec.clipped + ")");
    Test.check(rec.peakDb > -0.01, "the peak: full scale (" + rec.peakDb.toFixed(3) + ")");
    rec.resetPeaks();
    Test.equal(rec.clipped, 0, "resetPeaks: back to none");
    rec.stop();
    Test.equal(rec.recording, false, "stopped");
    Test.done();
});
