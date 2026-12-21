#!/usr/bin/env python3
"""Writes stereo.w95proj in DIR for tests/studio/stereo.js (PLAN 11e of
Vinyl Ripper): a muted MediaPlayer with a Stereo Meter Visualizer of it,
and a Waveform of a file with the player's playhead.

    stereo-project.py DIR
"""
import json, os, sys

d = sys.argv[1]
project = {
    "format": 1,
    "app": {"name": "stereotest", "title": "Stereo Test", "version": "1.0", "startForm": "Main"},
    "database": {"driver": "sqlite", "file": "stereotest.db"},
    "tables": [],
    "forms": [{
        "name": "Main", "width": 640, "height": 300, "props": {"title": "Stereo"},
        "code": {"general": "property var said: []\nfunction note(s) { said.push(s); console.log(\"T \" + s); }"},
        "controls": [
            {"type": "MediaPlayer", "name": "player1", "x": 8, "y": 8, "width": 300, "height": 60,
             "props": {"muted": True, "embed": False}},
            {"type": "Visualizer", "name": "vis1", "x": 316, "y": 8, "width": 200, "height": 30,
             "props": {"player": "player1", "style": "Stereo Meter"}},
            {"type": "Waveform", "name": "wave1", "x": 8, "y": 80, "width": 600, "height": 120,
             "props": {"player": "player1"},
             "events": {"loaded": "note(\"loaded \" + wave1.soundLength + \" \" + wave1.errorString);"}},
        ],
    }],
}
with open(os.path.join(d, "stereo.w95proj"), "w") as f:
    json.dump(project, f, indent=1)
