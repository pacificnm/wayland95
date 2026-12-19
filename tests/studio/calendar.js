// tests/studio/run.sh: App.calendar in a test run (a calendar of its own): a bill's
// due date added, added again by its key (changed, not doubled), paid (updated),
// listed by day, removed; a bad event refused
var r = App.calendar.add({ key: "bill-7", title: "Rent due", start: "2027-01-01", reminder: 1440, repeat: "monthly", color: "red" });
Test.equal([r.ok, r.id !== "", r.error], [true, true, ""], "added: its id");
var again = App.calendar.add({ key: "bill-7", title: "Rent due (1200)", start: "2027-01-01", repeat: "monthly" });
Test.equal(again.id, r.id, "the same key again: the same event");
Test.equal(App.calendar.list("2027-01-01", "2027-03-31").map(function (o) { return o.date + " " + o.title; }),
           ["2027-01-01 Rent due (1200)", "2027-02-01 Rent due (1200)", "2027-03-01 Rent due (1200)"], "listed: each month, changed");
Test.equal(App.calendar.add({ key: "water", title: "Water bill", start: new Date(2027, 0, 15), allDay: true }).ok, true, "a Date as its start");
var paid = App.calendar.update("bill-7", { title: "Rent (paid)", color: "green", reminder: -1, repeat: "none" });
Test.equal(paid, { error: "", ok: true }, "paid: updated by its key");
var e = App.calendar.get("bill-7");
Test.equal([e.title, e.color, e.key, e.source, e.reminder], ["Rent (paid)", "green", "bill-7", "apitest", -1], "get: by its key");
Test.equal(App.calendar.list("2027-01-01", "2027-01-31").map(function (o) { return o.date + " " + o.title; }),
           ["2027-01-01 Rent (paid)", "2027-01-15 Water bill"], "the month, by day");
Test.equal(App.calendar.add({ title: "No start" }).ok, false, "an event with no start: refused");
Test.equal(App.calendar.update("nope", { title: "x" }).ok, false, "a key it hasn't: not ok");
Test.equal(App.calendar.remove("bill-7"), true, "removed by its key");
Test.equal(App.calendar.get("bill-7"), {}, "gone");
Test.equal(App.calendar.removeAll(), 1, "removeAll: the rest of the program's");
Test.done();
