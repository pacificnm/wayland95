// tests/studio/run.sh (win95apprun --test --no-start, grid.w95proj with no server at
// all): a test's own answers for the app's APIs and App.http
Test.mockApi("open", "GET /paged/page", { items: [{ id: 1, name: "Tea", color: "green" }, { id: 2, name: "Coffee", color: "black" }] });
var f = Test.open("Main");
Test.wait(300, function () {
    Test.equal(Test.element(f, "grid").rows.map(function (r) { return r.name; }), ["Tea", "Coffee"], "an API table's rows: the test's");
});
Test.equal(Test.calls()[0].query, { page: "1", per_page: "10" }, "what it was asked, its query too");

var r = Db.callApi("open", "GET", "/other");
Test.equal([r.ok, r.status, r.error], [false, 501, "127.0.0.1 said 501: the test has no mock for GET /other"], "an address with no mock: 501, saying so");

Test.mockApi("cc", "GET /things/*", [{ id: 1 }]);
var t = Db.callApi("cc", "GET", "/things/all");
Test.equal([t.ok, t.data], [true, [{ id: 1 }]], "an OAuth API: no signing in, a * for the rest of the path");

Test.mockApi("open", "POST /orders", { id: 9 }, { status: 201, headers: { Location: "/orders/9" }, delay: 200 });
Test.mockHttp("GET https://weather.example/now", { temp: 20 });
var got = [];
Db.callApiAsync("open", "POST", "/orders", { item: "Tea" }).then(function (a) { got.push(["order", a.status, a.headers.location]); });
App.http.get("https://weather.example/now", { query: { city: "Oslo" } }).then(function (a) { got.push(["weather", a.data.temp]); });
Test.wait(600, function () {
    Test.equal(got, [["weather", 20], ["order", 201, "/orders/9"]], "requests that don't wait: their answers, the delayed one last");
    var calls = Test.calls();
    Test.equal(calls[calls.length - 2].body, { item: "Tea" }, "the body sent");
    Test.equal(calls[calls.length - 1].query, { city: "Oslo" }, "App.http's query");
    Test.done();
});
