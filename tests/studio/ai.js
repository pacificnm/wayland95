// tests/studio/run.sh: App.ai.ask against mockclaude.py (ANTHROPIC_BASE_URL),
// and App.ai.check. Prints what's wrong, then "ok N".
var problems = 0, checks = 0;
function expect(what, got, want) {
    checks++;
    if (JSON.stringify(got) !== JSON.stringify(want)) {
        problems++;
        Test.out("FAIL " + what + ": " + JSON.stringify(got) + ", not " + JSON.stringify(want));
    }
}
var product = { name: "string", price: "number", tags: ["string"], kind: ["food", "drink"] };

// check: the short way, and a JSON schema
expect("check fits", App.ai.check({ name: "Tea", price: 2, tags: [], kind: "food" }, product), { errors: [], ok: true });
expect("check: what's wrong", App.ai.check({ name: 3, tags: ["a", 1], kind: "car", extra: 1 }, product).errors,
       ["extra: isn't one it has", "kind: should be one of \"food\", \"drink\"", "name: should be string, not number",
        "price: is missing", "tags[1]: should be string, not number"]);
expect("check: the short way's ?, lists of things, formats", App.ai.check({ note: null, when: "2026-12-19", items: [{ n: 1 }, { n: "x" }] },
       { note: "string?", when: "date", items: [{ n: "integer" }] }).errors, ["items[1].n: should be integer, not string"]);
var full = { type: "object", required: ["n"], properties: { n: { type: "integer", minimum: 1, maximum: 5 },
             s: { type: "string", maxLength: 3, pattern: "^[a-z]+$" }, d: { type: ["string", "null"] } } };
expect("check: integers, limits, patterns, null", App.ai.check({ n: 2.5, s: "ABCD", d: null }, full).errors,
       ["n: should be integer, not number", "s: doesn't match ^[a-z]+$", "s: should be at most 3 characters"]);
expect("check: in its limits", App.ai.check({ n: 5, s: "ab" }, full).ok, true);
expect("check: below", App.ai.check({ n: 0 }, full).errors, ["n: should be at least 1"]);

var pending = 10;
function finished() { if (--pending === 0) { Test.out(problems ? problems + " problems" : "ok " + checks); Test.done(); } }

App.ai.ask("askplain what is two", { system: "Be brief.", maxTokens: 100 }).then(function (r) {
    expect("plain: ok, the text", [r.ok, r.text, r.data], [true, "Plain answer to: askplain what is two (Be brief., 100)", undefined]);
    expect("  stopReason", r.stopReason, "end_turn");
    finished();
});
App.ai.ask("askjson a drink", { schema: product }, function (r) {
    expect("json: data (every field sent in the schema)", [r.ok, r.error, r.data && r.data.name, r.data && r.data.price, r.data && r.data.kind],
           [true, undefined, "Tea kind,name,price,tags", 2.5, "drink"]);
    finished();
});
App.ai.ask("askfence", { schema: { name: "string" } }).then(function (r) {
    expect("json in a fence", [r.ok, r.data], [true, { name: "Cake" }]);
    finished();
});
App.ai.ask("askretry", { schema: { name: "string", price: { type: "number", minimum: 0 } } }).then(function (r) {
    expect("asked again, told what was wrong", [r.ok, r.data && r.data.price, r.data && r.data.name],
           [true, 3, "That answer doesn't fit the JSON schema: price: should be number, not string. Answer again, with only the JSON, fixed."]);
    finished();
});
App.ai.ask("askwrong", { schema: { name: "string" } }).then(function (r) {
    expect("wrong twice: not ok", [r.ok, r.error], [false, "The answer doesn't fit the schema: name: should be string, not number"]);
    finished();
});
App.ai.ask([{ role: "user", content: "askrefuse please" }]).then(function (r) {
    expect("refused", [r.ok, r.error], [false, "Claude wouldn't answer that."]);
    finished();
});
App.ai.ask("asklong", { maxTokens: 5 }).then(function (r) {
    expect("cut off", [r.ok, r.error, r.text], [false, "The answer was cut off: it was longer than maxTokens (5).", "Cut"]);
    finished();
});
// App.ai.stream: the text as it comes, then the whole answer
var pieces = [], last = "";
App.ai.stream("askstream", {}, function (piece, soFar) { pieces.push(piece); last = soFar; }).then(function (r) {
    expect("stream: in pieces, each with what came so far", [pieces.length > 2, pieces.join(""), last], [true, "One two three four five six.", "One two three four five six."]);
    expect("stream: the answer as ask's", [r.ok, r.text], [true, "One two three four five six."]);
    finished();
});
// form.fillFromText: Claude reads text into the record's fields (null: left as they are)
var form = App.openForm("Main");
form.newRecord();
form.setField("City", "Paris");
form.fillFromText("From: Ada Lovelace <ada@example.com>\nSent from my phone", function (r) {
    expect("fill: what was filled", [r.ok, r.filled, r.error], [true, ["Name"], ""]);
    expect("fill: in the record, not saved; what the text didn't say left as it was",
           [form.record.Name, form.record.City, form.dirty], ["Ada Lovelace", "Paris", true]);
    finished();
});
form.fillFromText("   ").then(function (r) {
    expect("fill: no text", [r.ok, r.error], [false, "There's no text to read."]);
    finished();
});
Test.hold(30);
