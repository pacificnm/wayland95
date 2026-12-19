#!/usr/bin/env python3
"""A web API for tests/studio/run.sh (Wayland Studio's API tables): one
resource under each kind of sign-in, CRUD on it, and OAuth 2.0's token and
authorize endpoints.

  mockapi.py PORTFILE      listens on 127.0.0.1 (a free port, written to PORTFILE)

  /key/products     X-Api-Key: k1           /qkey/products   ?api_key=k1
  /basic/products   Basic user:pw           /bearer/products Bearer tok1
  /oauth/products   Bearer <a token from /oauth/token>, good for 2 seconds
  /open/people      no sign-in; a plain list, keys are strings ("uuid"); POST, PATCH, DELETE

  /oauth/token      grant_type client_credentials (client_id app, client_secret s3cret),
                    password (username ada, password pw), authorization_code (PKCE),
                    refresh_token
  /oauth/authorize  redirects straight back to redirect_uri with a code (no one to ask)

  /stats            how many tokens each grant handed out (for the tests)

  App.http's (no sign-in):
  /echo             any method: {"method", "path", "query", "headers", "body"}
  /slow?ms=N        answers after N milliseconds
  /busy/NAME?times=N   429 (Retry-After: 1) the first N times for NAME, then 200
  /flaky/NAME?times=N  503 the first N times for NAME, then 200
  /text             a text answer, not JSON
  /latest?version=V  {"version": V, "url": ".../app_V.deb", "notes": "..."} (an app's update check)

  Paging (no sign-in): 23 items {id, name: "Item 01"..., color: red/green/blue}, a page at a time:
  /paged/page?page=1&per_page=10      {"items": [...]}
  /paged/offset?offset=0&limit=10     {"items": [...]}
  /paged/cursor?cursor=X&limit=10     {"items": [...], "meta": {"next": "X" or null}}
  /paged/link?page=1&per_page=10      a list; Link: <whole address of the next page>; rel="next"
  /paged/nexturl?page=1               {"results": [...], "next": "whole address" or null} (10 a page)
  each takes q (in the name), sort (a field, -field for descending; or order=desc), color=;
  /paged/STYLE/ID is one item; /paged/count says how many requests each style had

  /hal/orders?page=N     HAL: {"_embedded": {"orders": [...]}, "_links": {"next": {"href"}}}, 2 a page, 5 in all
  /jsonapi/articles      JSON:API: {"data": [{type, id, attributes, links}], "links": {"next"}}, 2 a page
                         (page[number]); POST, PATCH, DELETE /jsonapi/articles/ID, writes only as
                         application/vnd.api+json (415 otherwise), {"data": {type, attributes}}

products: {"data": [...], "total": n}; one is {"data": {...}}.
"""
import base64, hashlib, json, sys, threading, time, urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

lock = threading.Lock()
products = {}
next_id = [1]
people = [{"uuid": "p-1", "name": "Ada", "email": "ada@example.com", "joined": "2020-01-02"},
          {"uuid": "p-2", "name": "Grace", "email": "grace@example.com", "joined": "2021-03-04"}]
tokens = {}          # token -> expiry (epoch seconds)
refresh = {}         # refresh token -> True
codes = {}           # code -> code_challenge
stats = {}
hits = {}            # /busy/NAME, /flaky/NAME -> how many times
items = [{"id": i, "name": "Item %02d" % i, "color": ["red", "green", "blue"][i % 3]} for i in range(1, 24)]
paged = {}           # style -> requests
orders = [{"number": n, "total": n * 10.5, "status": "open" if n % 2 else "sent"} for n in range(1, 6)]
articles = [{"type": "articles", "id": str(n), "attributes": {"title": "Article %d" % n, "words": n * 100},
             "links": {"self": "/jsonapi/articles/%d" % n}} for n in range(1, 4)]


