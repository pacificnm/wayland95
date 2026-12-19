[Contents](index.md) | Previous: [An AI Chat in Your App](ai-chat.md) | Next: [Running and Making Programs](running.md)

# Apps That Use the Web

An app can be a window on a web service: a shop's orders, a ticket
system, the weather. This chapter is about the code side of that:
requests that don't hold the window up, any web address, and keeping keys
out of the program. (A web API's endpoint can also be a table, read and
written like any other: [Web APIs as tables](data-designer.md#web-apis-as-tables).)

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

[Contents](index.md) | Previous: [An AI Chat in Your App](ai-chat.md) | Next: [Running and Making Programs](running.md)
