// tests/studio/run.sh: a DataGrid's column formats (money, number, percent), red
// negatives, rowStyle and cellStyle, the summary row, and calculated columns
var acme = Db.insert("Companies", { Name: "Acme" }).id;
[["Ann", 1649.42, 27.74, 3, acme], ["Bob", -2717.63, 5, 120, null], ["Cy", 0.5, 12.5, 0, acme]].forEach(function (c) {
    var r = Db.insert("Contacts", { Name: c[0], Balance: c[1], Ratio: c[2], Age: c[3], Company: c[4] });
    if (!r.ok) throw new Error(JSON.stringify(r.errors));
});
var g = Test.element("Main", "grid");
g.columns = ["Name", "Balance:96", "Ratio:percent", "Age:number red", "=Owes:money"];
g.computed = { Owes: function (r) { return r.Balance < 0 ? -r.Balance : 0; } };
g.table = "Contacts";
function col(name) { return g.shownFields[g.fieldIndex(name)]; }
function shown(name) { return g.rows.map(function (r) { return g.cellText(r[name], col(name)); }); }

Test.equal(g.shownFields.map(function (f) { return f.name; }), ["Name", "Balance", "Ratio", "Age", "Owes"], "Columns with formats, and a calculated column (=Owes)");
Test.equal(shown("Balance"), ["$1,649.42", "-$2,717.63", "$0.50"], "a Currency field: money, $ and thousands, the minus before the $");
Test.equal(shown("Ratio"), ["27.74%", "5.00%", "12.50%"], "Ratio:percent: two decimals and %");
Test.equal(shown("Age"), ["3", "120", "0"], "Age:number");
Test.equal(shown("Owes"), ["$0.00", "$2,717.63", "$0.00"], "=Owes:money: worked out from each record by grid.computed");
Test.equal([col("Balance").look.right, col("Name").look.right, col("Owes").look.right], [true, false, true], "numbers to the right, text to the left");
g.formats = { Balance: "number2", Ratio: "number1" };
Test.equal([shown("Balance")[1], shown("Ratio")[0]], ["-2,717.63", "27.7"], "grid.formats: number2 (thousands, two decimals), number1, over the type's own");
g.formats = { Balance: "money0" };
Test.equal(shown("Balance")[1], "-$2,718", "money0: no cents");
g.formats = {};

// red negatives, rowStyle and cellStyle
Test.equal([g.styleOf(col("Balance"), -1, g.rows[1]).foreColor, g.styleOf(col("Age"), -1, g.rows[1]).foreColor], ["", "#c00000"], "\"red\" in a column's format: its negatives in red; the others as they were");
g.negativeColor = "#ff0000";
Test.equal([g.styleOf(col("Balance"), -1, g.rows[1]).foreColor, g.styleOf(col("Name"), "-1", g.rows[1]).foreColor], ["#ff0000", ""], "negativeColor: every number column's negatives (not text's)");
g.rowStyle = function (r) { return r.Name === "Cy" ? { fontBold: true, backColor: "#ffffe0" } : null; };
g.cellStyle = function (field, value, r) { return field === "Name" && r.Balance < 0 ? { foreColor: "#0000c0", fontItalic: true } : null; };
var cy = g.styleOf(col("Age"), 0, g.rows[2]), bob = g.styleOf(col("Name"), "Bob", g.rows[1]);
Test.equal([cy.fontBold, cy.backColor, bob.foreColor, bob.fontItalic, g.styleOf(col("Name"), "Ann", g.rows[0]).fontBold], [true, "#ffffe0", "#0000c0", true, false],
           "rowStyle: Cy's row bold on yellow; cellStyle: Bob's name blue and italic");
g.rowStyle = null; g.cellStyle = null; g.negativeColor = "";

// the summary row: of every row that gets through the filters, in the columns' formats
g.summary = { Balance: "sum", Ratio: "average", Age: "max", Owes: "sum", Name: "count" };
Test.equal([g.summaryValue("Balance"), g.summaryValue("Name"), g.summaryValue("Age")], [-1067.71, 3, 120], "grid.summary: sum, count, max (summaryValue)");
Test.equal(g.shownFields.map(function (f, i) { return g.summaryText(f, i); }), ["3", "-$1,067.71", "15.08%", "120", "$2,717.63"],
           "the summary row as it shows: each in its column's format (a count a count)");
g.summary = ["Balance: sum", "Age: min"];
Test.equal([g.summaryText(col("Name"), 0), g.summaryText(col("Age"), 3), g.summaryText(col("Ratio"), 2)], ["Total", "0", ""], "Summary from the Properties window (\"Balance: sum\" lines); SummaryLabel in the first column");
g.showFilters = true;
g.setFilter("Company", "acme");
Test.equal(g.summaryValue("Balance"), 1649.92, "a filter: the total of the rows that match");
g.clearFilters();
g.rowsPerPage = 1;
Test.equal([g.rows.length, g.summaryValue("Balance")], [1, -1067.71, ], "pages: the total of every page");
g.rowsPerPage = 0;

// a calculated column sorts and filters; refreshOn reads again when another table changes
Test.click("Main", "grid", "Owes");
Test.equal(g.rows.map(function (r) { return r.Name; }), ["Ann", "Cy", "Bob"], "a click on the calculated column's heading: sorted by it (here, not by the database)");
Test.click("Main", "grid", "Owes");
Test.equal(g.rows[0].Name, "Bob", "and the other way");
g.sortBy("", false);
g.setFilter("Owes", "> 100");
Test.equal(g.rows.map(function (r) { return r.Name; }), ["Bob"], "a filter on it: \"> 100\"");
g.setFilter("Owes", "2,717");
Test.equal(g.rows.map(function (r) { return r.Name; }), ["Bob"], "or as it shows (\"2,717\")");
g.clearFilters();
var calls = 0;
g.computed = { Owes: function (r) { calls += 1; return Db.count("Companies") * 10; } };
Test.equal(shown("Owes")[0], "$10.00", "grid.computed changed: worked out again");
Db.insert("Companies", { Name: "Globex" });
Test.equal(shown("Owes")[0], "$10.00", "another table changes: not read again by itself");
g.refreshOn = ["Companies"];
Db.insert("Companies", { Name: "Initech" });
Test.equal(shown("Owes")[0], "$30.00", "refreshOn [\"Companies\"]: read again when Companies changes");
Db.update("Contacts", g.rows[0].id, { Name: "Ann" });
Test.equal(Db.get("Contacts", g.rows[0].id).Owes, undefined, "the calculated values aren't in the database");
Test.done();
