// tests/studio/run.sh: an API table that works offline (People, "offline": true),
// in three runs sharing W95APP_OFFLINE_DIR; run.sh puts `var PHASE = "...";` before it:
//   online   the API answers: its rows, kept on disk
//   offline  the API is gone: the copy, changes queued and shown in it
//   back     another API at the address: the queued changes sent, in order
// Prints what's wrong, then "ok N".
var problems = 0, checks = 0;
function expect(what, got, want) {
    checks++;
    if (JSON.stringify(got) !== JSON.stringify(want)) {
        problems++;
        Test.out("FAIL " + PHASE + ": " + what + ": " + JSON.stringify(got) + ", not " + JSON.stringify(want));
    }
}
function names() { return Db.select("People", { orderBy: "name" }).map(function (r) { return r.name; }); }
function finish() { Test.out(problems ? "problems " + problems : "ok " + checks); Test.done(); }

if (PHASE === "online") {
    expect("the API's rows", names(), ["Ada", "Grace"]);
    expect("not offline", Db.offlineState("People"), { offline: false, queued: 0, since: "" });
    finish();
} else if (PHASE === "offline") {
    expect("the copy's rows", names(), ["Ada", "Grace"]);
    var state = Db.offlineState("People");
    expect("offline, since when", [state.offline, /^\d{4}-\d\d-\d\d \d\d:\d\d$/.test(state.since)], [true, true]);
    var added = Db.insert("People", { name: "Linus", email: "linus@example.com" });
    expect("an insert: queued", [added.ok, added.queued, added.id], [true, true, null]);
    var changed = Db.update("People", "p-1", { name: "Ada L" });
    expect("an update: queued", [changed.ok, changed.queued], [true, true]);
    var gone = Db.remove("People", "p-2");
    expect("a delete: queued", [gone.ok, gone.queued], [true, true]);
    expect("a refusal is still one (validated here)", Db.insert("People", { email: "x@example.com" }).ok, false);
    expect("the copy shows them", names(), ["Ada L", "Linus"]);
    expect("what waits, in order", Db.queued().map(function (q) { return q.method + " " + q.path; }),
           ["POST /open/people", "PATCH /open/people/p-1", "DELETE /open/people/p-2"]);
    expect("the state says so", Db.offlineState("People").queued, 3);
    // (sending now finds no API: they still wait)
    Test.hold(20);
    Db.queueSent.connect(function (r) {
        expect("tried with no API: nothing sent", [r.sent, r.waiting], [0, 3]);
        finish();
    });
    Db.sendQueued();
} else {
    // (sent by themselves when the app starts; this waits for them)
    Test.hold(20);
    var done = function (r) {
        expect("sent, in order", [r.sent, r.waiting, r.refused.length], [3, 0, 0]);
        expect("nothing waiting", Db.queued().length, 0);
        expect("the API's rows now", names(), ["Ada L", "Linus"]);
        expect("online again", Db.offlineState("People"), { offline: false, queued: 0, since: "" });
        finish();
    };
    if (Db.queued().length === 0)
        Test.out("FAIL back: nothing was waiting");
    Db.queueSent.connect(done);
}