def seed():
    for name, price, stock, released in [("Anvil", 99.5, True, "2024-01-02"), ("Bell", 5, False, "2024-02-03")]:
        add({"name": name, "price": price, "inStock": stock, "released": released,
             "vendor": {"name": "Acme", "email": "sales@acme.example"}})


def add(item):
    item = dict(item)
    item["id"] = next_id[0]
    next_id[0] += 1
    item["updated"] = "2024-05-06T10:30:00Z"
    products[item["id"]] = item
    return item


def count(grant):
    stats[grant] = stats.get(grant, 0) + 1


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def send(self, status, body=None, headers=None):
        data = b"" if body is None else json.dumps(body).encode()
        self.send_response(status)
        for k, v in (headers or {}).items():
            self.send_header(k, v)
        if body is not None:
            self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def body(self):
        n = int(self.headers.get("Content-Length") or 0)
        raw = self.rfile.read(n) if n else b""
        if self.headers.get("Content-Type", "").startswith("application/x-www-form-urlencoded"):
            return dict(urllib.parse.parse_qsl(raw.decode()))
        return json.loads(raw or b"null")

    def signed_in(self, kind, query):
        auth = self.headers.get("Authorization", "")
        if kind == "key":
            return self.headers.get("X-Api-Key") == "k1"
        if kind == "qkey":
            return query.get("api_key") == ["k1"]
        if kind == "basic":
            return auth == "Basic " + base64.b64encode(b"user:pw").decode()
        if kind == "bearer":
            return auth == "Bearer tok1"
        if kind == "oauth":
            t = auth[7:] if auth.startswith("Bearer ") else ""
            return t in tokens and tokens[t] > time.time()
        return kind == "open"

    def token(self):
        form = self.body() or {}
        grant = form.get("grant_type")
        ok = False
        if grant == "client_credentials":
            ok = form.get("client_id") == "app" and form.get("client_secret") == "s3cret"
        elif grant == "password":
            ok = form.get("username") == "ada" and form.get("password") == "pw"
        elif grant == "authorization_code":
            challenge = codes.pop(form.get("code", ""), None)
            verifier = form.get("code_verifier", "")
            made = base64.urlsafe_b64encode(hashlib.sha256(verifier.encode()).digest()).rstrip(b"=").decode()
            ok = challenge is not None and challenge == made
        elif grant == "refresh_token":
            ok = refresh.pop(form.get("refresh_token", ""), False)
        if not ok:
            return self.send(400, {"error": "invalid_grant", "error_description": "that sign-in isn't right"})
        count(grant)
        t = "t%d" % sum(stats.values())
        tokens[t] = time.time() + 2
        answer = {"access_token": t, "token_type": "Bearer", "expires_in": 2}
        if grant in ("authorization_code", "password", "refresh_token"):
            r = "r%d" % sum(stats.values())
            refresh[r] = True
            answer["refresh_token"] = r
        self.send(200, answer)

    def jsonapi(self, method, rest, query):
        if method in ("POST", "PATCH") and self.headers.get("Content-Type") != "application/vnd.api+json":
            return self.send(415, {"errors": [{"title": "JSON:API's media type, please"}]})
        if not rest:
            if method == "POST":
                d = self.body()["data"]
                a = {"type": d["type"], "id": str(len(articles) + 1), "attributes": d["attributes"]}
                articles.append(a)
                return self.send(201, {"data": a})
            page = int(query.get("page[number]", ["1"])[0])
            base = "http://%s:%d/jsonapi/articles" % self.server.server_address[:2]
            links = {"self": base}
            if page * 2 < len(articles):
                links["next"] = base + "?page%5Bnumber%5D=" + str(page + 1)
            return self.send(200, {"data": articles[(page - 1) * 2:page * 2], "links": links, "meta": {"total": len(articles)}})
        found = [a for a in articles if a["id"] == rest[0]]
        if not found:
            return self.send(404, {"errors": [{"title": "no such article"}]})
        if method == "PATCH":
            d = self.body()["data"]
            if d.get("id") != rest[0] or d.get("type") != "articles":
                return self.send(409, {"errors": [{"title": "id and type, please"}]})
            found[0]["attributes"].update(d["attributes"])
        if method == "DELETE":
            articles.remove(found[0])
            return self.send(204, None)
        return self.send(200, {"data": found[0]})

    def paged(self, rest, query):
        q = {k: v[0] for k, v in query.items()}
        if rest == ["count"]:
            return self.send(200, paged)
        style = rest[0] if rest else ""
        if len(rest) == 2:
            found = [i for i in items if str(i["id"]) == rest[1]]
            return self.send(200, {"item": found[0]}) if found else self.send(404, {"message": "no such item"})
        paged[style] = paged.get(style, 0) + 1
        chosen = [i for i in items if q.get("q", "").lower() in i["name"].lower()
                  and (not q.get("color") or i["color"] == q["color"])]
        sort = q.get("sort", "")
        if sort:
            down = sort.startswith("-") or q.get("order") == "desc"
            chosen.sort(key=lambda i: i[sort.lstrip("-")], reverse=down)
        base = "http://%s:%d/paged/%s" % (self.server.server_address[0], self.server.server_address[1], style)
        def link(**extra):
            return base + "?" + urllib.parse.urlencode(dict(q, **extra))
        if style == "page" or style == "link":
            page, size = int(q.get("page", "1")), int(q.get("per_page", "10"))
            part = chosen[(page - 1) * size:page * size]
            if style == "page":
                return self.send(200, {"items": part})
            more = page * size < len(chosen)
            return self.send(200, part, {"Link": '<%s>; rel="next", <%s>; rel="first"' % (link(page=page + 1), link(page=1))} if more else {})
        if style == "offset":
            off, size = int(q.get("offset", "0")), int(q.get("limit", "10"))
            return self.send(200, {"items": chosen[off:off + size]})
        if style == "cursor":
            off, size = int(q.get("cursor", "c0")[1:]), int(q.get("limit", "10"))
            more = off + size < len(chosen)
            return self.send(200, {"items": chosen[off:off + size], "meta": {"next": "c%d" % (off + size) if more else None}})
        if style == "nexturl":
            page = int(q.get("page", "1"))
            part = chosen[(page - 1) * 10:page * 10]
            return self.send(200, {"results": part, "next": link(page=page + 1) if page * 10 < len(chosen) else None})
        return self.send(404, {"message": "no such paging"})

    def route(self, method):
        url = urllib.parse.urlparse(self.path)
        query = urllib.parse.parse_qs(url.query)
        parts = [p for p in url.path.split("/") if p]
        if parts[:1] == ["slow"]:
            time.sleep(int(query.get("ms", ["1000"])[0]) / 1000)
            return self.send(200, {"slept": True})
        with lock:
            if parts == ["echo"]:
                n = int(self.headers.get("Content-Length") or 0)
                raw = self.rfile.read(n).decode() if n else ""
                return self.send(200, {"method": method, "path": url.path, "query": {k: v[0] for k, v in query.items()},
                                       "headers": {k.lower(): v for k, v in self.headers.items()}, "body": raw})
            if parts[:1] == ["paged"]:
                return self.paged(parts[1:], query)
            if parts == ["hal", "orders"]:
                page = int(query.get("page", ["1"])[0])
                base = "http://%s:%d/hal/orders" % self.server.server_address[:2]
                links = {"self": {"href": "%s?page=%d" % (base, page)}}
                if page * 2 < len(orders):
                    links["next"] = {"href": "%s?page=%d" % (base, page + 1)}
                return self.send(200, {"_embedded": {"orders": [dict(o, _links={"self": {"href": "/hal/orders/%d" % o["number"]}})
                                                                 for o in orders[(page - 1) * 2:page * 2]]},
                                       "_links": links, "total": len(orders)})
            if parts[:2] == ["jsonapi", "articles"]:
                return self.jsonapi(method, parts[2:], query)
            if parts == ["latest"]:
                v = query.get("version", ["1.0"])[0]
                return self.send(200, {"version": v, "url": "https://example.com/app_%s.deb" % v, "notes": "Faster and kinder."})
            if parts == ["text"]:
                data = b"just words"
                self.send_response(200)
                self.send_header("Content-Type", "text/plain")
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)
                return
            if parts[:1] in (["busy"], ["flaky"]) and len(parts) == 2:
                key = "/".join(parts)
                hits[key] = hits.get(key, 0) + 1
                if hits[key] <= int(query.get("times", ["1"])[0]):
                    if parts[0] == "busy":
                        return self.send(429, {"message": "slow down"}, {"Retry-After": "1"})
                    return self.send(503, {"message": "try later"})
                return self.send(200, {"tries": hits[key]})
            if parts == ["stats"]:
                return self.send(200, stats)
            if parts == ["oauth", "token"] and method == "POST":
                return self.token()
            if parts == ["oauth", "authorize"]:
                q = {k: v[0] for k, v in query.items()}
                if q.get("client_id") != "app" or q.get("code_challenge_method") != "S256":
                    return self.send(400, {"error": "invalid_request"})
                code = "c%d" % len(codes)
                codes[code] = q["code_challenge"]
                back = q["redirect_uri"] + "?" + urllib.parse.urlencode({"code": code, "state": q.get("state", "")})
                return self.send(302, None, {"Location": back})
            if len(parts) < 2:
                return self.send(404, {"message": "no such thing"})
            kind, resource, rest = parts[0], parts[1], parts[2:]
            if not self.signed_in(kind, query):
                return self.send(401, {"message": "sign in first"})
            if resource == "people":
                if rest:
                    found = [p for p in people if p["uuid"] == rest[0]]
                    if not found:
                        return self.send(404, {"message": "no such person"})
                    if method == "PATCH":
                        found[0].update(self.body())
                    if method == "DELETE":
                        people.remove(found[0])
                        return self.send(204, None)
                    return self.send(200, found[0])
                if method == "POST":
                    p = dict(self.body())
                    p["uuid"] = "p-%d" % (len(people) + 1)
                    people.append(p)
                    return self.send(201, p)
                return self.send(200, people)
            if resource != "products":
                return self.send(404, {"message": "no such thing"})
            if not rest:
                if method == "GET":
                    items = sorted(products.values(), key=lambda p: p["id"])
                    return self.send(200, {"data": items, "total": len(items)})
                if method == "POST":
                    item = self.body()
                    if (item.get("price") or 0) < 0:
                        return self.send(422, {"message": "price can't be negative"})
                    return self.send(201, {"data": add(item)})
                return self.send(405, {"message": "not that"})
            pid = int(rest[0]) if rest[0].isdigit() else -1
            if pid not in products:
                return self.send(404, {"message": "no such product"})
            if method == "GET":
                return self.send(200, {"data": products[pid]})
            if method == "PATCH":
                products[pid].update(self.body())
                return self.send(200, {"data": products[pid]})
            if method == "PUT":
                item = self.body()
                item["id"] = pid
                item["updated"] = products[pid]["updated"]
                products[pid] = item
                return self.send(200, {"data": item})
            if method == "DELETE":
                del products[pid]
                return self.send(204)
            return self.send(405, {"message": "not that"})

    def do_GET(self): self.route("GET")
    def do_POST(self): self.route("POST")
    def do_PUT(self): self.route("PUT")
    def do_PATCH(self): self.route("PATCH")
    def do_DELETE(self): self.route("DELETE")
    def do_HEAD(self): self.route("HEAD")


if __name__ == "__main__":
    seed()
    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    with open(sys.argv[1], "w") as f:
        f.write(str(server.server_address[1]))
    server.serve_forever()
