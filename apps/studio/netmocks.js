// The Network window's requests as a test's own answers (Copy as Test Mocks): the same
// requests answered the same way, with no server (run_test, Claude's tests). The last
// answer to each request is the one kept; the test's own (mocked) aren't. Plain JavaScript:
// tests/studio/run.sh runs it too.
//   mocksText(entries, appName, when) -> { text, count }
function mocksText(entries, appName, when) {
    var seen = {}, order = [];
    entries.forEach(function (e) {
        if (e.mocked || !e.status)
            return;
        var u = String(e.url), q = u.indexOf("?"), query = q >= 0 ? u.substring(q + 1) : "";
        // (a key in the query is hidden: not part of what's matched)
        query = query.split("&").filter(function (p) { return p !== "" && p.indexOf("%E2%80%A2") < 0 && p.indexOf("\u2022") < 0; }).join("&");
        var http = e.source === "http" || e.source === "";
        var where = http ? (q >= 0 ? u.substring(0, q) : u) : (e.path || "/");
        var request = e.method + " " + where + (query ? "?" + query : "");
        var key = e.source + " " + request;
        if (!(key in seen))
            order.push(key);
        seen[key] = { e: e, request: request, http: http };
    });
    var lines = ["// recorded from a run of " + appName + ", " + when + ": its requests answered as they were, with no server"];
    order.forEach(function (key) {
        var m = seen[key], data;
        try {
            data = JSON.stringify(JSON.parse(m.e.responseBody));
        } catch (x) {
            data = JSON.stringify(m.e.responseBody || "");
        }
        var opts = m.e.status !== 200 ? ", { status: " + m.e.status + " }" : "";
        lines.push(m.http ? "Test.mockHttp(" + JSON.stringify(m.request) + ", " + data + opts + ");"
                          : "Test.mockApi(" + JSON.stringify(m.e.source) + ", " + JSON.stringify(m.request) + ", " + data + opts + ");");
    });
    return { text: lines.join("\n") + "\n", count: order.length };
}
