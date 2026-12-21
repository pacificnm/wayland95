// tests/studio/run.sh: App.drives and the text-file functions, for an app that syncs to a USB
// stick (PLAN 11d of Vinyl Ripper), on made-up drives (Test.fakeDrive): list and watch, copyFiles
// (copied, skipped, changed, no room, FAT's 4 GB and names, cancel), writeTextFile/readTextFile,
// eject, format, removeFile and removeEmptyFolders.
var F = Test.folder;
Test.wait(50000, function () { Test.check(false, "it took too long"); });

function has(list, f) { for (var i = 0; i < list.length; ++i) if (f(list[i])) return list[i]; return null; }
function find(id) { return has(App.drives.list(), function (d) { return d.id === id; }); }
function noPart(folder) { return App.listFiles(folder, "*.part", true).length === 0; }

// list: a made-up stick, as the desktop would mount it
var calls = [];
var watch = App.drives.watch(function (drives) { calls.push(drives.length); });
var car = Test.fakeDrive({});
var d = find(car);
Test.check(d !== null, "list() shows the fake drive");
Test.equal([d.label, d.fsType, d.size, d.mounted, d.connection], ["CAR USB", "vfat", 1000000000, true, "usb"], "its label, fsType, size, mounted, connection");
Test.check(/^[0-9A-F]{4}-[0-9A-F]{4}$/.test(d.uuid), "a FAT-style uuid (" + d.uuid + ")");
Test.check(d.free === 1000000000, "free: all of it (" + d.free + ")");
Test.check(d.mountPath.indexOf(F + "/media/") === 0, "mounted in Test.folder/media (" + d.mountPath + ")");
var M = d.mountPath;
Test.equal(calls, [1], "watch: called when it was plugged in");
Test.unplug(car);
Test.equal(App.drives.list().length, 0, "unplugged: not listed");
Test.plug(car);
Test.equal(calls, [1, 0, 1], "watch: called on unplug and plug");
watch.stop();

// three MP3s (well, files of their size) copied, in order
var A = [Test.makeFile("album/01 - One.mp3", 300000), Test.makeFile("album/02 - Two.mp3", 200000), Test.makeFile("album/03 - Three.mp3", 100000)];
var T = ["01 - One.mp3", "02 - Two.mp3", "03 - Three.mp3"].map(function (n) { return M + "/Music/Artist/2024 - Album/" + n; });
var jobs = A.map(function (a, i) { return { from: a, to: T[i] }; });
var progress = [];

