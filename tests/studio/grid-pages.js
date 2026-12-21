// tests/studio/run.sh: a DataGrid's rows a page at a time (RowsPerPage), with
// filters and sorting, the form's record on its page, and the keys
for (var i = 1; i <= 23; ++i)
    Db.insert("Contacts", { Name: "P" + (i < 10 ? "0" : "") + i, Age: i });
var g = Test.element("Main", "grid");
var pagesSeen = [];
g.pageChanged.connect(function () { pagesSeen.push(g.page); });
g.columns = ["Name", "Age"];
g.table = "Contacts";
function names() { return g.rows.map(function (r) { return r.Name; }).join(","); }

Test.equal([g.rowsPerPage, g.pageCount, g.rows.length], [0, 1, 23], "RowsPerPage 0 (a new grid's): all of them on one page");
g.rowsPerPage = 10;
Test.equal([g.page, g.pageCount, g.rows.length, g.rows[0].Name, g.pageText], [1, 3, 10, "P01", "1-10 of 23"], "RowsPerPage 10: page 1 of 3, its ten rows");
g.nextPage();
Test.equal([g.page, g.rows[0].Name, g.pageText], [2, "P11", "11-20 of 23"], "nextPage(): page 2");
g.lastPage();
Test.equal([g.page, names()], [3, "P21,P22,P23"], "lastPage(): the last three");
g.nextPage();
Test.equal(g.page, 3, "nextPage() on the last page: stays there");
g.previousPage();
Test.equal(g.page, 2, "previousPage()");
g.firstPage();
Test.equal(g.page, 1, "firstPage()");
g.goToPage(99);
Test.equal(g.page, 3, "goToPage(99): the last there is");
g.page = 2;
Test.equal([g.page, g.rows[0].Name], [2, "P11"], "grid.page = 2: that page");

// the chosen record keeps its page through a sort; a filter starts again from its page
Test.click("Main", "grid", 4);
Test.equal(g.currentRow.Name, "P15", "row 4 of page 2 chosen");
g.sortBy("Age", true);
Test.equal([g.page, g.currentRow.Name], [1, "P15"], "sorted largest first: P15 is on page 1 now, and that's the page shown");
g.sortBy("", false);
Test.equal([g.page, g.currentRow.Name], [2, "P15"], "back in the order they were made: page 2 again");
g.setFilter("Name", "P1");
Test.equal([g.pageCount, g.page, g.matching.length, g.currentRow.Name], [1, 1, 10, "P15"], "a filter: 10 match (P10-P19), one page, still P15");
g.clearFilters();
g.goToPage(3);
Test.equal(g.currentRow, null, "another page: the chosen record isn't on it");
Db.insert("Contacts", { Name: "P24", Age: 24 });
Test.equal([g.page, g.pageText], [3, "21-24 of 24"], "the table changes: the same page, the new one on it");
g.setFilter("Name", "zzz");
Test.equal([g.page, g.pageCount, g.rows.length, g.pageText], [1, 1, 0, "No rows"], "nothing matches: page 1 of 1, empty");
g.clearFilters();

var f = Test.form("Main");
if (g.following) {
    g.goToPage(3);
    f.loadRecord(Db.select("Contacts", { where: { Name: "P05" } })[0].id);
    Test.equal([g.page, g.currentRow ? g.currentRow.Name : null], [1, "P05"], "the form moves to a record on another page (FollowForm): the grid goes to its page");
} else {
    Test.check(false, "the grid follows Main's form");
}
g.rowsPerPage = 0;
Test.equal([g.page, g.pageCount, g.rows.length], [1, 1, 24], "RowsPerPage back to 0: all on one page");
Test.check(pagesSeen.length > 5 && pagesSeen.indexOf(3) >= 0, "pageChanged ran as the pages changed: " + pagesSeen);
Test.done();
