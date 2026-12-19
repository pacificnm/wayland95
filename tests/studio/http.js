// tests/studio/run.sh: requests that don't wait (Db.callApiAsync, App.http)
// against mockapi.py; run.sh puts `var BASE = "http://127.0.0.1:PORT";`
// before it. Prints what's wrong, then "ok N".
var problems = 0, checks = 0;
function expect(what, got, want) {
    checks++;
    if (JSON.stringify(got) !== JSON.stringify(want)) {
        problems++;
        Test.out("FAIL " + what + ": " + JSON.stringify(got) + ", not " + JSON.stringify(want));
    }
}
Test.hold(60);

var order = [];
var steps = [];

// --- Db.callApiAsync: the code after it runs first; the function and the Promise both get the answer
var viaFn = null;
var p1 = Db.callApiAsync("key", "GET", "/key/products", function (r) { viaFn = r; order.push("answer"); });
order.push("after");
expect("it gives a Promise", typeof p1.then, "function");
steps.push(p1.then(function (r) {
    expect("callApiAsync: in order", order, ["after", "answer"]);
    expect("callApiAsync: the answer", [r.ok, r.status, r.data.data.length, r.data.data[0].name], [true, 200, 2, "Anvil"]);
    expect("callApiAsync: the function had it too", viaFn && viaFn.status, 200);
}));
// body and query before the function; a refusal is an answer, not a rejection
steps.push(Db.callApiAsync("key", "POST", "/key/products", { name: "Crate", price: -1 }).then(function (r) {
    expect("callApiAsync: what the API refused", [r.ok, r.status, r.error], [false, 422, "127.0.0.1 said 422: price can't be negative"]);
}));
steps.push(Db.callApiAsync("wrong", "GET", "/key/products").then(function (r) {
    expect("callApiAsync: a key it doesn't take", [r.ok, r.status], [false, 401]);
}));
steps.push(Db.callApiAsync("nothere", "GET", "/x").then(function (r) {
    expect("callApiAsync: an API that isn't there", [r.ok, r.error], [false, "There is no API named nothere in the project."]);
}));
steps.push(Db.callApiAsync("qkey", "GET", "/qkey/products", null, { per_page: 5 }).then(function (r) {
    expect("callApiAsync: query and a key in it", [r.ok, r.data.total], [true, 2]);
}));

// --- App.http
steps.push(App.http.get(BASE + "/echo", { query: { q: "a b", n: 2 }, headers: { "X-Thing": "yes" } }).then(function (r) {
    expect("get: its query and headers", [r.ok, r.status, r.data.method, r.data.query.q, r.data.query.n, r.data.headers["x-thing"]],
           [true, 200, "GET", "a b", "2", "yes"]);
    expect("get: the answer's headers, by lower-case name", r.headers["content-type"], "application/json");
}));
steps.push(App.http.post(BASE + "/echo", { name: "Ada", tags: [1, 2] }).then(function (r) {
    expect("post: a JSON body", [r.data.method, JSON.parse(r.data.body), r.data.headers["content-type"]],
           ["POST", { name: "Ada", tags: [1, 2] }, "application/json"]);
}));
steps.push(App.http.post(BASE + "/echo", null, { form: { a: "1", b: "x y+z&" } }).then(function (r) {
    expect("post: a form", [r.data.body, r.data.headers["content-type"]], ["a=1&b=x%20y%2Bz%26", "application/x-www-form-urlencoded"]);
}));
steps.push(App.http.put(BASE + "/echo", "plain words").then(function (r) {
    expect("put: text", [r.data.method, r.data.body, r.data.headers["content-type"]], ["PUT", "plain words", "text/plain; charset=utf-8"]);
}));
steps.push(App.http["delete"](BASE + "/echo").then(function (r) {
    expect("delete", r.data.method, "DELETE");
}));
steps.push(App.http.patch(BASE + "/echo", { a: 1 }, { headers: { "Content-Type": "application/merge-patch+json" } }).then(function (r) {
    expect("patch: its own Content-Type", [r.data.method, r.data.headers["content-type"]], ["PATCH", "application/merge-patch+json"]);
}));
steps.push(App.http.request({ method: "GET", url: BASE + "/text" }).then(function (r) {
    expect("a text answer", [r.ok, r.data, r.text], [true, "just words", "just words"]);
}));
steps.push(App.http.get(BASE + "/open/nothing").then(function (r) {
    expect("404", [r.ok, r.status, r.error], [false, 404, "127.0.0.1 said 404: no such thing"]);
}));
steps.push(App.http.get("not an address").then(function (r) {
    expect("not a web address", [r.ok, r.status, r.error], [false, 0, "not an address isn't a web address."]);
}));
steps.push(App.http.get(BASE + "/slow", { query: { ms: 1500 }, timeout: 300, retries: 0 }).then(function (r) {
    expect("a timeout", [r.ok, r.status, r.error], [false, 0, "127.0.0.1 didn't answer (0.3 seconds)."]);
}));
// a callback, the last argument, without options
var cb = new Promise(function (done) {
    App.http.get(BASE + "/echo", function (r) { expect("a function instead of .then", r.data.method, "GET"); done(); });
});
steps.push(cb);
// busy: 429 with Retry-After: 1, then it answers (a POST too: 429 means it wasn't done)
var t0 = Date.now();
steps.push(App.http.post(BASE + "/busy/a", {}).then(function (r) {
    expect("429: tried again after Retry-After", [r.ok, r.data.tries], [true, 2]);
    var waited = Date.now() - t0;
    expect("429: it waited the second Retry-After said", waited >= 900 && waited < 5000, true);
}));
// 503 twice: a GET is tried again (0.5 s, 1 s); a POST isn't, unless it says retries
steps.push(App.http.get(BASE + "/flaky/g", { query: { times: 2 } }).then(function (r) {
    expect("503 twice: a GET tried again", [r.ok, r.data.tries], [true, 3]);
}));
steps.push(App.http.get(BASE + "/flaky/n", { query: { times: 2 }, retries: 1 }).then(function (r) {
    expect("retries: 1 is one more try", [r.ok, r.status], [false, 503]);
}));
// two slow requests at once: together, not one after the other
var t1 = Date.now();
steps.push(Promise.all([App.http.get(BASE + "/slow", { query: { ms: 700 } }), App.http.get(BASE + "/slow", { query: { ms: 700 } })])
    .then(function (rs) {
        expect("two at once", rs.map(function (r) { return r.ok; }), [true, true]);
        expect("two at once take as long as one", Date.now() - t1 < 1300, true);
    }));

Promise.all(steps).then(function () {
    Test.out(problems ? problems + " wrong" : "ok " + checks);
    Test.done();
}, function (e) {
    Test.out("FAIL a step threw: " + e);
    Test.done();
});
