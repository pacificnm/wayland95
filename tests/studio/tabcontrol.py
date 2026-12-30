#!/usr/bin/env python3
"""Makes tabcontrol.w95proj in DIR, a settings form with two pages, a page
inside a page and a record, and tabcontrol.test.js, which uses it as a
person would.

    tabcontrol.py DIR
"""
import json, os, sys
def el(t, n, x, y, w, h, **props):
    events = props.pop("events", {})
    return {"type": t, "name": n, "x": x, "y": y, "width": w, "height": h, "props": props, "events": events}
p = {"format": 1, "app": {"name": "tabcontrol", "title": "Tabs", "version": "1.0", "startForm": "Main"},
     "database": {"driver": "sqlite", "file": "tabcontrol.db"},
     "tables": [{"name": "Things", "fields": [{"name": "Title", "type": "text", "required": True}]}],
     "forms": [{"name": "Main", "width": 400, "height": 300, "props": {"title": "Settings", "table": "Things", "showErrors": False}, "code": {}, "controls": [
        # (before the TabControl it's on: the order doesn't matter)
        el("Button", "nearRight", 300, 48, 80, 24, text="Browse...", tabControl="tabs1", anchorAcross="Right"),
        el("TabControl", "tabs1", 8, 8, 384, 240, pages=["General", "Colors"], anchorAcross="Stretch", anchorDown="Stretch",
           events={"changed": 'console.log("T changed to " + tabs1.currentPage + " " + tabs1.page);'}),
        el("TextBox", "titleBox", 24, 48, 200, 21, field="Title", tabControl="tabs1"),
        el("OptionButton", "one", 24, 80, 80, 17, text="One", checked=True, tabControl="tabs1"),
        el("OptionButton", "two", 24, 48, 80, 17, text="Two", checked=True, tabControl="tabs1", tabPage=1),
        el("TabControl", "inner", 120, 48, 200, 120, pages=["A", "B"], tabControl="tabs1", tabPage=1),
        el("Button", "deep", 136, 88, 80, 24, text="Deep", tabControl="inner", tabPage=1, events={"clicked": 'console.log("T deep clicked");'}),
        el("Button", "okButton", 312, 264, 80, 24, text="OK", anchorAcross="Right", anchorDown="Bottom")]}]}
json.dump(p, open(os.path.join(sys.argv[1], "tabcontrol.w95proj"), "w"), indent=1)
open(os.path.join(sys.argv[1], "tabcontrol.test.js"), "w").write(r'''
var f = Test.form("Main"), e = function (n) { return Test.element(f, n); };
var seen = function () { return f.elements().filter(function (x) { return x.visible; }).map(function (x) { return x.objectName; }).join(" "); };
var refused = function (fn) { try { fn(); return "allowed"; } catch (x) { return x.message; } };
var at = function (n) { var x = e(n), p = x.mapToItem(null, 0, 0); return [p.x, p.y, x.width, x.height].join(","); };
Test.equal(f.elements().length, 8, "form.elements() has those on the pages");
Test.equal(seen(), "nearRight tabs1 titleBox one okButton", "the first page showing");
Test.equal(at("nearRight"), "300,48,80,24", "where it was designed");
Test.check(/on tabs1's page Colors/.test(refused(function () { Test.click(f, "two"); })), "one on another page can't be clicked");
Test.pick(f, "tabs1", "Colors");
Test.equal(seen(), "tabs1 two inner okButton", "the second page");
Test.click(f, "two");
Test.equal(e("one").checked, true, "option buttons are apart on each page");
Test.pick(f, "inner", 1);
Test.equal(at("deep"), "136,88,80,24", "on a page of a page");
Test.click(f, "deep");
Test.check(!f.save(), "nothing in Title: not saved");
Test.equal(e("tabs1").currentPage, 0, "the page with what's wrong shows");
f.width = 500; f.height = 350;
Test.wait(300, function () { // (the window's new size)
Test.equal([at("tabs1"), at("nearRight"), at("titleBox"), at("okButton")].join(" "), "8,8,484,290 400,48,80,24 24,48,200,21 412,314,80,24", "bigger: Right follows the TabControl's edge");
e("tabs1").width = 384;
Test.equal(at("nearRight"), "300,48,80,24", "the TabControl made narrower by code");
e("tabs1").x += 10;
Test.equal(at("titleBox"), "34,48,200,21", "moved by code: what's on it goes with it");
e("tabs1").enabled = false;
Test.equal(e("titleBox").enabled, false, "greyed with it");
e("tabs1").enabled = true; e("tabs1").currentPage = 1;
f.reset();
Test.equal(e("tabs1").currentPage, 0, "form.reset(): the page it opened with");
Test.equal(e("tabs1").pageNumber("Colors"), 1, "pageNumber");
});
''')
