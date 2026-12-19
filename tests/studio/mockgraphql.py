#!/usr/bin/env python3
"""A GraphQL API for tests/studio/run.sh (graphql.js): shop.graphql's schema,
answered by introspection, and the operations the Studio's import writes for it,
known by their names (not a whole GraphQL engine).

  mockgraphql.py PORTFILE     listens on 127.0.0.1 (a free port, written to PORTFILE)

  POST /graphql   { query, variables }
    query IntrospectionQuery          the schema (as shop.graphql has it)
    query Products(first, after, search)   12 products, a page at a time (cursor: "c<index>")
    query ProductsOne(id)             one
    mutation AddProducts(input)       { createProduct: { product: { id } } }
    mutation ChangeProducts(id, input)
    mutation DeleteProducts(id)
    anything with "stats" in it       { stats: { count } }
    anything else                     { errors: [{ message: "Cannot query that" }] }
  POST /private/graphql   401 (it wants a sign-in)
  GET /log        the operations asked for, in order
"""
import json, re, sys, threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

# --- the schema, as introspection gives it
def ref(text):
    if text.endswith("!"):
        return {"kind": "NON_NULL", "name": None, "ofType": ref(text[:-1])}
    if text.startswith("["):
        return {"kind": "LIST", "name": None, "ofType": ref(text[1:-1])}
    return {"kind": KINDS.get(text, "SCALAR"), "name": text, "ofType": None}

def field(name, type_, args=()):
    return {"name": name, "type": ref(type_),
            "args": [{"name": a[0], "type": ref(a[1]), "defaultValue": a[2] if len(a) > 2 else None} for a in args]}

OBJECTS = {
    "Product": [("id", "ID!"), ("name", "String!"), ("price", "Float"), ("stock", "Int"), ("kind", "Kind"),
                ("released", "Date"), ("vendor", "Vendor"), ("tags", "[String!]"),
                ("reviews", "[Review]", [("first", "Int!")]), ("updatedAt", "DateTime")],
    "Vendor": [("name", "String"), ("email", "String")],
    "Review": [("stars", "Int")],
    "Tag": [("slug", "ID!"), ("label", "String")],
    "PageInfo": [("endCursor", "String"), ("hasNextPage", "Boolean!")],
    "ProductConnection": [("nodes", "[Product!]!"), ("pageInfo", "PageInfo!"), ("totalCount", "Int")],
    "ProductPayload": [("product", "Product"), ("userErrors", "[String!]")],
    "Stats": [("count", "Int")],
    "Query": [("products", "ProductConnection!", [("first", "Int", "10"), ("after", "String"), ("search", "String")]),
              ("product", "Product", [("id", "ID!")]), ("tags", "[Tag!]!"),
              ("ordersFor", "[Product]", [("customer", "ID!")]), ("stats", "Stats")],
    "Mutation": [("createProduct", "ProductPayload", [("input", "ProductInput!")]),
                 ("updateProduct", "Product", [("id", "ID!"), ("input", "ProductInput!")]),
                 ("deleteProduct", "Boolean", [("id", "ID!")]),
                 ("addTag", "Tag", [("slug", "ID!"), ("label", "String")]),
                 ("sendNewsletter", "Boolean", [("to", "String!")])],
}
INPUTS = {
    "ProductInput": [("name", "String!"), ("price", "Float"), ("stock", "Int", "0"), ("kind", "Kind"), ("released", "Date"),
                     ("vendor", "VendorInput")],
    "VendorInput": [("name", "String"), ("email", "String")],
}
KINDS = {**{n: "OBJECT" for n in OBJECTS}, **{n: "INPUT_OBJECT" for n in INPUTS}, "Kind": "ENUM", "Node": "INTERFACE"}
TYPES = ([{"kind": "OBJECT", "name": n, "fields": [field(*f) for f in fs], "inputFields": None, "enumValues": None} for n, fs in OBJECTS.items()]
         + [{"kind": "INPUT_OBJECT", "name": n, "fields": None, "enumValues": None,
             "inputFields": [{"name": f[0], "type": ref(f[1]), "defaultValue": f[2] if len(f) > 2 else None} for f in fs]}
            for n, fs in INPUTS.items()]
         + [{"kind": "ENUM", "name": "Kind", "fields": None, "inputFields": None, "enumValues": [{"name": v} for v in ("TOOL", "TOY", "FOOD")]},
            {"kind": "SCALAR", "name": "Date"}, {"kind": "SCALAR", "name": "DateTime"}, {"kind": "SCALAR", "name": "String"},
            {"kind": "SCALAR", "name": "ID"}, {"kind": "SCALAR", "name": "Int"}, {"kind": "SCALAR", "name": "Float"},
            {"kind": "SCALAR", "name": "Boolean"},
            {"kind": "INTERFACE", "name": "Node", "fields": [field("id", "ID!")]}])
