// tests/studio/run.sh, when `udisksctl loop-setup` works: App.drives on a real FAT32 filesystem
// (a disk image, DEV, set up by run.sh, listed through UDisks2 with W95_DRIVES_LOOP): mount,
// copyFiles (FAT's 2-second times), skipped again, writeTextFile, format, unmount; and a blank
// image (BLANK) formatted.
var F = Test.folder;
Test.wait(50000, function () { Test.check(false, "it took too long"); });

function drive() { var l = App.drives.list(); for (var i = 0; i < l.length; ++i) if (l[i].device === DEV) return l[i]; return null; }
// fn once cond() holds (UDisks2's changes come a moment later)
function until(cond, fn, what, tries) {
    tries = tries === undefined ? 100 : tries;
    if (cond()) { fn(); return; }
    if (tries <= 0) { Test.check(false, "waited for " + what); Test.done(); return; }
    Test.wait(100, function () { until(cond, fn, what, tries - 1); });
}
var A = [Test.makeFile("a/01.mp3", 300000), Test.makeFile("a/02.mp3", 200000), Test.makeFile("a/03.mp3", 100000)];
var M;

until(function () { return drive() !== null; }, function () {
    var d = drive();
    Test.equal([d.fsType, d.label, d.connection, d.mounted], ["vfat", "W95TEST", "loop", false], "the image is listed: vfat, its label, a loop, not mounted");
    App.drives.mount(d.id).then(function (r) {
        Test.check(r.ok && r.mountPath !== "", "mount: " + (r.error || r.mountPath));
        M = r.mountPath;
        return new Promise(function (resolve) { until(function () { return drive().mounted; }, resolve, "mounted in the list"); });
    }).then(function () {
        Test.check(drive().free > 30000000, "free: " + drive().free);
        return App.drives.copyFiles(A.map(function (a, i) { return { from: a, to: M + "/Music/Ärtist/Album/0" + (i + 1) + ".mp3" }; }));
    }).then(function (r) {
        Test.equal([r.ok, r.copied, r.bytes], [true, 3, 600000], "copyFiles to FAT32: 3 copied");
        var t = App.fileInfo(M + "/Music/Ärtist/Album/01.mp3"), s = App.fileInfo(A[0]);
        Test.check(t.size === 300000 && Math.abs(new Date(t.modified) - new Date(s.modified)) <= 2000, "its size, and its time to FAT's 2 seconds (" + t.modified + ", " + s.modified + ")");
        Test.equal(App.listFiles(M, "*.part", true).length, 0, "no .part left");
        return App.drives.copyFiles(A.map(function (a, i) { return { from: a, to: M + "/Music/Ärtist/Album/0" + (i + 1) + ".mp3" }; }));
    }).then(function (r) {
        Test.equal([r.ok, r.skipped], [true, 3], "again: 3 skipped");
        var w = App.writeTextFile(M + "/Music/Ärtist/Album/Album.m3u", "#EXTM3U\r\n01.mp3\r\n");
        Test.check(w.ok && App.readTextFile(M + "/Music/Ärtist/Album/Album.m3u").text === "#EXTM3U\r\n01.mp3\r\n", "writeTextFile/readTextFile on it");
        return App.drives.unmount(drive().id);
    }).then(function (r) {
        Test.check(r.ok, "unmount: " + (r.error || "ok"));
        return App.drives.format(drive().id, { type: "vfat", label: "bmw music" });
    }).then(function (r) {
        Test.check(r.ok, "format: " + (r.error || "ok"));
        until(function () { return drive() && drive().label === "BMW MUSIC"; }, function () {
            Test.check(!drive().mounted, "formatted: its new label, unmounted");
            App.drives.mount(drive().id).then(function (r) {
                Test.equal(App.listFiles(r.mountPath, "*", true).length, 0, "formatted: empty");
                return App.drives.eject(drive().id);
            }).then(function (r) {
                Test.check(r.ok, "eject: " + (r.error || "ok"));
                blank();
            });
        }, "the new label");
    });
}, "the image in App.drives.list()");

// an image with nothing on it (BLANK): listed with fsType "", formatted FAT, mounted
function blank() {
    function b() { var l = App.drives.list(); for (var i = 0; i < l.length; ++i) if (l[i].device === BLANK) return l[i]; return null; }
    until(function () { return b() !== null; }, function () {
        Test.equal([b().fsType, b().mounted], ["", false], "a blank image: listed, fsType \"\"");
        App.drives.format(b().id, { label: "car" }).then(function (r) {
            Test.check(r.ok, "format the blank one: " + (r.error || "ok"));
            until(function () { return b() && b().fsType === "vfat"; }, function () {
                Test.equal(b().label, "CAR", "it's FAT now, its label in capitals");
                App.drives.mount(b().id).then(function (r) {
                    Test.check(r.ok, "and it mounts: " + (r.error || r.mountPath));
                    return App.drives.unmount(b().id);
                }).then(function () { Test.done(); });
            }, "the blank one formatted");
        });
    }, "the blank image in the list");
}
