// tests/studio/run.sh: a DataGrid's rows sorted by a click on a heading, filtered
// (the boxes under the headings, where, rowFilter) and its columns resized
var acme = Db.insert("Companies", { Name: "Acme" }).id;
var globex = Db.insert("Companies", { Name: "Globex" }).id;
[["Cora", 41, true, acme, "2026-03-01"], ["Abe", 9, false, globex, "2026-01-15"],
 ["Bea", 25, true, acme, null], ["Dan", 100, false, null, "2025-12-31"]].forEach(function (c) {
    Db.insert("Contacts", { Name: c[0], Age: c[1], Active: c[2], Company: c[3], Born: c[4] });
});
var g = Test.element("Main", "grid");
var events = [];
g.sorted.connect(function () { events.push("sorted " + g.orderBy + (g.descending ? " down" : "")); });
g.filtered.connect(function () { events.push("filtered " + g.rows.length); });
g.columnResized.connect(function () { events.push("resized " + g.resizedColumn + " " + g.columnWidth(g.resizedColumn)); });
g.columns = ["Name", "Age", "Active", "Company", "Born"];
g.table = "Contacts";
function names() { return g.rows.map(function (r) { return r.Name; }).join(","); }

Test.equal(names(), "Cora,Abe,Bea,Dan", "in the order they were made at first");
Test.equal([g.sortable, g.resizeColumns, g.showFilters], [true, true, false], "AllowSort and ResizeColumns on, ShowFilters off, as a new grid has them");

// sorting: a click on a heading, a second the other way, by number for a number
Test.click("Main", "grid", "Name");
Test.equal([names(), g.orderBy, g.descending], ["Abe,Bea,Cora,Dan", "Name", false], "a click on Name's heading: A to Z");
Test.click("Main", "grid", "Name");
Test.equal([names(), g.descending], ["Dan,Cora,Bea,Abe", true], "a second click: Z to A");
Test.click("Main", "grid", "Age");
Test.equal([names(), g.descending], ["Abe,Bea,Cora,Dan", false], "another heading: by it, smallest first (9, 25, 41, 100: as numbers)");
g.select(g.indexOfId(g.rows[2].id), false);
var cora = g.currentId;
g.sortBy("Age", true);
Test.equal([names(), g.currentRow.Name, g.currentId === cora], ["Dan,Cora,Bea,Abe", "Cora", true], "grid.sortBy(field, true): largest first, the chosen record still chosen");
g.descending = false;
Test.equal(names(), "Abe,Bea,Cora,Dan", "grid.descending = false: the other way again");
g.sortable = false;
Test.click("Main", "grid", "Name");
Test.equal(g.orderBy, "Age", "AllowSort off: a click on a heading doesn't sort");
g.sortable = true;
g.sortBy("", false);
Test.equal(names(), "Cora,Abe,Bea,Dan", "grid.sortBy(\"\"): the order they were made in");

// filtering: the boxes (what the column shows, or a comparison), where, rowFilter
var threw = "";
try { Test.filter("Main", "grid", "Name", "a"); } catch (e) { threw = String(e.message); }
Test.check(threw.indexOf("ShowFilters is False") >= 0, "no filter boxes until ShowFilters: " + threw);
g.showFilters = true;
Test.filter("Main", "grid", "Name", "a");
Test.equal(names(), "Cora,Abe,Bea,Dan", "\"a\" in Name: all four have one (any case)");
Test.filter("Main", "grid", "Name", "  BE ");
Test.equal(names(), "Abe,Bea", "\"BE\": the two with it");
Test.filter("Main", "grid", "Name", "");
Test.filter("Main", "grid", "Age", ">= 25");
Test.equal(names(), "Cora,Bea,Dan", "Age \">= 25\": as numbers (100 is more than 25)");
Test.filter("Main", "grid", "Active", "yes");
Test.equal(names(), "Cora,Bea", "and Active \"yes\": what the column shows (Yes)");
Test.filter("Main", "grid", "Company", "glob");
Test.equal(names(), "", "and Company \"glob\": a lookup by the name it shows; none of those");
g.clearFilters();
Test.filter("Main", "grid", "Company", "glob");
Test.equal(names(), "Abe", "grid.clearFilters(), then Company \"glob\": Globex's");
Test.filter("Main", "grid", "Company", "=");
Test.equal(names(), "Dan", "\"=\": the one with none");
Test.filter("Main", "grid", "Company", "<>");
Test.equal(names(), "Cora,Abe,Bea", "\"<>\": the ones with one");
Test.filter("Main", "grid", "Company", "");
Test.filter("Main", "grid", "Born", "< 2026-02-01");
Test.equal(names(), "Abe,Dan", "Born \"< 2026-02-01\": dates in order (an empty one isn't before anything)");
Test.equal([g.allRows.length, g.rows.length, g.filterText("Born"), JSON.stringify(g.filters)], [4, 2, "< 2026-02-01", "{\"Born\":\"< 2026-02-01\"}"],
           "grid.allRows: all four read; grid.rows the two shown; grid.filters, grid.filterText(field)");