SCHEMA = {"queryType": {"name": "Query"}, "mutationType": {"name": "Mutation"}, "types": TYPES}

# --- the data
lock = threading.Lock()
products = [{"id": str(i), "name": "Product %02d" % i, "price": i * 1.5, "stock": i, "kind": ["TOOL", "TOY", "FOOD"][i % 3],
             "released": "2024-01-%02d" % i, "vendor": {"name": "Acme", "email": "sales@acme.example"},
             "updatedAt": "2024-05-06T10:30:00Z"} for i in range(1, 13)]
next_id = [13]
log = []

def answer(body):
    query, v = body.get("query", ""), body.get("variables") or {}
    m = re.match(r"\s*(query|mutation)\s+(\w+)", query)
    op = m.group(2) if m else ""
    with lock:
        log.append(op or query[:40])
        if op == "IntrospectionQuery":
            return {"data": {"__schema": SCHEMA}}
        if op == "Products":
            found = [p for p in products if not v.get("search") or v["search"].lower() in p["name"].lower()]
            start = int(v["after"][1:]) + 1 if v.get("after") else 0
            page = found[start:start + int(v.get("first") or 10)]
            end = start + len(page) - 1
            return {"data": {"products": {"nodes": page, "pageInfo": {"endCursor": "c%d" % end if page else None,
                                                                     "hasNextPage": end + 1 < len(found)}}}}
        if op == "ProductsOne":
            return {"data": {"product": next((p for p in products if p["id"] == str(v.get("id"))), None)}}
        if op == "AddProducts":
            p = dict(v["input"], id=str(next_id[0]), updatedAt="2026-12-19T10:00:00Z")
            if not p.get("name"):
                return {"errors": [{"message": "name can't be blank"}], "data": {"createProduct": None}}
            next_id[0] += 1
            products.append(p)
            return {"data": {"createProduct": {"product": {"id": p["id"]}}}}
        if op == "ChangeProducts":
            p = next((p for p in products if p["id"] == str(v.get("id"))), None)
            if not p:
                return {"errors": [{"message": "No product %s" % v.get("id")}], "data": None}
            p.update(v["input"])
            return {"data": {"updateProduct": {"id": p["id"]}}}
        if op == "DeleteProducts":
            before = len(products)
            products[:] = [p for p in products if p["id"] != str(v.get("id"))]
            return {"data": {"deleteProduct": len(products) < before}}
        if "stats" in query:
            return {"data": {"stats": {"count": len(products)}}}
        return {"errors": [{"message": "Cannot query that"}], "data": None}

class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def send(self, status, obj):
        data = json.dumps(obj).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.path == "/log":
            with lock:
                return self.send(200, log)
        self.send(404, {"error": "not here"})

    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers.get("Content-Length") or 0)) or b"{}")
        if self.path == "/private/graphql":
            return self.send(401, {"errors": [{"message": "sign in first"}]})
        if self.path != "/graphql":
            return self.send(404, {"error": "not here"})
        self.send(200, answer(body))

server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
with open(sys.argv[1] + ".tmp", "w") as f:
    f.write(str(server.server_address[1]))
import os
os.replace(sys.argv[1] + ".tmp", sys.argv[1])
server.serve_forever()
