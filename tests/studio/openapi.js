// tests/studio/run.sh: Project > Import API Description: an OpenAPI 3 description
// in YAML and a Swagger 2 one in JSON read into an API, its secrets and its
// tables; then one of those tables used against mockapi.py. HERE (this folder)
// is put before it. Prints what's wrong, then "ok N".
var problems = 0, checks = 0;
function expect(what, got, want) {
    checks++;
    if (JSON.stringify(got) !== JSON.stringify(want)) {
        problems++;
        Test.out("FAIL " + what + ": " + JSON.stringify(got) + ", not " + JSON.stringify(want));
    }
}
function named(list, name) { return list.filter(function (x) { return x.name === name; })[0] || {}; }

var r = Db.readApiDescription(HERE + "/shop-openapi.yaml", "");
expect("read", [r.ok, r.error], [true, undefined]);
expect("title and version", [r.title, r.version], ["Corner Shop", "2.1"]);
expect("api name from the title", r.api.name, "corner_shop");
expect("address: the server's, its variable's default, no / at the end", r.api.baseUrl, "https://eu.shop.example/v2");
expect("sign-in: the key, in a header, as a secret", r.api.auth,
       { keyIn: "header", keyName: "X-Shop-Key", keyValue: "${secret:corner_shop_key}", type: "apikey" });
expect("the secret, its help from a > text", r.secrets,
       [{ help: "From the shop's settings page, under Developers.", label: "Corner Shop API key", name: "corner_shop_key" }]);
expect("tables", r.tables.map(function (t) { return t.name; }), ["Customers", "Cursor", "Products"]);

var p = named(r.tables, "Products");
expect("Products: endpoint, records in data, key id", [p.endpoint, p.recordsPath, p.key, p.itemPath], ["/products", "data", "id", "data"]);
expect("  can add, change (PATCH), delete", [p.canCreate, p.canUpdate, p.updateMethod, p.canDelete], [true, true, "PATCH", true]);
expect("  pages by a cursor, and where the next is", [p.pagingStyle, p.cursorParam, p.cursorPath, p.sizeParam],
       ["cursor", "cursor", "meta.next_cursor", "limit"]);
expect("  searched by q, filtered by its fields", [p.searchParam, p.filterParams], ["q", true]);
expect("  fields (allOf put together; a list left out; an object's inside)",
       p.fields.map(function (f) { return f.name + ":" + f.type + (f.path ? "@" + f.path : ""); }),
       ["added:datetime", "in_stock:boolean@in stock", "kind:choice", "maker_name:text@maker.name", "maker_site:url@maker.site",
        "name:text", "price:float"]);
expect("  name: required, its length", [named(p.fields, "name").required, named(p.fields, "name").maxLength], [true, 80]);
expect("  kind's choices", named(p.fields, "kind").choices, ["food", "drink", "other thing"]);
expect("  its line in the list", p.detail, "GET /products: 7 fields, add, change, delete, pages");

var c = named(r.tables, "Customers");
expect("Customers: a bare list, key uuid, read-only", [c.recordsPath, c.key, c.canCreate, c.canUpdate, c.canDelete], ["", "uuid", false, false, false]);
expect("  pages by its Link header; sorted by sort + direction", [c.pagingStyle, c.sizeParam, c.sortParam, c.sortStyle, c.orderParam],
       ["link", "per_page", "sort", "order", "direction"]);
expect("  fields", c.fields.map(function (f) { return f.name + ":" + f.type; }), ["born:date", "email:email"]);
expect("other things it does", r.other, ["GET /health  Is it up", "POST /products/{productId}/restock  Restock: order more"]);

// Swagger 2, JSON
var s = Db.readApiDescription(HERE + "/notes-swagger.json", "notes");
expect("swagger: address from host, basePath, https", [s.ok, s.api.name, s.api.baseUrl], [true, "notes", "https://notes.example/api"]);
expect("  basic sign-in, its password a secret", [s.api.auth.type, s.api.auth.password, s.secrets[0].name], ["basic", "${secret:notes_password}", "notes_password"]);
var n = s.tables[0];
expect("  Notes", [n.name, n.key, n.canCreate, n.canUpdate, n.updateMethod, n.canDelete], ["Notes", "id", true, true, "PUT", false]);
expect("  offset pages, searched", [n.pagingStyle, n.offsetParam, n.limitParam, n.searchParam], ["offset", "offset", "limit", "search"]);
expect("  a note about the user name", s.notes.length, 1);

// not one at all
var bad = Db.readApiDescription(HERE + "/openapi.js", "");
expect("not an API description", bad.ok, false);
expect("not there", Db.readApiDescription(HERE + "/nothing.yaml", "").error, HERE + "/nothing.yaml can't be read.");

// --- a Postman collection: its requests, and the answers saved with them
var pm = Db.readApiDescription(HERE + "/shop-postman.json", "");
expect("Postman: read", [pm.ok, pm.error, pm.postman, pm.title], [true, undefined, true, "Corner Shop"]);
expect("  its address: the {{baseUrl}} its requests start with", [pm.api.name, pm.api.baseUrl], ["corner_shop", "https://shop.example/api"]);
expect("  its sign-in: the key header, asked for (not the collection's own value)", [pm.api.auth, pm.secrets.map(function (x) { return x.name; })],
       [{ keyIn: "header", keyName: "X-Api-Key", keyValue: "${secret:corner_shop_key}", type: "apikey" }, ["corner_shop_key"]]);
expect("  tables: the GETs with a saved list", pm.tables.map(function (t) { return t.name; }), ["Page", "Products"]);
var pp = named(pm.tables, "Products");
expect("  Products: records in data, its id, its item path", [pp.endpoint, pp.recordsPath, pp.key, pp.itemPath], ["/products", "data", "id", "data"]);
expect("  its fields from the example", pp.fields.map(function (f) { return f.name + ":" + f.type; }),
       ["inStock:boolean", "name:text", "price:float", "released:date", "updated:datetime", "vendor_email:email", "vendor_name:text"]);
expect("  :id and {{productId}} both its item path: add, change (PATCH), delete", [pp.canCreate, pp.canUpdate, pp.updateMethod, pp.canDelete],
       [true, true, "PATCH", true]);
expect("  pages by number", [pp.pagingStyle, pp.pageParam, pp.sizeParam], ["page", "page", "per_page"]);
expect("  the rest, and another API's left out", pm.other, ["GET /customers  Customers", "POST /orders/{id}/ship  Ship an order"]);
expect("  a GET with no example answer: said", pm.notes.filter(function (n) { return n.indexOf("GET /customers has no saved example answer") === 0; }).length, 1);
var pg = Db.readApiDescription(HERE + "/shop-postman.json", "open");
var page = named(pg.tables, "Page");
delete page.detail;
page.pageSize = "10";
Db.setSchema([page]);
var prow = Db.select("Page", {});
expect("  its table, used (the project's \"open\" API): every page", [prow.length, prow[22].name, prow[3].color], [23, "Item 23", "green"]);

// a table it made, against the mock API (as the project's "open" API)
var o = Db.readApiDescription(HERE + "/shop-openapi.yaml", "open");
var cursor = named(o.tables, "Cursor");
delete cursor.detail;
cursor.pageSize = "10";
Db.setSchema([cursor]);
var rows = Db.select("Cursor", {});
expect("its table, used: every page of it", [rows.length, rows[0].name, rows[22].name], [23, "Item 01", "Item 23"]);
expect("  one by its key", Db.get("Cursor", 5).name, "Item 05");

Test.out(problems ? problems + " problems" : "ok " + checks);