g.filters = {};
Test.equal(names(), "Cora,Abe,Bea,Dan", "grid.filters = {}: all of them");
g.where = { Active: true };
Test.equal(names(), "Cora,Bea", "grid.where (asked of the database): the Active ones");
g.where = { Age: { op: "<", value: 30 } };
Test.equal([names(), g.allRows.length], ["Abe,Bea", 2], "grid.where with an op: only those read");
g.where = {};
g.rowFilter = function (r) { return r.Name.length === 3 && r.Name !== "Dan"; };
Test.equal(names(), "Abe,Bea", "grid.rowFilter: a function of the record");
g.rowFilter = null;
Test.equal(names(), "Cora,Abe,Bea,Dan", "grid.rowFilter = null: all of them");
Db.insert("Contacts", { Name: "Bert", Age: 30 });
g.setFilter("Name", "be");
Db.insert("Contacts", { Name: "Abbe", Age: 1 });
Test.equal(names(), "Abe,Bea,Bert,Abbe", "a filter stays on as the table changes: the new ones that match too");
g.clearFilters();

// widths: dragging a heading's edge, a double-click on it to fit, from code
var before = [g.columnWidth("Name"), g.columnWidth("Age")];
Test.check(before[0] >= 72 && before[1] >= 72, "the columns with no width share what's left (" + before + ")");
Test.dragColumn("Main", "grid", "Name", 40);
Test.equal([g.columnWidth("Name"), g.columnWidth("Age")], [before[0] + 40, before[1]], "Name's edge dragged 40 to the right: 40 wider, the others as they were");
Test.dragColumn("Main", "grid", "Name", -1000);
Test.equal(g.columnWidth("Name"), 16, "dragged far to the left: 16 pixels, no narrower");
g.setColumnWidth("Age", 50);
Test.equal(g.columnWidth("Age"), 50, "grid.setColumnWidth(field, 50)");
Test.doubleClick("Main", "grid", "Name");
var fitted = g.columnWidth("Name");
Test.check(fitted > 16 && fitted < 72, "a double-click on Name's edge: as wide as its widest (" + fitted + ")");
Test.equal(g.userWidths.Age, 50, "grid.userWidths: the widths set, by field");
g.resetColumnWidths();
Test.equal(g.columnWidth("Name"), before[0], "grid.resetColumnWidths(): as Columns gives them again");
g.resizeColumns = false;
threw = "";
try { Test.dragColumn("Main", "grid", "Name", 10); } catch (e) { threw = String(e.message); }
Test.check(threw.indexOf("ResizeColumns is False") >= 0, "ResizeColumns off: no dragging: " + threw);

Test.equal(events.slice(0, 6), ["sorted Name", "sorted Name down", "sorted Age", "sorted Age down", "sorted ", "filtered 4"],
           "sorted ran for each click and sortBy (not for a click with AllowSort off); filtered for each filter");
Test.check(events.indexOf("resized Name " + (before[0] + 40)) >= 0 && events.indexOf("resized Age 50") >= 0, "columnResized, with grid.resizedColumn and its width");
Test.done();
