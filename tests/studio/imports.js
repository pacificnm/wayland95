// tests/studio/run.sh: HAL and JSON:API lists, from a description (library-openapi.yaml)
// and read from mockapi.py's answers (Add API Table), then used: every page, and JSON:API's
// writes. HERE and BASE are put before it. Prints what's wrong, then "ok N".
var problems = 0, checks = 0;
function expect(what, got, want) {
    checks++;
    if (JSON.stringify(got) !== JSON.stringify(want)) {
        problems++;
        Test.out("FAIL " + what + ": " + JSON.stringify(got) + ", not " + JSON.stringify(want));
    }
}
function named(list, name) { return list.filter(function (x) { return x.name === name; })[0] || {}; }
function shape(fields) { return fields.map(function (f) { return f.name + ":" + f.type + (f.path ? "@" + f.path : ""); }); }

// --- the description
var r = Db.readApiDescription(HERE + "/library-openapi.yaml", "");
expect("read", [r.ok, r.error], [true, undefined]);
expect("its servers, to choose from (the first by default)", [r.servers, r.api.baseUrl],
       [[{ description: "Production", url: "https://api.library.example" },
         { description: "Sandbox", url: "https://sandbox.library.example" }], "https://api.library.example"]);
var o = named(r.tables, "Orders");
expect("HAL: its records in _embedded, the next page in _links", [o.recordsPath, o.pagingStyle, o.cursorPath],
       ["_embedded.orders", "cursor", "_links.next.href"]);
expect("HAL: its fields (not its _links)", shape(o.fields), ["number:integer", "status:choice", "total:float"]);
var a = named(r.tables, "Articles");
expect("JSON:API: records in data, key id, the type, one record in data", [a.recordsPath, a.key, a.jsonApi, a.itemPath],
       ["data", "id", "articles", "data"]);
expect("JSON:API: its attributes as fields, by their names", shape(a.fields), ["title:text@attributes.title", "words:integer@attributes.words"]);
expect("JSON:API: title required, its length", [named(a.fields, "title").required, named(a.fields, "title").maxLength], [true, 120]);
expect("JSON:API: the next page in links", [a.pagingStyle, a.cursorPath], ["cursor", "links.next"]);
expect("JSON:API: its media type both ways", r.api.headers, ["Accept: application/vnd.api+json", "Content-Type: application/vnd.api+json"]);
expect("JSON:API: can add, change, delete", [a.canCreate, a.canUpdate, a.canDelete], [true, true, true]);
var one = Db.readApiDescription(HERE + "/shop-openapi.yaml", "");
expect("one server: nothing to choose", one.servers, []);

// --- the answers themselves (Add API Table)
var h = Db.readEndpoint("open", "/hal/orders");
expect("HAL answer: where, key, fields, pages", [h.ok, h.recordsPath, h.key, shape(h.fields), h.pagingStyle, h.cursorPath],
       [true, "_embedded.orders", "", ["number:integer", "total:float", "status:text"], "cursor", "_links.next.href"]);
var j = Db.readEndpoint("open", "/jsonapi/articles");
expect("JSON:API answer: where, key, type, fields, pages", [j.ok, j.recordsPath, j.key, j.jsonApi, shape(j.fields), j.pagingStyle, j.cursorPath],
       [true, "data", "id", "articles", ["title:text@attributes.title", "words:integer@attributes.words"], "cursor", "links.next"]);

// --- used, against the mock (its API as the description made it, at BASE)
r.api.baseUrl = BASE;
o.api = a.api = r.api.name;
o.key = "number";
delete o.detail;
delete a.detail;
Db.setApis([r.api]);
Db.setSchema([o, a]);
expect("HAL: every page", Db.select("Orders", {}).map(function (x) { return x.id; }), [1, 2, 3, 4, 5]);
expect("JSON:API: every page", Db.select("Articles", {}).map(function (x) { return x.title; }), ["Article 1", "Article 2", "Article 3"]);
var added = Db.insert("Articles", { title: "Article 4", words: 50 });
expect("JSON:API: added ({ data: { type, attributes } }), its id from data", [added.ok, added.id, added.error], [true, "4", undefined]);
var changed = Db.update("Articles", "2", { title: "Article Two" });
expect("JSON:API: changed (the id and type in it)", [changed.ok, changed.error], [true, undefined]);
expect("JSON:API: deleted", Db.remove("Articles", "1").ok, true);
expect("JSON:API: as the API has them now", Db.select("Articles", {}).map(function (x) { return x.id + " " + x.title + " " + x.words; }),
       ["2 Article Two 200", "3 Article 3 300", "4 Article 4 50"]);

Test.out(problems ? problems + " problems" : "ok " + checks);
