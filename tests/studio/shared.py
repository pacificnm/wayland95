#!/usr/bin/env python3
"""Makes shared.w95proj in DIR: two forms that use the project's Shared Code
(functions, a property they share, one form's own function in its place), and
broken.w95proj, whose Shared Code has a mistake.

    shared.py DIR
"""
import json, os, sys
shared = r'''property int visits: 0
property var names: []
function clock(ms) { var s = Math.round(ms / 1000); return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0"); }
function visit(form) { visits += 1; names = names.concat([form.formName]); return form.element("label1").text; }
function where() { return "shared"; }
function wrong() { return nothingHere + 1; }'''
label = [{"type": "Label", "name": "label1", "x": 8, "y": 8, "width": 80, "height": 17, "props": {"text": "Hello"}}]
first = r'''console.log("T first " + clock(65000) + " " + visit(form) + " " + where());
App.openForm("Second");
console.log("T visits " + visits + " " + names.join() + " " + App.shared.visits + " " + App.shared.clock(5000));
visits = 10;
console.log("T set " + App.shared.visits);
Qt.callLater(App.quit);
wrong();'''
p = {"format": 1, "app": {"name": "shared", "title": "Shared", "version": "1.0", "startForm": "First"}, "tables": [], "shared": shared,
     "forms": [{"name": "First", "width": 200, "height": 100, "props": {}, "code": {"load": first}, "controls": label},
               {"name": "Second", "width": 200, "height": 100, "props": {}, "controls": label,
                "code": {"general": "function where() { return \"its own\"; }", "load": "console.log(\"T second \" + visit(form) + \" \" + where());"}}]}
json.dump(p, open(os.path.join(sys.argv[1], "shared.w95proj"), "w"), indent=1)
p["shared"] = "function good() { return 1; }\nfunction bad( { return 2; }"
json.dump(p, open(os.path.join(sys.argv[1], "broken.w95proj"), "w"), indent=1)
