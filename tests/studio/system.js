// tests/studio/run.sh: App.system in a test run: a made-up healthy computer
// (a stereo USB interface, the libraries found), changed by Test.systemInfo;
// makeFolder and setInputVolume leave the computer as it is
Test.systemInfo({ libraries: { mp3lame: { found: false } }, paths: { "~/Ripped": { free: 5 } } });
App.system.info({ libraries: ["mp3lame", "tag"], paths: ["~/Ripped"] }, function (info) {
    Test.equal(info.libraries.mp3lame.found, false, "Test.systemInfo: LAME taken away");
    Test.equal([info.libraries.tag.found, info.libraries.tag.version], [true, "2.0.2"], "TagLib there, with a version");
    Test.equal([info.sound.running, info.sound.server, info.sound.defaultInput.channels, info.sound.defaultInput.rate44100],
               [true, "PipeWire", 2, true], "a stereo input that takes 44.1 kHz");
    Test.check(/Scarlett/.test(info.sound.inputs[0].description), "the USB interface is listed first");
    Test.equal([info.paths["~/Ripped"].exists, info.paths["~/Ripped"].free], [true, 5], "a path's room, changed by the test");
    Test.equal(info.drives.available, true, "UDisks2 answers");
    Test.equal(info.multimedia.backend, "ffmpeg", "the FFmpeg backend");
    Test.equal(App.system.makeFolder("~/wayland95-test-not-made"), true, "makeFolder answers");
    Test.equal(App.fileInfo("~/wayland95-test-not-made").exists, false, "... without making it in a test");
    Test.equal(App.system.setInputVolume(60, 1.0, false), true, "setInputVolume answers");
    Test.done();
});
