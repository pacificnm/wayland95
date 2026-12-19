// tests/studio/run.sh: API tables a page at a time, and searching, sorting
// and filtering done by the API, against mockapi.py's /paged (23 items, 10
// a page). Prints what's wrong, then "ok N".
var problems = 0, checks = 0;
function expect(what, got, want) {
    checks++;
    if (JSON.stringify(got) !== JSON.stringify(want)) {
        problems++;
        Test.out("FAIL " + what + ": " + JSON.stringify(got) + ", not " + JSON.stringify(want));
    }
}
function requests() { return Db.callApi("open", "GET", "/paged/count").data; }
var fields = [{ name: "name", type: "text" }, { name: "color", type: "text" }];
function table(name, style, extra) {
    var t = { name: name, source: "api", api: "open", endpoint: "/paged/" + style, recordsPath: "items", itemPath: "item",
              key: "id", keyAuto: true, stamps: false, canCreate: false, canUpdate: false, canDelete: false,
              fields: fields, pagingStyle: style === "nexturl" ? "cursor" : style, pageSize: "10" };
    for (var k in extra) t[k] = extra[k];
    return t;
}
Db.setSchema([
    table("Pages", "page", { pageParam: "page", sizeParam: "per_page" }),
    table("Offsets", "offset", {}),
    table("Cursors", "cursor", { cursorParam: "cursor", cursorPath: "meta.next", sizeParam: "limit" }),
    table("Links", "link", { recordsPath: "", sizeParam: "per_page" }),
    table("NextUrls", "nexturl", { recordsPath: "results", cursorPath: "next" }),
    table("Searched", "page", { pageParam: "page", sizeParam: "per_page", searchParam: "q", sortParam: "sort", sortStyle: "minus",
                                filterParams: true }),
    table("OrderParam", "offset", { sortParam: "sort", sortStyle: "order", orderParam: "order" }),
    table("Capped", "page", { pageParam: "page", sizeParam: "per_page", maxPages: "2" }),
    table("OnePage", "page", { pagingStyle: "" }),
]);

function names(rows) { return rows.map(function (r) { return r.name.replace("Item ", ""); }).join(" "); }
var all = "01 02 03 04 05 06 07 08 09 10 11 12 13 14 15 16 17 18 19 20 21 22 23";

// only the pages it takes (the first select of the table: nothing kept yet)
var before = requests();
expect("Pages: limit 5 offset 12", names(Db.select("Pages", { limit: 5, offset: 12 })), "13 14 15 16 17");
expect("  (two pages asked for, not three)", (requests().page || 0) - (before.page || 0), 2);
expect("  hasMore after them", Db.hasMore("Pages"), true);

// every page, in each style
["Pages", "Offsets", "Cursors", "Links", "NextUrls"].forEach(function (t) {
    expect(t + ": every page", names(Db.select(t)), all);
});
expect("Cursors: the last ones", names(Db.select("Cursors", { offset: 20, limit: 10 })), "21 22 23");
expect("  nothing after them", Db.hasMore("Cursors"), false);
expect("pages()", [Db.pages("Pages"), Db.pages("OnePage")], [true, false]);
expect("no paging: the first page only", Db.select("OnePage").length, 10);
expect("maxPages 2: 20 at most", Db.select("Capped").length, 20);
// the API searches, sorts and filters
before = requests();
expect("search by the API", names(Db.select("Searched", { search: "item 1" })), "10 11 12 13 14 15 16 17 18 19");
expect("sort by the API, descending (-name)", names(Db.select("Searched", { orderBy: "name", descending: true, limit: 3 })), "23 22 21");
expect("a where by the API (?color=)", names(Db.select("Searched", { where: { color: "red" } })), "03 06 09 12 15 18 21");
expect("sort by order=desc", names(Db.select("OrderParam", { orderBy: "name", descending: true, limit: 2 })), "23 22");
// here, when the API isn't asked
expect("search here", names(Db.select("Pages", { search: "item 2" })), "20 21 22 23");
expect("a <> where here", Db.select("Pages", { where: { color: { op: "<>", value: "red" } } }).length, 16);
expect("count", Db.count("Links", { color: "blue" }), 8);
// one record: from the pages read, or by itself
expect("get: one in a later page", Db.get("Capped", 22).name, "Item 22");
expect("a field that isn't there", [Db.select("Pages", { where: { size: 3 } }).length, Db.lastError], [0, "Pages has no field named size."]);
// Add API Table's Read: how it pages, when the answer says
var r1 = Db.readEndpoint("open", "/paged/link"), r2 = Db.readEndpoint("open", "/paged/nexturl"), r3 = Db.readEndpoint("open", "/paged/cursor");
expect("Read sees a Link header", r1.pagingStyle, "link");
expect("Read sees a next address", [r2.pagingStyle, r2.cursorPath, r2.recordsPath], ["cursor", "next", "results"]);
expect("Read sees a cursor", [r3.pagingStyle, r3.cursorPath], ["cursor", "meta.next"]);
expect("Read of one that doesn't page", Db.readEndpoint("open", "/paged/page").pagingStyle, undefined);
Test.out(problems ? problems + " wrong" : "ok " + checks);