App.drives.copyFiles(jobs, {}, function (p) { progress.push(p); }).then(function (r) {
    Test.equal([r.ok, r.copied, r.skipped, r.bytes, r.failed.length], [true, 3, 0, 600000, 0], "copyFiles: 3 copied, 600000 bytes");
    Test.check(T.every(function (t, i) { var a = App.fileInfo(A[i]), b = App.fileInfo(t); return b.exists && b.size === a.size && b.modified === a.modified; }),
               "the files are there, each with its size and modified time");
    Test.check(noPart(M), "no .part left");
    var last = progress[progress.length - 1];
    Test.check(progress.length >= 3 && last.bytes === 600000 && last.totalBytes === 600000 && last.count === 3,
               "progress: " + progress.length + " times, the last " + JSON.stringify(last));
    Test.check(progress[0].index === 0 && progress[0].file === T[0], "progress: the first file first");
    Test.check(find(car).free === 1000000000 - 600000, "free: less what's on it (" + find(car).free + ")");
    return App.drives.copyFiles(jobs);
}).then(function (r) {
    Test.equal([r.ok, r.copied, r.skipped], [true, 0, 3], "again: 3 skipped");
    Test.makeFile("album/02 - Two.mp3", 250000);
    return App.drives.copyFiles(jobs);
}).then(function (r) {
    Test.equal([r.ok, r.copied, r.skipped, r.bytes], [true, 1, 2, 250000], "one changed: 1 copied");
    Test.equal(App.fileInfo(T[1]).size, 250000, "the changed one's new size");
    // the same with a function second (no options)
    return App.drives.copyFiles(jobs, function () { });
}).then(function (r) {
    Test.equal(r.skipped, 3, "copyFiles(jobs, progress) works too");
    // a drive too small for the lot
    var small = Test.fakeDrive({ label: "SMALL", size: 500000 });
    var S = find(small).mountPath;
    return App.drives.copyFiles(A.map(function (a, i) { return { from: a, to: S + "/" + i + ".mp3" }; })).then(function (r) {
        Test.check(!r.ok && /^not enough room on SMALL: needs/.test(r.error), "too small: " + r.error);
        Test.equal([r.copied, App.listFiles(S, "*", true).length], [0, 0], "nothing copied");
        return App.drives.copyFiles([{ from: A[2], to: S + "/fits.mp3" }], { checkRoom: false });
    }).then(function (r) {
        Test.check(r.ok && r.copied === 1, "checkRoom false: copied anyway");
    });
}).then(function () {
    // FAT32: a 4 GB file, refused before anything's copied
    var big = Test.makeFile("big.wav", 4294967296);
    return App.drives.copyFiles([{ from: A[0], to: M + "/first.mp3" }, { from: big, to: M + "/big.wav" }]);
}).then(function (r) {
    Test.check(!r.ok && /FAT32 can't hold a file of 4 GB or more/.test(r.error), "a 4 GB file to vfat: " + r.error);
    Test.check(!App.fileInfo(M + "/first.mp3").exists, "refused before anything was copied");
    return App.drives.copyFiles([{ from: A[0], to: M + "/AC:DC/Back in Black.mp3" }]);
}).then(function (r) {
    Test.check(!r.ok && /character FAT can't hold \(:\)/.test(r.error), "a name FAT can't hold: " + r.error);
    // an exFAT one takes that name (and isn't held to 4 GB: not copied here, it'd be written out)
    var ex = Test.fakeDrive({ label: "EXFAT", fsType: "exfat" });
    return App.drives.copyFiles([{ from: A[2], to: find(ex).mountPath + "/AC:DC.mp3" }], { checkRoom: true }, null).then(function (r) {
        Test.check(r.ok && r.copied === 1, "exfat: that name is fine (" + (r.error || r.copied) + ")");
    });
}).then(function () {
    // not on a drive: refused
    return App.drives.copyFiles([{ from: A[0], to: F + "/elsewhere/a.mp3" }]);
}).then(function (r) {
    Test.check(!r.ok && /isn't on a mounted removable drive/.test(r.error), "not on a drive: " + r.error);
    return App.drives.copyFiles([{ from: F + "/nothing.mp3", to: M + "/x.mp3" }]);
}).then(function (r) {
    Test.check(!r.ok && /no such file/.test(r.error), "a from that isn't there: " + r.error);
    // cancel mid-copy: a slow stick (2 MB/s), three 1 MB files
    var slow = Test.fakeDrive({ label: "SLOW", speed: 2000000 });
    var L = find(slow).mountPath;
    var B = [1, 2, 3].map(function (i) { return Test.makeFile("slow/" + i + ".mp3", 1000000); });
    var cancelled = false;
    return App.drives.copyFiles(B.map(function (b, i) { return { from: b, to: L + "/" + (i + 1) + ".mp3" }; }), {}, function (p) {
        if (p.index === 1 && p.bytes > 1000000 && !cancelled) cancelled = App.drives.cancel();
    }).then(function (r) {
        Test.check(cancelled, "cancel() said there was a copy to stop");
        Test.equal([r.ok, r.error, r.cancelled, r.copied], [false, "cancelled", true, 1], "cancelled: the first one done");
        Test.equal(App.listFiles(L, "*", true).map(function (p) { return p.substring(L.length); }), ["/1.mp3"], "the done file stays, nothing else (no .part)");
        Test.check(!App.drives.cancel(), "cancel() with nothing going on: false");
    });
}).then(function () {
    // text files: an M3U with Unicode names, round-tripped
    var m3u = "#EXTM3U\r\n#EXTINF:215,Björk - Jóga\r\n01 - Jóga.mp3\r\n#EXTINF:180,坂本龍一 - 戦場のメリークリスマス\r\n02 - Merry Christmas Mr. Lawrence.mp3\r\n";
    var w = App.writeTextFile(M + "/Music/Björk/Homogenic.m3u", m3u);
    Test.check(w.ok && w.bytes > m3u.length, "writeTextFile: " + (w.error || w.bytes + " bytes"));
    var r = App.readTextFile(M + "/Music/Björk/Homogenic.m3u");
    Test.check(r.ok && r.text === m3u, "readTextFile: the same text back");
    Test.check(noPart(M), "no .part left");
    var bom = App.writeTextFile(F + "/bom.m3u8", "Jóga", { bom: true });
    Test.equal([bom.bytes, App.readTextFile(F + "/bom.m3u8").text], [8, "Jóga"], "a BOM: written, and not read as text");
    App.writeTextFile(F + "/l1.m3u", "Jóga 坂", { encoding: "latin1" });
    Test.equal([App.fileInfo(F + "/l1.m3u").size, App.readTextFile(F + "/l1.m3u").text], [6, "Jóga ?"], "latin1: one byte each, ? for what it can't hold");
    App.writeTextFile(F + "/u16.txt", "Jóga 坂", { encoding: "utf-16" });
    Test.equal([App.fileInfo(F + "/u16.txt").size, App.readTextFile(F + "/u16.txt").text], [14, "Jóga 坂"], "utf-16: with its BOM, read back");
    Test.check(!App.writeTextFile(F + "/x.txt", "x", { encoding: "ebcdic" }).ok, "an encoding it doesn't know: refused");
    var out = App.writeTextFile("/tmp/w95-drives-test-outside.txt", "x");
    Test.check(!out.ok && /only a file in Test.folder/.test(out.error), "outside Test.folder: refused (" + out.error + ")");
    Test.check(!App.readTextFile(F + "/none.txt").ok, "readTextFile of a file that isn't there: ok false");
    // removeFile and removeEmptyFolders on the drive
    Test.check(App.removeFile(T[0]).ok && App.removeFile(T[1]).ok && App.removeFile(T[2]).ok, "removeFile on a fake drive works");
    var rm = App.removeFile("/etc/hostname");
    Test.check(!rm.ok, "removeFile(\"/etc/hostname\") refused: " + rm.error);
    var e = App.removeEmptyFolders(M + "/Music");
    Test.check(e.ok && e.removed.length === 2 && e.removed[0] === M + "/Music/Artist/2024 - Album" && e.removed[1] === M + "/Music/Artist",
               "removeEmptyFolders: the album's folder and its artist's, deepest first (" + JSON.stringify(e.removed) + ")");
    Test.check(App.fileInfo(M + "/Music/Björk").isDir && App.fileInfo(M + "/Music").isDir, "a folder with a file stays, and so does path itself");
    Test.check(!App.removeEmptyFolders("/etc").ok, "removeEmptyFolders(\"/etc\") refused");
    // unmount: copying to it is refused; mount: back
    return App.drives.unmount(car);
}).then(function (r) {
    Test.check(r.ok && !find(car).mounted && find(car).mountPath === "" && find(car).free === null, "unmount: not mounted, no mountPath or free");
    return App.drives.copyFiles([{ from: A[0], to: M + "/a.mp3" }]);
}).then(function (r) {
    Test.check(!r.ok, "copying to an unmounted drive: refused");
    return App.drives.mount(car);
}).then(function (r) {
    Test.equal([r.ok, r.mountPath], [true, M], "mount: its mountPath");
    return App.drives.format(car, { type: "vfat", label: "bmw music" });
}).then(function (r) {
    Test.check(r.ok, "format: " + (r.error || "ok"));
    var f = find(car);
    Test.equal([f.label, f.fsType, f.mounted], ["BMW MUSIC", "vfat", false], "format: the label (FAT's upper case), unmounted");
    return App.drives.mount(car);
}).then(function () {
    Test.equal(App.listFiles(M, "*", true).length, 0, "format: it's empty");
    return App.drives.format(car, { label: "MUCH TOO LONG A LABEL" });
}).then(function (r) {
    Test.check(!r.ok && /11 letters at most/.test(r.error), "a FAT label over 11: " + r.error);
    return App.drives.eject(car);
}).then(function (r) {
    Test.check(r.ok && find(car) === null, "eject: it leaves the list");
    return App.drives.mount(car);
}).then(function (r) {
    Test.check(!r.ok && /unplugged/.test(r.error), "mount after eject: " + r.error);
    // a stick with nothing on it: listed, fsType "", not mounted; formatted, then it mounts
    var blank = Test.fakeDrive({ label: "", fsType: "" });
    var b = find(blank);
    Test.equal([b.fsType, b.mounted, b.free], ["", false, null], "an unformatted stick: listed, fsType \"\", not mounted");
    return App.drives.mount(blank).then(function (r) {
        Test.check(!r.ok && /isn't formatted/.test(r.error), "mount: " + r.error);
        return App.drives.format(blank, { label: "BMW MUSIC" });
    }).then(function (r) {
        Test.check(r.ok && find(blank).fsType === "vfat", "format: vfat by default");
        return App.drives.mount(blank);
    }).then(function (r) {
        Test.check(r.ok, "then it mounts");
        Test.done();
    });
});
