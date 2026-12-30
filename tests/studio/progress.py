#!/usr/bin/env python3
"""Makes progress.w95proj in DIR: ProgressBars, set from code, with a Max of 1,
busy, past the end, with nothing to do, and bound to a field.

    progress.py DIR
"""
import json, os, sys
bars = [("plain", {"value": 40}), ("songs", {"max": 12, "showPercent": True}), ("fraction", {"max": 1}), ("nothing", {"max": 0}),
        ("busy1", {"busy": True}), ("colored", {"value": 60, "foreColor": "#008000"}), ("bound", {"field": "Done"})]
load = r'''
var say = function (what) { console.log("T " + what); };
say("starts " + plain.percent + " " + songs.percent + " " + nothing.percent);
songs.value = 3; say("3 of 12 " + songs.percent);
songs.value = 20; say("past the end " + songs.percent);
songs.value = -4; say("before the start " + songs.percent);
fraction.value = 0.255; say("fraction " + fraction.percent);
form.setField("Done", 70); say("bound " + bound.percent);
form.reset(); say("reset " + songs.value + " " + bound.percent + " " + busy1.busy);
songs.value = 5;
Qt.callLater(App.quit);
'''
p = {"format": 1, "app": {"name": "progress", "title": "Progress", "version": "1.0", "startForm": "Main"},
     "database": {"driver": "sqlite", "file": "progress.db"},
     "tables": [{"name": "Jobs", "fields": [{"name": "Done", "type": "integer", "default": 10}]}],
     "forms": [{"name": "Main", "width": 260, "height": 28 * len(bars) + 12, "props": {"title": "Progress", "table": "Jobs"}, "code": {"load": load},
                "controls": [{"type": "ProgressBar", "name": n, "x": 12, "y": 12 + 28 * i, "width": 236, "height": 18, "props": q}
                             for i, (n, q) in enumerate(bars)]}]}
json.dump(p, open(os.path.join(sys.argv[1], "progress.w95proj"), "w"), indent=1)
