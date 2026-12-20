#!/usr/bin/env python3
"""Writes recorder.w95proj in DIR for tests/studio/recorder.js: a form with
a Recorder, a Waveform drawing it as it records, a Waveform of a file, a
MediaPlayer (muted) for the playhead, and a Visualizer showing the Recorder.
Its events print `[app] T ...` lines that recorder.js looks for.

    recorder-project.py DIR
"""
import json, os, sys

d = sys.argv[1]
log = 'console.log("T " + %s);'
project = {
    "format": 1,
    "app": {"name": "recordertest", "title": "Recorder Test", "version": "1.0", "startForm": "Main"},
    "database": {"driver": "sqlite", "file": "recordertest.db"},
    "tables": [],
    "forms": [{
        "name": "Main", "width": 640, "height": 420, "props": {"title": "Recorder"},
        "code": {"general": "property var said: []\nfunction note(s) { said.push(s); console.log(\"T \" + s); }"},
        "controls": [
            {"type": "Recorder", "name": "recorder1", "x": 8, "y": 8, "width": 300, "height": 40,
             "props": {"silenceLevel": -50, "silenceSeconds": 2, "silenceAfter": 20000},
             "events": {"started": "note(\"started\");", "paused": "note(\"paused\");",
                        "stopped": "note(\"stopped \" + recorder1.elapsed);",
                        "silence": "note(\"silence at \" + recorder1.elapsed);\nrecorder1.stop();",
                        "failed": "note(\"failed \" + recorder1.errorString);"}},
            {"type": "Waveform", "name": "liveWave", "x": 8, "y": 56, "width": 600, "height": 100,
             "props": {"recorder": "recorder1", "length": 30000}},
            {"type": "Waveform", "name": "fileWave", "x": 8, "y": 164, "width": 600, "height": 120,
             "props": {"player": "player1"},
             "events": {"loaded": "note(\"loaded \" + fileWave.soundLength);",
                        "markersChanged": "note(\"markers \" + fileWave.markers.length);"}},
            {"type": "MediaPlayer", "name": "player1", "x": 8, "y": 292, "width": 200, "height": 100,
             "props": {"muted": True, "embed": False}},
            {"type": "Visualizer", "name": "vis1", "x": 220, "y": 292, "width": 200, "height": 60,
             "props": {"player": "recorder1"}},
        ],
    }],
}
with open(os.path.join(d, "recorder.w95proj"), "w") as f:
    json.dump(project, f, indent=1)
