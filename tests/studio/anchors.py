#!/usr/bin/env python3
"""Makes anchors.w95proj in DIR: a 400 x 300 form with an element for each
anchor, resized by its load code, which prints where they went.

    anchors.py DIR
"""
import json, os, sys
def el(t, n, x, y, w, h, across="Left", down="Top"):
    return {"type": t, "name": n, "x": x, "y": y, "width": w, "height": h, "props": {"anchorAcross": across, "anchorDown": down}}
load = r'''
var where = function (what) {
    console.log("T " + what + ": " + form.elements().map(function (e) { return e.objectName + " " + [e.x, e.y, e.width, e.height].join(","); }).join(" | "));
};
form.width = 600; form.height = 400; where("bigger");
form.width = 401; form.width = 399; form.width = 400; form.height = 300; where("back");
okButton.x -= 10; form.width = 500; where("moved by code");
okButton.anchorAcross = "Left"; form.width = 300; where("smaller");
Qt.callLater(App.quit);
'''
p = {"format": 1, "app": {"name": "anchors", "title": "Anchors", "version": "1.0", "startForm": "Main"}, "tables": [],
     "forms": [{"name": "Main", "width": 400, "height": 300, "props": {"minWidth": 200}, "code": {"load": load}, "controls": [
        el("Menu", "menu1", 0, 0, 400, 20),
        el("Label", "still", 8, 28, 80, 17), el("Label", "middle", 160, 28, 80, 17, "Center"),
        el("ListBox", "leftList", 8, 52, 188, 200, "Proportional", "Stretch"),
        el("ListBox", "rightList", 204, 52, 188, 200, "Proportional", "Stretch"),
        el("Button", "okButton", 312, 268, 80, 24, "Right", "Bottom")]}]}
json.dump(p, open(os.path.join(sys.argv[1], "anchors.w95proj"), "w"), indent=1)
