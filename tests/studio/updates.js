// tests/studio/run.sh: starting at login (App.atLogin, App.startAtLogin, with
// XDG_CONFIG_HOME and XDG_CONFIG_DIRS of its own) and App.checkForUpdate against
// mockapi.py's /latest. run.sh puts BASE, CONFIG (XDG_CONFIG_HOME), SYSTEM (an
// XDG_CONFIG_DIRS folder) and AT_LOGIN before it. Prints what's wrong, then "ok N".
var problems = 0, checks = 0;
function expect(what, got, want) {
    checks++;
    if (JSON.stringify(got) !== JSON.stringify(want)) {
        problems++;
        Test.out("FAIL " + what + ": " + JSON.stringify(got) + ", not " + JSON.stringify(want));
    }
}
Test.hold(20);
var mine = CONFIG + "/autostart/updtest.desktop";
expect("started at login?", App.atLogin, AT_LOGIN);
if (!AT_LOGIN) {
    expect("not started at login yet", App.startAtLogin, false);
    App.startAtLogin = true;
    expect("turned on: an entry of the user's", [App.startAtLogin, App.fileInfo(mine).exists], [true, true]);
    App.startAtLogin = false;
    expect("turned off: the entry gone", [App.startAtLogin, App.fileInfo(mine).exists], [false, false]);
}
var steps = 0;
function step() { if (++steps === 4) { Test.out(problems ? problems + " problems" : "ok " + checks); Test.done(); } }
App.checkForUpdate(BASE + "/latest?version=1.10", function (r) {
    expect("1.10 after 1.9: newer", [r.ok, r.newer, r.version, r.current, r.url, r.notes],
           [true, true, "1.10", "1.9", "https://example.com/app_1.10.deb", "Faster and kinder."]);
    step();
});
App.checkForUpdate(BASE + "/latest?version=1.9").then(function (r) {
    expect("the same: not newer", [r.ok, r.newer], [true, false]);
    step();
});
App.checkForUpdate(BASE + "/nowhere").then(function (r) {
    expect("an address that isn't there", [r.ok, r.newer, /404/.test(r.error)], [false, false, true]);
    step();
});
App.checkForUpdate(function (r) {
    expect("the program's own address (updateUrl)", [r.ok, App.updateUrl === BASE + "/latest?version=2.0", r.newer, r.version], [true, true, true, "2.0"]);
    step();
});
