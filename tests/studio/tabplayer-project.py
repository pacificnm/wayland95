#!/usr/bin/env python3
"""Writes tabplayer.w95proj in DIR for tests/studio/tabplayer.js: a form with
a TabPlayer showing FILE (a tab file; "" for none). Its events are kept in the
form's `said` list. PROPS (JSON) are more of the TabPlayer's properties.

    tabplayer-project.py DIR [FILE [PROPS]]
"""
import json, os, sys

d = sys.argv[1]
props = {"source": sys.argv[2] if len(sys.argv) > 2 else ""}
props.update(json.loads(sys.argv[3]) if len(sys.argv) > 3 else {})
project = {
    "format": 1,
    "app": {"name": "tabplayertest", "title": "TabPlayer Test", "version": "1.0", "startForm": "Main"},
    "database": {"driver": "sqlite", "file": "tabplayertest.db"},
    "tables": [],
    "forms": [{
        "name": "Main", "width": 900, "height": 640, "props": {"title": "TabPlayer"},
        "code": {"general": "property var said: []\nfunction note(s) { said.push(s); }"},
        "controls": [
            {"type": "TabPlayer", "name": "tabs1", "x": 8, "y": 8, "width": 884, "height": 624, "props": props,
             "events": {"loaded": 'note("loaded " + tabs1.barCount);',
                        "failed": 'note("failed " + tabs1.error);',
                        "rendered": 'note("rendered");',
                        "beatClicked": 'note("clicked " + tabs1.position.bar + "." + tabs1.position.beat);',
                        "positionChanged": 'note("at " + tabs1.position.bar + "." + tabs1.position.beat);',
                        "barChanged": 'note("bar " + tabs1.position.bar);',
                        "selectionChanged": 'note("selected " + JSON.stringify(tabs1.selection));',
                        "started": 'note("started");', "paused": 'note("paused");', "stopped": 'note("stopped");',
                        "finished": 'note("finished");', "loopPassed": 'note("round " + tabs1.loopCount);',
                        "trackSwitched": 'note("switched " + tabs1.tracks);'}},
        ],
    }],
}
with open(os.path.join(d, "tabplayer.w95proj"), "w") as f:
    json.dump(project, f, indent=1)
