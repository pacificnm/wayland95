#!/usr/bin/env python3
"""Writes tuner.w95proj in DIR for tests/studio/tuner.js: a form with a Tuner,
its events kept in the form's `said` list.

    tuner-project.py DIR
"""
import json, os, sys

project = {
    "format": 1,
    "app": {"name": "tunertest", "title": "Tuner Test", "version": "1.0", "startForm": "Main"},
    "database": {"driver": "sqlite", "file": "tunertest.db"},
    "tables": [],
    "forms": [{
        "name": "Main", "width": 400, "height": 240, "props": {"title": "Tuner"},
        "code": {"general": "property var said: []\nproperty int readings: 0\nfunction tell(s) { said.push(s); }"},
        "controls": [
            {"type": "Tuner", "name": "tuner1", "x": 8, "y": 8, "width": 320, "height": 160, "props": {},
             "events": {"pitchChanged": "readings += 1;",
                        "inTuneChanged": 'tell("in tune " + tuner1.inTune);',
                        "failed": 'tell("failed " + tuner1.failure);'}},
        ],
    }],
}
with open(os.path.join(sys.argv[1], "tuner.w95proj"), "w") as f:
    json.dump(project, f, indent=1)
