// tests/studio/run.sh: Project > Import API Description with a GraphQL API: its schema in
// GraphQL's language (shop.graphql), and the same asked of mockgraphql.py (introspection);
// then its Products table read a page at a time, searched, added to, changed and deleted
// through the queries and mutations the import wrote, and Db.graphql. HERE and BASE (the
// mock's address) are put before it. Prints what's wrong, then "ok N".
var problems = 0, checks = 0;
function expect(what, got, want) {
    checks++;
    if (JSON.stringify(got) !== JSON.stringify(want)) {
        problems++;
        Test.out("FAIL " + what + ": " + JSON.stringify(got) + ", not " + JSON.stringify(want));
    }
}
function named(list, name) { return list.filter(function (x) { return x.name === name; })[0] || {}; }

// --- the schema language
var r = Db.readApiDescription(HERE + "/shop.graphql", "");
expect("read", [r.ok, r.error, r.graphql], [true, undefined, true]);
expect("api: named from the file, POSTs to /graphql, no address yet", [r.api.name, r.api.baseUrl, r.api.graphql], ["shop", "", "/graphql"]);
expect("tables: a connection's nodes, a plain list", r.tables.map(function (t) { return t.name; }), ["Products", "Tags"]);
var p = named(r.tables, "Products");
expect("Products: records, key, pages by first/after, pageInfo", [p.recordsPath, p.key, p.pagingStyle, p.sizeParam, p.cursorParam, p.cursorPath, p.morePath],
       ["data.products.nodes", "id", "cursor", "first", "after", "data.products.pageInfo.endCursor", "data.products.pageInfo.hasNextPage"]);
expect("  searched with its search argument", p.searchParam, "search");
expect("  its fields: plain ones and the vendor's (no lists, none needing arguments)", p.fields.map(function (f) { return f.name + ":" + f.type; }),
       ["name:text", "price:float", "stock:integer", "kind:choice", "released:date", "vendor_name:text", "vendor_email:text", "updatedAt:datetime"]);
expect("  an enum's values as choices; vendor.name's path", [named(p.fields, "kind").choices, named(p.fields, "vendor_name").path],
       [["TOOL", "TOY", "FOOD"], "vendor.name"]);
expect("  the input's must-haves required (not one with a default); one it doesn't take is the API's",
       [named(p.fields, "name").required, named(p.fields, "stock").required, named(p.fields, "updatedAt").readOnly], [true, undefined, true]);
expect("  can add, change, delete", [p.canCreate, p.canUpdate, p.canDelete], [true, true, true]);
expect("  the list's query", p.graphql.list,
       "query Products($first: Int, $after: String, $search: String) { products(first: $first, after: $after, search: $search) " +
       "{ nodes { id name price stock kind released vendor { name email } updatedAt } pageInfo { endCursor hasNextPage } } }");
expect("  one by its id", [p.graphql.get.indexOf("query ProductsOne($id: ID!) { product(id: $id) {"), p.graphql.getPath], [0, "data.product"]);
expect("  added: its input, the payload's product", [p.graphql.create, p.graphql.createPath],
       ["mutation AddProducts($input: ProductInput!) { createProduct(input: $input) { product { id } } }", "data.createProduct.product"]);
expect("  changed and deleted by id", [p.graphql.update, p.graphql["delete"]],
       ["mutation ChangeProducts($id: ID!, $input: ProductInput!) { updateProduct(id: $id, input: $input) { id } }",
        "mutation DeleteProducts($id: ID!) { deleteProduct(id: $id) }"]);
var t = named(r.tables, "Tags");
expect("Tags: key slug, added with arguments one by one", [t.key, t.pagingStyle, t.graphql.createInput, t.detail],
       ["slug", undefined, "", "query tags: 1 field, add"]);
expect("the rest, for Db.graphql", r.other, ["query ordersFor(customer): [Product]", "query stats: Stats", "mutation sendNewsletter(to): Boolean"]);
expect("notes: where it is, its sign-in", r.notes.length, 2);

// --- the same, asked of the API itself
var w = Db.readApiDescription(BASE + "/graphql", "gql");
expect("introspection: read", [w.ok, w.error], [true, undefined]);
expect("  its address and path", [w.api.name, w.api.baseUrl, w.api.graphql], ["gql", BASE, "/graphql"]);
var same = function (tables) { return JSON.stringify(tables.map(function (t) { var c = JSON.parse(JSON.stringify(t)); delete c.api; return c; })); };
expect("  the same tables as the schema's", same(w.tables) === same(r.tables), true);
var shut = Db.readApiDescription(BASE + "/private/graphql", "");
expect("one that wants a sign-in first: said", [shut.ok, shut.error.indexOf("wants a sign-in") > 0], [false, true]);
expect("a file that isn't one", Db.readApiDescription(HERE + "/graphql.js", "x").ok, false);

// --- used: the tables against the mock
Db.setApis([w.api]);
var products = named(w.tables, "Products");
products.pageSize = 5;
Db.setSchema([products]);
var rows = Db.select("Products", {});
expect("read: every page (5 at a time)", [rows.length, rows[0].name, rows[11].vendor_name], [12, "Product 01", "Acme"]);
expect("  types: a number, a date, an enum", [rows[2].price, rows[2].released, rows[2].kind], [4.5, "2024-01-03", "TOOL"]);
expect("  searched by the API", Db.select("Products", { search: "product 1" }).map(function (x) { return x.name; }),
       ["Product 10", "Product 11", "Product 12"]);
expect("  one by its id", Db.get("Products", "3").name, "Product 03");
var added = Db.insert("Products", { name: "Kettle", price: 20, kind: "TOOL", vendor_name: "Brew Co" });
expect("added: its new id", [added.ok, added.id], [true, "13"]);
expect("  and it's there, the vendor nested", [Db.get("Products", "13").name, Db.get("Products", "13").vendor_name], ["Kettle", "Brew Co"]);
var changed = Db.update("Products", "13", { price: 25 });
expect("changed", [changed.ok, Db.get("Products", "13").price], [true, 25]);
var refused = Db.insert("Products", { name: "", price: 1 });
expect("a must-have left out: refused before it's sent", refused.ok, false);
expect("deleted", [Db.remove("Products", "13").ok, Db.count("Products")], [true, 12]);

var s = Db.graphql("gql", "query { stats { count } }");
expect("Db.graphql: the answer's data", [s.ok, s.data.stats.count], [true, 12]);
var e = Db.graphql("gql", "query { nothing }", { a: [1, 2] });
expect("  its errors: said", [e.ok, e.error, e.errors.length], [false, "gql said: Cannot query that", 1]);

Test.out(problems ? problems + " wrong of " + checks : "ok " + checks);
