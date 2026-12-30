#!/usr/bin/env python3
"""Makes debug.w95proj in DIR: a button whose code the Studio's breakpoints pause.

    debugging.py DIR
"""
import json, os, sys
clicked = '''var list = [1, 2, { k: "v" }], who = "Ann";
var total = 0;
// add them up

list.forEach(function (n) {
    total += twice(n);
});
App.writeTextFile("~/step.txt", who + " " + total);
form.title = "Done";
nosuch.thing();'''
shared = '''property int calls: 0
function twice(n) {
    calls += 1;
    return typeof n === "number" ? n * 2 : 0;
}'''
p = {"format": 1, "app": {"name": "debug", "title": "Debug", "version": "1.0", "startForm": "Main"}, "database": {"driver": "sqlite", "file": "debug.db"},
     "tables": [], "shared": shared,
     "forms": [{"name": "Main", "width": 320, "height": 160, "props": {"title": "Debug"}, "code": {}, "controls": [
         {"type": "Button", "name": "button1", "x": 16, "y": 16, "width": 120, "height": 40, "props": {"text": "Add"}, "events": {"clicked": clicked}}]}]}
json.dump(p, open(os.path.join(sys.argv[1], "debug.w95proj"), "w"), indent=1)
