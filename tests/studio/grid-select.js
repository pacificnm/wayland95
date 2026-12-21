// tests/studio/run.sh: a DataGrid's rows chosen one or several at a time
// (MultiSelect: Ctrl+click, Shift+click, selectAll), and its right-click menu
["Ann", "Bob", "Cy", "Di", "Ed", "Flo"].forEach(function (n, i) { Db.insert("Contacts", { Name: n, Age: 20 + i }); });
var g = Test.element("Main", "grid");
var events = [];
g.selectionChanged.connect(function () { events.push("selection " + g.selectionCount); });
g.columns = ["Name", "Age"];
g.table = "Contacts";
function chosen() { return g.selectedRows.map(function (r) { return r.Name; }).join(","); }

Test.click("Main", "grid", 1);
Test.equal([chosen(), g.currentRow.Name, g.selectionCount], ["Bob", "Bob", 1], "a click: that row chosen");
Test.click("Main", "grid", 3, "ctrl");
Test.equal(chosen(), "Di", "without MultiSelect a Ctrl+click chooses that row alone");
g.selectAll();
Test.equal(chosen(), "Di", "and selectAll() does nothing");

g.multiSelect = true;
Test.click("Main", "grid", 1);
Test.click("Main", "grid", 3, "ctrl");
Test.equal([chosen(), g.currentRow.Name], ["Bob,Di", "Di"], "MultiSelect: Ctrl+click adds a row");
Test.click("Main", "grid", 1, "ctrl");
Test.equal(chosen(), "Di", "Ctrl+click on a chosen row lets it go");
Test.click("Main", "grid", 5, "shift");
Test.equal(chosen(), "Bob,Cy,Di,Ed,Flo", "Shift+click: from the last one Ctrl+clicked (Bob) to this one, as Windows does");
Test.click("Main", "grid", 0);
Test.click("Main", "grid", 4, "ctrl");
Test.click("Main", "grid", 5, "ctrl shift");
Test.equal(chosen(), "Ann,Ed,Flo", "Ctrl+Shift+click: that range added to what's chosen");
Test.click("Main", "grid", 2);
Test.equal(chosen(), "Cy", "a plain click: only that one again");
g.selectAll();
Test.equal(g.selectionCount, 6, "selectAll(): every row");
g.clearSelection();
Test.equal(g.selectionCount, 0, "clearSelection(): none");
var ann = g.rows[0].id, ed = g.rows[4].id;
g.selectIds([ed, ann]);
Test.equal([chosen(), g.isSelected(ann), g.isSelected(g.rows[1].id)], ["Ann,Ed", true, false], "selectIds(ids), isSelected(id); selectedRows in the grid's order");
g.setSelected(ann, false);
g.setSelected(g.rows[1].id, true);
Test.equal(chosen(), "Bob,Ed", "setSelected(id, on)");

// the chosen ones across pages, and gone when they're filtered away or deleted
g.rowsPerPage = 3;
g.selectIds([g.matching[1].id, g.matching[4].id]);
Test.equal([chosen(), g.page], ["Bob,Ed", 2], "chosen on two pages (the grid on the last one's page)");
g.goToPage(1);
Test.equal(chosen(), "Bob,Ed", "another page: still chosen");
g.setFilter("Name", "b");
Test.equal(chosen(), "Bob", "a filter hides Ed: he isn't chosen any more");
g.clearFilters();
g.rowsPerPage = 0;
g.selectIds([g.matching[1].id, g.matching[2].id]);
Db.remove("Contacts", g.matching[2].id);
Test.equal(chosen(), "Bob", "a chosen record deleted: not chosen");

// the right-click menu
var threw = "";
try { Test.rightClick("Main", "grid", 0, "Edit"); } catch (e) { threw = String(e.message); }
Test.check(threw.indexOf("no MenuItems") >= 0, "no MenuItems: no menu (" + threw + ")");
g.menuItems = ["&Edit", "&View", "-", { text: "&Delete", name: "remove" }];
var clicked = [];
g.menuOpening.connect(function () { g.setMenuEnabled("Edit", g.selectionCount === 1); });
g.menuItemClicked.connect(function () { clicked.push(g.menuItem + ":" + chosen()); });
g.selectIds([g.matching[0].id, g.matching[1].id]);
Test.rightClick("Main", "grid", 1, "View");
Test.equal(clicked, ["View:Ann,Bob"], "a right-click on a chosen row keeps them all chosen; View runs menuItemClicked with grid.menuItem");
threw = "";
try { Test.rightClick("Main", "grid", 1, "Edit"); } catch (e) { threw = String(e.message); }
Test.check(threw.indexOf("isn't enabled") >= 0, "menuOpening turned Edit off for two rows (" + threw + ")");
Test.rightClick("Main", "grid", 3, "Edit");
Test.equal(clicked[1], "Edit:Ed", "a right-click on another row chooses it alone first; Edit on again");
Test.rightClick("Main", "grid", 3, "Delete");
Test.equal(clicked[2], "remove:Ed", "an item with a name: grid.menuItem is its name");
Test.check(events.length > 10, "selectionChanged ran as the rows chosen changed (" + events.length + " times)");
Test.done();
