// tests/studio/run.sh: what a test of encoding needs from the runtime (PLAN 11b and 11c of
// Vinyl Ripper): levelReport's hum, rumble, DC and loudness; the processing (fades, gain and
// the limiter, balance, the rumble and hum filters) through App.audio.render; MP3s at CBR,
// VBR and ABR and what App.audio.info reads of them; ID3 tags written and read back; a
// picture downloaded (a mock answered with a local PNG) and fitted; removeFile's limits; a
// cancelled encode; another database file. PNG: a picture of the manual's.
var SIDE = Test.makeSide("side.wav");
var F = Test.folder;
var progress = [];
// (what follows answers later: the test waits until Test.done)
Test.wait(58000, function () { Test.check(false, "it took too long"); });

function near(v, want, by) { return Math.abs(v - want) <= by; }

App.audio.levelReport(SIDE).then(function (r) {
    Test.check(r.ok, "levelReport: " + (r.error || "ok"));
    Test.check(near(r.dc.left, 0, 0.0005) && near(r.dc.right, 0, 0.0005), "plain side: no DC (" + r.dc.left + ", " + r.dc.right + ")");
    Test.check(r.hum.db < 6, "plain side: no hum (" + r.hum.db + " dB at " + r.hum.freq + " Hz)");
    Test.check(r.rumble < -20, "plain side: no rumble (" + r.rumble + " dB)");
    Test.check(r.tone.mid > r.tone.bass && r.tone.mid > r.tone.treble, "plain side: mid the loudest (" + JSON.stringify(r.tone) + ")");
    // (a 440 Hz sine at 0.5 and a 660 Hz one at 0.35: -8 LUFS, the gaps gated out)
    Test.check(near(r.lufs, -8.0, 0.7), "plain side: about -8 LUFS (" + r.lufs + ")");
    Test.check(near(r.peak.left, -6, 0.3) && r.truePeak.left >= r.peak.left, "peak -6, true peak at least that (" + r.peak.left + ", " + r.truePeak.left + ")");
    Test.check(r.noiseFloor.left < -55 && r.noiseFloor.left > -70, "noise floor about -60 (" + r.noiseFloor.left + ")");
    Test.check(r.correlation > -0.2 && r.correlation < 0.2, "440 and 660 Hz: hardly correlated (" + r.correlation + ")");
    return App.audio.levelReport(Test.makeSide("hum.wav", { hum: { freq: 60, db: -50 } }));
}).then(function (r) {
    Test.check(r.hum.freq === 60 && r.hum.db >= 10, "60 Hz hum found, 10 dB over the floor at least (" + r.hum.freq + " Hz, " + r.hum.db + " dB)");
    return App.audio.levelReport(Test.makeSide("hum50.wav", { hum: { freq: 50, db: -50 } }));
}).then(function (r) {
    Test.check(r.hum.freq === 50 && r.hum.db >= 10, "50 Hz hum: 50 (" + r.hum.freq + " Hz, " + r.hum.db + " dB)");
    return App.audio.levelReport(Test.makeSide("dc.wav", { dc: 0.02 }));
}).then(function (r) {
    Test.check(near(r.dc.left, 0.02, 0.002) && near(r.dc.right, 0.02, 0.002), "DC 0.02 comes back (" + r.dc.left + ")");
    return App.audio.levelReport(Test.makeSide("r.wav", { rumble: -30 }));
}).then(function (r) {
    Test.check(r.rumble > -20, "rumble at 10 Hz found (" + r.rumble + " dB)");
    var before = r.rumble;
    return App.audio.render(F + "/r.wav", F + "/r-hp.wav", { highpass: 20, fadeIn: 0, fadeOut: 0 }).then(function (x) {
        Test.check(x.ok, "render with highpass 20: " + (x.error || "ok"));
        return App.audio.levelReport(F + "/r-hp.wav");
    }).then(function (after) {
        Test.check(before - after.rumble >= 20, "the rumble filter takes 20 dB off at least (" + before + " -> " + after.rumble + ")");
    });
}).then(function () {
    return App.audio.render(F + "/hum.wav", F + "/hum-notch.wav", { notch: 60 }).then(function () {
        return App.audio.levelReport(F + "/hum-notch.wav");
    }).then(function (r) {
        Test.check(r.hum.db < 6, "the hum filter: under 6 dB left (" + r.hum.db + ")");
    });
}).then(function () {
    // the fade: render the first 15 ms of a track, a ms at a time, and see it rise
    return App.audio.render(SIDE, F + "/fade.wav", { start: 2000, end: 8000, fadeIn: 15 });
}).then(function (r) {
    Test.check(r.ok, "render 2.0-8.0 s: " + (r.error || "ok"));
    var i = App.audio.info(F + "/fade.wav");
    Test.equal([i.format, i.bits, i.duration], ["WAV", 24, 6000], "a 24-bit WAV, 6000 ms");
    // the first 15 ms rise as half a cosine from nothing: each ms louder than the one before
    var ms = [0, 3, 6, 9, 12, 16];
    return Promise.all(ms.map(function (t) { return App.audio.levelReport(F + "/fade.wav", { start: t, end: t + 1 }); }));
}).then(function (steps) {
    var peaks = steps.map(function (s) { return s.peak.left; }), rising = true;
    for (var k = 1; k < peaks.length; ++k) rising = rising && peaks[k] > peaks[k - 1];
    Test.check(peaks[0] < -40 && rising && near(peaks[peaks.length - 1], -6, 0.3),
               "the fade: from nothing (" + peaks[0] + " dBFS in the first ms), rising each ms to -6 by 16 ms (" + peaks.join(", ") + ")");
}).then(function () {
    return App.audio.render(SIDE, F + "/g12.wav", { start: 2000, end: 8000, gain: 12 });
}).then(function (r) {
    Test.check(r.limited > 0 && r.clipped === 0 && near(r.peak, -0.3, 0.05),
               "gain 12: limited (" + r.limited + "), none clipped (" + r.clipped + "), peak -0.3 (" + r.peak + ")");
    return App.audio.render(SIDE, F + "/g12c.wav", { start: 2000, end: 8000, gain: 12, limit: false });
}).then(function (r) {
    Test.check(r.clipped > 0, "limit false: clipped (" + r.clipped + ")");
    return Promise.all([App.audio.levelReport(F + "/fade.wav"), App.audio.render(SIDE, F + "/bal.wav", { start: 2000, end: 8000, balance: 6 })]);
}).then(function (both) {
    return App.audio.levelReport(F + "/bal.wav").then(function (b) {
        var plain = both[0].rms.right - both[0].rms.left, bal = b.rms.right - b.rms.left;
        Test.check(near(bal - plain, 6, 0.2), "balance 6: the right 6 dB up on the left (" + (bal - plain).toFixed(2) + ")");
    });
}).then(function () {
    // MP3s
    return App.audio.encodeMp3(SIDE, F + "/mp3/cbr.mp3", { start: 2000, end: 8000, mode: "CBR", bitrate: 320 },
                               function (f) { progress.push(f); });
}).then(function (r) {
    Test.check(r.ok, "encodeMp3 CBR 320: " + (r.error || "ok"));
    var i = App.audio.info(F + "/mp3/cbr.mp3");
    Test.equal([i.format, i.sampleRate, i.channels, i.bitrate, i.mode], ["MP3", 44100, 2, 320, "CBR"], "an MP3, 44.1 kHz, stereo, CBR 320");
    Test.check(near(i.duration, 6000, 30), "6000 ms long, give or take 30 (" + i.duration + ")");
    Test.check(near(r.peak, -6, 0.5), "its peak about -6 (" + r.peak + ")");
    Test.check(progress.length >= 2 && progress[progress.length - 1] === 1, "progress told at least twice, the last 1 (" + JSON.stringify(progress) + ")");
    Test.check(!App.fileInfo(F + "/mp3/cbr.mp3.part").exists, "no .part left");
    return App.audio.encodeMp3(SIDE, F + "/mp3/v2.mp3", { start: 2000, end: 8000, mode: "VBR", bitrate: 2 });
}).then(function (r) {
    var i = App.audio.info(F + "/mp3/v2.mp3");
    Test.check(r.ok && i.mode === "VBR" && i.bitrate >= 150 && i.bitrate <= 250, "VBR V2: mode VBR, 150 to 250 kbps (" + i.mode + ", " + i.bitrate + " kbps)");
    return App.audio.encodeMp3(SIDE, F + "/mp3/abr.mp3", { start: 2000, end: 8000, mode: "ABR", bitrate: 192 });
}).then(function (r) {
    var i = App.audio.info(F + "/mp3/abr.mp3");
    Test.check(r.ok && i.mode === "ABR", "ABR 192: mode ABR (" + i.mode + ", " + i.bitrate + " kbps)");
    return App.audio.render(SIDE, F + "/flac/a.flac", { start: 2000, end: 8000, bits: 16 });
}).then(function (r) {
    var i = App.audio.info(F + "/flac/a.flac");
    Test.check(r.ok, "render to FLAC: " + (r.error || "ok"));
    Test.equal([i.format, i.sampleRate, i.bits, i.duration], ["FLAC", 44100, 16, 6000], "info reads the FLAC");
    // a picture: downloaded (from a mock) and fitted
    Test.mockHttp("GET https://i.discogs.com/cover.png", { file: PNG });
    return App.downloadFile("https://i.discogs.com/cover.png", F + "/album/cover-big.png", { headers: { "User-Agent": "VinylRipper/1.0" } });
}).then(function (d) {
    Test.check(d.ok && d.bytes > 0 && d.status === 200 && d.contentType === "image/png", "downloadFile: " + (d.error || d.bytes + " bytes, " + d.contentType));
    Test.check(!App.fileInfo(F + "/album/cover-big.png.part").exists, "no .part left after a download");
    return App.image.fit(F + "/album/cover-big.png", F + "/album/cover.jpg", { size: 500 });
}).then(function (p) {
    Test.check(p.ok && p.width <= 500 && p.height <= 500 && p.bytes < 200000, "image.fit: " + (p.error || p.width + " x " + p.height + ", " + p.bytes + " bytes, quality " + p.quality));
    return App.downloadFile("https://i.discogs.com/missing.png", F + "/album/missing.png");
}).then(function (d) {
    Test.check(!d.ok && !App.fileInfo(F + "/album/missing.png").exists, "an address with no mock: not ok, no file (" + d.error + ")");
    return App.writeTags(F + "/mp3/cbr.mp3", { title: "Ünïcödé", artist: "A", albumArtist: "AA", album: "B", year: 1984, genre: "Rock",
                                              track: 3, trackTotal: 9, disc: 2, discTotal: 2, label: "L", comment: "Ripped from vinyl",
                                              cover: F + "/album/cover.jpg" });
}).then(function (w) {
    Test.check(w.ok, "writeTags: " + (w.error || "ok"));
    var tags = App.audio.info(F + "/mp3/cbr.mp3").tags;
    Test.equal([tags.id3v2, tags.id3v1], ["2.3", false], "ID3v2.3, no ID3v1");
    Test.check(near(App.audio.info(F + "/mp3/cbr.mp3").duration, 6000, 30), "still 6000 ms with its tags");
    return new Promise(function (ok) { App.readTags(F + "/mp3/cbr.mp3", ok); });
}).then(function (t) {
    Test.equal([t.title, t.artist, t.albumArtist, t.album, t.year, t.genre, t.trackNumber, t.trackTotal, t.discNumber, t.discTotal, t.label, t.comment],
               ["Ünïcödé", "A", "AA", "B", 1984, "Rock", 3, 9, 2, 2, "L", "Ripped from vinyl"], "readTags gives them all back");
    Test.check(t.coverArt !== "", "and the cover");
    return App.writeTags(F + "/mp3/cbr.mp3", { title: "Again" }, { id3v1: true });
}).then(function () {
    var tags = App.audio.info(F + "/mp3/cbr.mp3").tags;
    Test.equal([tags.id3v2, tags.id3v1], ["2.3", true], "id3v1: true adds one");
    return App.writeTags(F + "/nothing.mp3", { title: "x" });
}).then(function (w) {
    Test.check(!w.ok, "writeTags on no file: not ok (" + w.error + ")");
    // removeFile
    Test.check(App.removeFile(F + "/g12c.wav").ok && !App.fileInfo(F + "/g12c.wav").exists, "removeFile deletes a file in Test.folder");
    Test.check(!App.removeFile("/etc/hostname").ok, "and refuses /etc/hostname: " + App.removeFile("/etc/hostname").error);
    Test.check(!App.removeFile(F + "/mp3").ok, "and a folder: " + App.removeFile(F + "/mp3").error);
    Test.check(!App.removeFile(F + "/not-there.wav").ok, "a file that isn't there: not ok");
    // cancel: a long side, cancelled as it goes
    var LONG = Test.makeSide("long.wav", { length: 600000, tracks: [[1000, 599000]], dips: [], clicks: [] });
    var gone = App.audio.encodeMp3(LONG, F + "/mp3/long.mp3", { mode: "CBR", bitrate: 320, quality: 0 });
    Test.wait(150, function () { Test.check(App.audio.cancel(F + "/mp3/long.mp3"), "cancel finds the encode"); });
    return gone;
}).then(function (r) {
    Test.equal([r.ok, r.error], [false, "cancelled"], "a cancelled encode: error cancelled");
    Test.check(!App.fileInfo(F + "/mp3/long.mp3").exists && !App.fileInfo(F + "/mp3/long.mp3.part").exists, "and no file or .part left");
    Test.equal(App.audio.pending(), 0, "nothing still queued");
    // another database file
    var before = Db.databaseFile;
    Test.check(before !== "" && Db.defaultDatabaseFile === before, "Db.databaseFile: the file in use (" + before + ")");
    var other = F + "/other/my.db";
    var o = Db.open(other);
    Test.check(o.ok && Db.databaseFile === other, "Db.open(path): another file, made (" + (o.error || Db.databaseFile) + ")");
    Test.check(Db.insert("Contacts", { Name: "Ada" }).ok && Db.count("Contacts") === 1, "its tables made, and written");
    Test.check(Db.open(F + "/nope/none.db", { create: false }).ok === false && Db.databaseFile === other, "create: false refuses a file that isn't there, and keeps the one open");
    var c = Db.open(F + "/copy.db", { copy: true });
    Test.check(c.ok && Db.count("Contacts") === 1, "copy: true takes the records along (" + (c.error || "ok") + ")");
    Test.check(!Db.open(other, { copy: true }).ok, "copy never goes over a file");
    Test.check(Db.forgetDatabaseFile(true).ok && Db.databaseFile === before, "forgetDatabaseFile(true): back to the default");
    Test.done();
}).catch(function (e) { Test.check(false, "a step threw: " + e); Test.done(); });
