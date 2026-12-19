// tests/studio/run.sh: a DataGrid of an API table read a page at a time:
// 10 rows and More..., the next 10, the last 3; a search goes to the API
var g = Test.element("Main", "grid");
Test.equal(g.rows.length, 10, "the first page: 10 rows");
Test.check(g.hasMore, "and More... after them");
g.loadMore();
Test.equal(g.rows.length, 20, "More...: the next page");
g.loadMore();
Test.equal([g.rows.length, g.hasMore], [23, false], "the last three, and no More... after them");
g.search = "item 2";
Test.equal(g.rows.map(function (r) { return r.name; }).join(","), "Item 20,Item 21,Item 22,Item 23", "a search: the API's answer, from the first page again");
Test.equal(g.hasMore, false, "(all of them on one page)");
Test.done();
