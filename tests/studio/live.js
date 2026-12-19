// tests/studio/run.sh: live connections against mocklive.py (App.http.events,
// App.ws.connect); run.sh puts `var BASE = "http://127.0.0.1:PORT";` before it.
// (Test.equal(got, want, what) for each check)
function expect(what, got, want) { Test.equal(got, want, what); }
var WS = BASE.replace("http:", "ws:");
var got = [], prices = [], opened = 0, errors = [];

// --- server-sent events: each to the function, a kind of its own to on(); connected
// again after the drop, saying the last id; 204 ends it
var feed = App.http.events(BASE + "/events", { onOpen: function () { opened++; } }, function (e) {
    got.push([e.event, e.data, e.id]);
});
feed.on("price", function (e) { prices.push(e.text); });
expect("events: it isn't open yet (the code goes on first)", feed.open, false);

var keyed = [], keyErrors = [];
App.http.events(BASE + "/events/key", { headers: { "X-Key": "k1" } }, function (e) { keyed.push(e.data); });
App.http.events(BASE + "/events/key", { onError: function (t) { keyErrors.push(t); } }, function (e) { keyed.push("no"); });

// --- WebSocket: opened with a protocol and a header, JSON both ways, dropped and
// connected again, then closed by the server
var said = [], closes = [], wsOpened = 0, ws;
ws = App.ws.connect(WS + "/ws", {
    protocols: ["v1"], headers: { "X-Key": "k1" },
    onOpen: function () {
        wsOpened++;
        if (wsOpened === 1) {
            ws.send("hi");
            ws.send({ n: 2 });
            ws.send("drop");
        } else {
            ws.send("again");
            ws.send("bye");
        }
    },
    onMessage: function (m) { said.push(m.data); },
    onClose: function (code, reason) { closes.push([code, reason]); },
    onError: function (t) { errors.push(t); }
});
expect("ws: send before it's open", ws.send("early"), false);

Test.wait(3000, function () {
    expect("events: what came, as JSON when it is", got, [["message", { hello: "there" }, "1"], ["message", "again", "3"]]);
    expect("events: the price ones to on() (two data lines)", prices, ["tea\n2.50"]);
    expect("events: opened twice (after the drop), then ended by the 204", [opened, feed.open], [2, false]);
    expect("events: a header sent", keyed, ["let in"]);
    expect("events: a refusal said, and not asked again", keyErrors.length, 1);
    expect("events: what the refusal said", keyErrors[0], "127.0.0.1 said 401.");
    expect("ws: what it was told", said, [{ hello: "v1" }, { echo: "hi" }, { echo: "{\"n\":2}" }, { hello: "v1" }, { echo: "again" }]);
    expect("ws: opened again after the drop", wsOpened, 2);
    expect("ws: closed by the server, its code and reason last", closes[closes.length - 1], [1000, "done"]);
    App.http.get(BASE + "/log").then(function (r) {
        expect("server: the events' last ids", r.data.lastIds.slice(0, 3), [null, "2", "3"]);
        expect("server: the socket's header and protocol", [r.data.wsKey[0], r.data.protocols[0]], ["k1", "v1"]);
        Test.equal(ws.open, false, "ws: not open again after the server's close");
        Test.done();
    });
});
