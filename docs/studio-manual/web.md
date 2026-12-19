# Apps That Use the Web

An app can be a window on a web service: a shop's orders, a ticket
system, the weather. This chapter is about the code side of that:
requests that don't hold the window up, any web address, and keeping keys
out of the program with secrets. (A web API's endpoint can also be a table, read and
written like any other: [Web APIs as tables](data-designer.md#web-apis-as-tables). An API that
publishes an OpenAPI description, a Postman collection or a GraphQL schema
can be set up in one go from it:
[From the API's description](data-designer.md#from-the-apis-description-openapi).)

## Requests that don't wait

`Db.callApi` waits for the API's answer, and the code after it waits too.
That's easy to write, but while the API thinks, the window can't do
anything else. `Db.callApiAsync` sends the same request and goes straight
on; the answer comes later, to a function:

```
statusLabel.text = "Loading...";
Db.callApiAsync("shop", "GET", "/orders", function (r) {
    if (!r.ok) {
        statusLabel.text = r.error;
        return;
    }
    statusLabel.text = r.data.length + " orders";
});
```

Its arguments are `callApi`'s, then the function: `(api, method, path,
body, query, function)`; `body` and `query` can be left out. It also
gives back a Promise, so `.then` works instead of the function:

```
Db.callApiAsync("shop", "POST", "/orders", { item: 3, qty: 1 })
    .then(function (r) { if (r.ok) grid.refresh(); });
```

The answer is the same `{ ok, status, data, error, headers }` as
`callApi`'s. A request that didn't work is an answer too (`ok` false, and
`error` says why), never a rejected Promise, so one `if (!r.ok)` covers
everything.

Several can be under way at once. `Promise.all` waits for all of them:

```
Promise.all([
    Db.callApiAsync("shop", "GET", "/me"),
    Db.callApiAsync("shop", "GET", "/orders")
]).then(function (answers) {
    nameLabel.text = answers[0].data.name;
    countLabel.text = answers[1].data.length + " orders";
});
```

## Any web address: App.http

`Db.callApi` is for the APIs set up in **Project > APIs...**, signed in
as they say. `App.http` is for any address at all, and doesn't wait
either:

| | |
|---|---|
| `App.http.get(url, options)` | GET |
| `App.http.post(url, body, options)` | POST |
| `App.http.put(url, body, options)`, `patch(...)` | PUT, PATCH |
| `App.http.delete(url, options)`, `head(url, options)` | DELETE, HEAD |
| `App.http.request({ method, url, body, ... })` | Any method |

Each gives back a Promise, and takes a function as its last argument
instead if you'd rather:

```
App.http.get("https://api.example.com/weather", { query: { city: "Oslo" } }, function (r) {
    if (r.ok)
        tempLabel.text = r.data.temperature + "°";
});
```

The options, all of them optional:

- `headers`: `{ "Authorization": "Bearer ...", "Accept-Language": "en" }`.
- `query`: added to the address's query string: `{ page: 2 }` is
  `?page=2`.
- `body`: an object is sent as JSON, a string as text. (`post`, `put` and
  `patch` take it as their second argument.)
- `form`: an object sent as a web form
  (`application/x-www-form-urlencoded`), instead of `body`.
- `timeout`: how long to wait for the answer, in milliseconds (30000).
- `retries`: how many more times to try (below).

The answer: `{ ok, status, data, text, headers, error, url, ms }`. `data`
is the JSON answer read into an object (or the text, when it isn't JSON),
`text` the answer as it came, `headers` its headers by lower-case name
(`r.headers["content-type"]`), and `ms` how long it took.

## When the server is busy

A server that's busy says so: **429** (too many requests) or **503**
(not available just now), often with how long to wait (**Retry-After**).
Requests try again by themselves, after as long as the server said (up
to a minute), or half a second, then a second, then two... Requests that
can't hurt to send twice (GET, PUT, DELETE) are also tried again when the
server couldn't be reached, didn't answer in time, or said 502 or 504.

That's twice more by default. `retries: 0` doesn't try again, `retries:
5` five times (and then a POST is tried again for any of those reasons
too). For an API in **Project > APIs...**, its `retries` and `timeout`
(in seconds) are the same for all its requests.

## Keys and passwords: secrets

An API key written in **Project > APIs...** is kept in the project, and
inside every program made from it: give the program to someone and you've
given them your key. A **secret** is kept in the computer's keyring
instead (Wayland 95's own, or any other that speaks the Secret Service:
GNOME's keyring, KWallet, KeePassXC), and the project has only its name.

**Project > Secrets...** lists them:

- **Add**, and give it a **Name**: `shop_key`. Then write
  `${secret:shop_key}` wherever the key goes: an API's sign-in (its key,
  password, token or client secret) or headers, the AI Chat's API key in
  **Project > Properties**, the database's password.
- **Asked as** and **Help**: what a program made from the project says
  when it asks for it (below): `Shop API key`, `From the shop's Settings >
  API page`.
- **On this computer**: type the key in **Value** and press **Keep**. It's
  kept in your keyring, for this project's program, and a ✓ shows by its
  name. **Forget** takes it out again.

The ones the project uses are in the list already, as soon as they're
written anywhere. Running the project from the Studio (**Start**), and the
Studio's own **Test** buttons, use the values kept on this computer.

### The first time a program runs

A program made from the project has the secrets' names, never their
values. The first time it runs on a computer whose keyring doesn't have
them, it asks, before its first form opens:

![A program asking for its key](images/secrets-prompt.png)

With **Keep in the keyring** ticked, it's kept, and never asked for
again. **Cancel** doesn't start the program. On a computer with no
keyring at all, it asks each time.

An environment variable `W95_SECRET_` and the name in capitals
(`W95_SECRET_SHOP_KEY`) comes before the keyring: handy on a computer
where nobody is there to type it.

### Secrets in code

| | |
|---|---|
| `App.secret("shop_key")` | Its value (`""` if it isn't set). |
| `App.setSecret("token", value, function (ok, error) { })` | Keep one in the keyring: a token the app got for itself, say. |
| `App.forgetSecret("token")` | Take it out again. |

In a test run (`run_test`), a secret the app keeps or forgets stays in that
run: the keyring is read but never written, so a test can't replace your
real keys, and `setSecret`'s function is answered at once.

A secret's value never shows in what the Studio shows of the app's
requests: it's `••••••` there. **Run > Check for Problems** says which
keys and passwords are written in the project, so you can make them
secrets before you give the program away.

`${env:NAME}` still works too: the value of an environment variable where
the program runs.

## Through a proxy

At work the web is often reached through a proxy server. An app made in
the Studio uses the computer's (`https_proxy`, `http_proxy` and
`no_proxy`, as other programs do) unless **Project > Properties...**
names one (or says `none`). The project can also list hosts that go
straight, as `noProxy` (`"intranet.example, .local"`); the person running
the program can set `W95APP_PROXY` to use another. The Network window
says which proxy each request went through.

## Live updates

Some servers tell the app when something happens, instead of the app
asking again and again. There are two ways they do it.

**Server-sent events** (an address that answers `text/event-stream`):

```js
var feed = App.http.events("https://shop.example/orders/stream", {
    headers: { Authorization: "Bearer " + App.secret("shop_token") }
}, function (e) {
    ordersGrid.refresh();          // e.event, e.data (JSON when it is), e.text, e.id
});
feed.on("price", function (e) { priceLabel.text = e.data; });  // one kind only
```

Each event comes to the function as it arrives; `feed.on("kind", fn)`
takes the ones of that kind (the server's `event:` line) instead.
`onOpen` and `onError` in the options say when it connects and what went
wrong. When the connection drops it connects again by itself (after the
server's `retry:`, 3 seconds otherwise), saying the last event it had so
the server can carry on from there. A refusal (401, 404) or the server's
204, or `feed.close()`, ends it.

**WebSockets** (`ws://` and `wss://` addresses), both ways:

```js
var chat = App.ws.connect("wss://chat.example/socket", {
    protocols: ["v1"],
    onOpen: function () { chat.send({ join: "general" }); },
    onMessage: function (m) { log.text += m.data.text + "\n"; },  // m.data: JSON when it is
    onClose: function (code, reason) { },
    onError: function (text) { status.text = text; }
});
chat.send("plain text");    // or an object, sent as JSON; false if it isn't open
chat.close();
```

A WebSocket that drops connects again by itself (1 second, then 2, 4...
up to 30), unless `reconnect: false`, or it was closed with `close()`, or
the server closed it as it ended. `chat.open` says whether it is open.

## Seeing what was sent

**View > Network** in the Studio lists every request the running app
makes, with what was sent and what came back
([The Network window](running.md#the-network-window)): the first place to
look when an API says no.

## Testing without the server

A test (Claude's `run_test`) can answer for an API itself, so it runs the
same every time, with no server, no key and no records changed anywhere:

```
Test.mockApi("shop", "GET /products", { data: [{ id: 1, name: "Tea", price: 2.5 }] });
Test.mockApi("shop", "POST /orders", { id: 9 }, { status: 201 });
Test.mockApi("shop", "GET /products/*", { error: "gone" }, { status: 404 });
Test.mockHttp("GET https://weather.example/now", { temp: 20 });

Test.open("Products");
Test.equal(Test.element("Products", "grid").rows.length, 1, "the product list");
Test.equal(Test.calls()[0].query, { page: "1" }, "what it asked for");
```

`Test.mockApi(api, "METHOD /path", data, { status, headers, delay })`
answers that API's requests to that path (`*` for anything after it;
`/items?page=2` only those asked with that in their query, `?page=*` any
page);
`Test.mockHttp` the same for `App.http`, by the whole address or its
path. An API with answers of the test's isn't signed in to (OAuth
included), and any request of it the test has no answer for gets a 501
saying so. `Test.calls()` is what was asked: `[{ source, method, path,
query, body }]`. Give the answers before what asks for them: with
`--no-start` (or before `Test.open`) the start form's own requests are
answered too.

The answers don't have to be written by hand: run the app from the
Studio against the real API, and **Copy as Test Mocks** in **View >
Network** gives a line for each request it made.

## GraphQL

A GraphQL API (one imported from its schema, or one added in **Project >
APIs...** with its address) takes queries with `Db.graphql`:

```
var r = Db.graphql("shop", "query ($id: ID!) { order(id: $id) { total status } }", { id: 7 });
if (r.ok)
    totalLabel.text = r.data.order.total;
else
    App.msgBox(r.error);    // "shop said: No order 7"
```

It's a `POST` of `{ query, variables }` to the API's address and its
GraphQL path (`/graphql` unless the import found another), signed in as
the API's other requests are. `r.data` is the answer's `data`; errors
the API answers with make `ok` false, with `r.errors` as it sent them.

[Contents](index.md) | Previous: [An AI Chat in Your App](ai-chat.md) | Next: [Running and Making Programs](running.md)
