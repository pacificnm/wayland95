#!/usr/bin/env python3
"""Makes reports.w95proj in DIR, a register of 120 payments in a DataGrid,
and reports.test.js, which prints it and reports of its table.

    reports.py DIR
"""
import json, os, sys
load = r'''
var kinds = ["Food", "Rent", "Car"];
for (var i = 1; i <= 120; ++i)
    Db.insert("Payments", { Day: "2026-0" + (1 + i % 6) + "-1" + i % 10, Payee: "Payee " + i, Kind: kinds[i % 3], Amount: i % 7 === 0 ? 1000 : -i,
                            Notes: i === 5 ? "A long note that has to go on to another line, and then another, because the column is much narrower than what it says" : "" });
'''
p = {"format": 1, "app": {"name": "reports", "title": "Reports", "version": "1.0", "startForm": "Main"},
     "database": {"driver": "sqlite", "file": "reports.db"},
     "tables": [{"name": "Payments", "fields": [{"name": "Day", "type": "date"}, {"name": "Payee", "type": "text"}, {"name": "Kind", "type": "text"},
                                                 {"name": "Amount", "type": "currency"}, {"name": "Notes", "type": "text"}]}],
     "forms": [{"name": "Main", "width": 600, "height": 300, "props": {"title": "Register"}, "code": {"load": load}, "controls": [
        {"type": "Menu", "name": "menu1", "x": 0, "y": 0, "width": 600, "height": 20, "events": {}, "props": {"menus": [
            {"text": "&File", "name": "fileMenu", "items": [{"text": "&Print...", "name": "filePrint", "action": "print"}]}]}},
        {"type": "DataGrid", "name": "grid1", "x": 8, "y": 28, "width": 584, "height": 260, "events": {}, "props": {
            "table": "Payments", "columns": ["Day:80", "Payee:120", "Kind:60", "Amount:90:money red", "Notes"], "summary": ["Amount: sum", "Payee: count"],
            "rowsPerPage": 20}}]}]}
json.dump(p, open(os.path.join(sys.argv[1], "reports.w95proj"), "w"), indent=1)
open(os.path.join(sys.argv[1], "reports.test.js"), "w").write(r'''
var f = Test.form("Main"), grid = Test.element(f, "grid1"), out = Test.folder;
var r;
grid.printToPdf("register.pdf", {}, function (x) { r = x; });
Test.check(r.ok && r.pages > 1 && r.pages === r.all, "the grid's rows, all of them: " + r.pages + " pages " + r.error);
grid.printToPdf("groups.pdf", { groupBy: "Kind", title: "By kind", subtitle: "January to June", landscape: true, paper: "Letter", labels: { Day: "Date" } }, function (x) { r = x; });
Test.check(r.ok, "in groups");
grid.printToPdf("one.pdf", { from: 2, to: 2 }, function (x) { r = x; });
Test.equal([r.ok, r.pages].join(), "true,1", "one page of it");
grid.printToPdf("none.pdf", { from: 99 }, function (x) { r = x; });
Test.check(!r.ok && /no page 99/.test(r.error), "a page there isn't: " + r.error);
grid.printToPdf("/nowhere/at/all.pdf", {}, function (x) { r = x; });
Test.check(!r.ok && r.error !== "", "a file that can't be written: " + r.error);
f.reportToPdf("where.pdf", { table: "Payments", where: { Kind: "Rent" }, orderBy: "Amount", columns: ["Payee:200", "Amount:90:money"], summary: { Amount: "sum" }, title: "Rent" }, function (x) { r = x; });
Test.check(r.ok, "a table's, with no grid: " + r.error);
f.reportToPdf("rows.pdf", { rows: [{ Name: "Ann", Hours: 7.5 }, { Name: "Bob", Hours: 6 }], columns: ["Name:200", "Hours:60:number1"], summary: { Hours: "sum" }, title: "Hours" }, function (x) { r = x; });
Test.check(r.ok, "code's own rows: " + r.error);
// the Action, and Print's box answered (a test prints nothing: it says where the pages go)
Test.choose("printed.pdf");
Test.click(f, "menu1", "filePrint");
Test.wait(300, function () { Test.check(App.fileInfo("printed.pdf").exists, "the menu's Print"); });
grid.print({}, function (x) { Test.check(x.cancelled && !x.ok, "Cancel in the box"); });
''')
