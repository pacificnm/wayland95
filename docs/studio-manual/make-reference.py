#!/usr/bin/env python3
# Writes reference.md, the manual's Reference chapter, from what the Studio
# itself knows: the elements and their properties (apps/studio/runtime/
# elements.json) and what code can use (apps/studio/codeassist.js, the code
# window's completion lists), so it's never behind them. The Test helpers
# are listed here (TEST, below), as the runner has them.
#
#   python3 docs/studio-manual/make-reference.py            write reference.md
#   python3 docs/studio-manual/make-reference.py --check    say whether it's up to date (tests/studio/run.sh)
import json, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(HERE, "reference.md")

# ------------------------------------------------------------ codeassist.js
def js_lists(path):
    """{ NAME: [ {name, kind, args, hint} ] } and TYPES { Type: [...] } from codeassist.js"""
    src = open(path, encoding="utf-8").read()

    def strings_at(i):
        """the string arguments of fn(...)/prop(...) starting at src[i] (just after the '(')"""
        out = []
        while True:
            while src[i] in " \n\t,":
                i += 1
            if src[i] == ")":
                return out, i + 1
            assert src[i] == '"', src[i:i + 40]
            j = i + 1
            while src[j] != '"':
                j += 2 if src[j] == "\\" else 1
            out.append(json.loads(src[i:j + 1]))
            i = j + 1

    def items(text_start, text_end):
        res = []
        for m in re.finditer(r'\b(fn|prop)\(', src[text_start:text_end]):
            args, _ = strings_at(text_start + m.end())
            if m.group(1) == "fn":
                res.append({"name": args[0], "kind": "function", "args": args[1], "hint": args[2]})
            else:
                res.append({"name": args[0], "kind": "property", "args": "", "hint": args[1]})
        return res

    def closing(i):
        """where the list or object that opened just before src[i] closes"""
        depth = 1
        while depth:
            c = src[i]
            if c == '"':
                i += 1
                while src[i] != '"':
                    i += 2 if src[i] == "\\" else 1
            elif c in "[{(":
                depth += 1
            elif c in "]})":
                depth -= 1
            i += 1
        return i - 1

    lists = {}
    for m in re.finditer(r'^var (\w+) = \[', src, re.M):
        lists[m.group(1)] = items(m.end(), closing(m.end()))
    m = re.search(r'^var TYPES = \{', src, re.M)
    end = closing(m.end())
    body = src[m.end():end]
    types = {}
    starts = [(t.group(1), m.end() + t.start(), m.end() + t.end()) for t in re.finditer(r'^    (\w+): \[', body, re.M)]
    for k, (name, s, e) in enumerate(starts):
        stop = starts[k + 1][1] if k + 1 < len(starts) else end
        types[name] = items(e, stop)
    return lists, types


# ------------------------------------------------------------ the Test helpers (apps/studio/runner/main.cpp)
TEST = [
    ("Test.form(name)", "An open form (it has to be open: the start form is, after it loads)."),
    ("Test.open(name, args)", "Open a form, as App.openForm does, and give it back."),
    ("Test.element(form, name)", "One of a form's elements, by its Name."),
    ("Test.click(form, name, item)", "A click, as a person would: a Button, CheckBox, OptionButton, Label, Image or Visualizer; a Menu's or ToolBar's item by its Name (`item`); a DataGrid's row (from 0); a TabPlayer's bar (from 1); a Waveform at a time (`item`, ms). A StatusBar's panel (from 0). An element that isn't Visible or Enabled is an error."),
    ("Test.doubleClick(form, name, row)", "A DataGrid's or ListBox's row, or a TreeView's node (as Test.pick), double-clicked; a TabPlayer's bar (from 1): it plays from there."),
    ("Test.tabsAdvance(form, name, ms)", "A TabPlayer that's playing, `ms` later: a test makes no sound, and its time stands still between these."),
    ("Test.tunerFeed(form, name, sound, ms)", "Sound for a Tuner that's listening: a steady tone's Hz (0: silence) for `ms` (500), or an array of samples (-1 to 1, 44,100 a second)."),
    ("Test.type(form, name, text, enter)", "Type into a TextBox (or a DateTimePicker): what's there replaced; Enter after it if `enter`."),
    ("Test.pick(form, name, what)", "A ComboBox's or ListBox's item, or a TabControl's page (its index from 0, or its text); a Slider's or NumberBox's value; a TreeView's node (its text, or its path: [\"Queen\", \"Jazz\"])."),
    ("Test.tick(form, name)", "A Timer's timer event, now."),
    ("Test.answer(a)", "The next message box's answer: a button's text or index (else its first button)."),
    ("Test.choose(paths)", "The next file box's answer: a path, or a list of them (else it's cancelled)."),
    ("Test.messages()", "Every message box's text so far."),
    ("Test.lastMessage()", "The last message box's text (\"\" if none)."),
    ("Test.notificationAction(a)", "The last notification's button clicked (its text; \"\" the notification itself; null: closed)."),
    ("Test.trayChoose(what)", "The tray icon clicked (\"click\") or one of its menu's items chosen."),
    ("Test.mockApi(api, request, data, options)", "An API's answer from the test instead of its server: `Test.mockApi(\"shop\", \"GET /products/*\", [...])`; options `{ status, headers, delay }`. An API with mocks answers the rest with 501."),
    ("Test.mockHttp(request, data, options)", "The same for App.http and `App.downloadFile`, by the whole address or its path; `{ file: \"/path/cover.png\" }` as the data answers with that file's bytes (and its type)."),
    ("Test.systemInfo(changes)", "What `App.system.info` says in a test: a made-up healthy computer (a stereo USB interface, the libraries found), with these changes merged in: `Test.systemInfo({ libraries: { mp3lame: { found: false } } })`."),
    ("Test.recordFrom(wav, speed)", "The Recorders record from this WAV (a prepared side) instead of a device, `speed` times as fast as it plays (after its end: silence). A test run's Recorder has no device without it. `win95apprun --record-from WAV` does the same for a run."),
    ("Test.folder", "The test's own folder: real, made as it starts, deleted when it passes (kept when it fails, and said). Inside it `App.system.makeFolder` really makes folders; anywhere else a test only pretends."),
    ("Test.makeSide(name, options)", "A made-up side of a record, a WAV in `Test.folder` (`name`: a file's name): its path, for `Test.recordFrom` or `App.audio.analyze`. Options (ms, dBFS): `length` 26000, `rate` 44100, `bits` 16 or 24, `tracks` [[2000, 8000], [10000, 16000], [17200, 22000]], `dips` [[13000, 13400]], `peak` -6, `noise` -60, `clicks` [100, 9000], `mono`, `clip` (track indexes), `gain` (dB, -40: too quiet), `seed` 95; and, for `App.audio.levelReport` and the filters, `hum` ({ freq: 50 or 60, db: -50 }, dBFS RMS), `rumble` (a 10 Hz tone, dBFS RMS: -30), `dc` (an offset: 0.02). The same options, the same bytes."),
    ("Test.makeFile(name, bytes)", "A file of that many bytes in `Test.folder` (`name` may have folders: `\"album/01.mp3\"`), zeros and sparse, so a 5 GB one takes no room: its path, for `App.drives.copyFiles`. Again with another size changes it."),
    ("Test.fakeDrive(options)", "A made-up USB stick that `App.drives.list()` shows, mounted at a folder in `Test.folder` (`Test.folder/media/CAR USB`): its id. mount, unmount, eject (it leaves the list), format (emptied, its label set) and copyFiles (real files, FAT's rules kept) work on it; `free` is its size less what's in its folder. Options: `label` \"CAR USB\", `uuid`, `fsType` \"vfat\", `size` (1 GB), `mounted` (true), `vendor`, `model`, `connection` \"usb\", `speed` (bytes a second it's written at, to try Cancel; as fast as it can). A test run lists no real drives."),
    ("Test.unplug(id)", "A fake drive pulled out: it leaves the list, and `App.drives.watch`'s functions are called."),
    ("Test.plug(id)", "A fake drive plugged back in (mounted): back in the list, the watchers called."),
    ("Test.fakeCd(options)", "A made-up CD drive that `App.cd.drives()` shows, with a CD in it: `{ id, insert(cd), remove() }` (another CD put in, or the same with no `cd`; the CD taken out). Options: `tracks` (their lengths, ms; none: it's empty), `data` (a data track after them), `cdText`, `mcn`, `badSectors` ({ track: how many }), `unreadable` (tracks that fail), `speed` (times as fast as it plays, to try Cancel; as fast as it can), `vendor`, `model`. A track rips as a tone. A test run lists no real drives."),
    ("Test.unplugInput(name)", "One of a test run's made-up recording devices (\"Scarlett\", \"Built-in\") pulled out: a Recorder recording from it stops (the WAV so far kept, **failed** with `failure` \"unplugged\"), `start()` on it is false (\"noDevice\"), and it leaves `App.system.info`'s and the Recorders' lists; `App.system.watch`'s functions are called."),
    ("Test.plugInput(name)", "A made-up recording device plugged back in: back in the lists, the watchers called."),
    ("Test.calls()", "What was asked of the mocks: [{ api, method, path, query, body }]."),
    ("Test.check(ok, what)", "A check: passes if `ok` is true."),
    ("Test.equal(got, want, what)", "A check that two values are the same (compared as JSON)."),
    ("Test.log(value, ...)", "A line in what the test says."),
    ("Test.wait(ms, function () { })", "Wait (for a request, a Timer...), then go on in the function."),
    ("Test.done()", "The test is over (it also ends by itself when nothing's left to wait for)."),
    ("App.testHelpShown()", "The help pages App.showHelp (F1) would have shown."),
]

ACTIONS = [
    ("openForm", "Open a form (the item's Form), or bring it to the front."),
    ("closeForm", "Close this form."),
    ("newRecord", "A new record."),
    ("save", "Save the record."),
    ("deleteRecord", "Delete the record (asks first)."),
    ("first, previous, next, last", "Move between the records."),
    ("print", "The Print window for the form's first DataGrid (or TabPlayer) that's showing: grid1.print()."),
    ("fillFromClipboard", "Claude fills the record from the clipboard's text (form.fillFromText)."),
    ("showHelp", "The app's help (F1)."),
    ("quit", "Quit the program."),
]

KIND = {
    "string": "text", "text": "text, several lines", "int": "whole number", "real": "number", "bool": "True or False",
    "color": "colour", "font": "font name", "list": "list, one per line", "field": "a field of the table",
    "table": "a table", "form": "a form", "image": "picture", "menu": "menus (Menu Editor)", "toolbar": "buttons (Menu Editor)",
    "graph": "the Graph Editor", "timezone": "time zone", "media": "sound or video file", "icon": "icon (Icon chooser)",
}


def cell(s):
    return str(s).replace("|", "\\|").replace("\n", " ")


def kind_of(p):
    if p["type"] == "enum":
        return " / ".join(p.get("values", [])) or "a choice"
    if p["type"] == "element":
        return "a " + p.get("of", "element").replace("|", " or ") + "'s Name"
    return KIND.get(p["type"], p["type"])


def default_of(p):
    d = p.get("default", "")
    if isinstance(d, bool):
        return "True" if d else "False"
    if d in ("", None, [], {}):
        return ""
    if isinstance(d, (list, dict)):
        return ""
    return "`" + cell(d) + "`"


def props_table(props):
    out = ["| Property | In code | What it holds | Default |", "|---|---|---|---|"]
    for p in props:
        out.append("| %s | `%s` | %s | %s |" % (cell(p["label"]), p["name"], cell(kind_of(p)), default_of(p)))
    return out


def events_table(events):
    out = ["| Event | When |", "|---|---|"]
    for e in events:
        out.append("| %s | %s |" % (e["name"], cell(e.get("hint", ""))))
    return out


def members_table(prefix, items):
    out = ["| | |", "|---|---|"]
    for it in items:
        sig = prefix + it["name"] + (it["args"] if it["kind"] == "function" else "")
        out.append("| `%s` | %s |" % (cell(sig), cell(it["hint"])))
    return out


def anchor(title):
    a = re.sub(r"[^\w\- ]", "", title.lower()).strip().replace(" ", "-")
    return a


def main():
    reg = json.load(open(os.path.join(REPO, "apps/studio/runtime/elements.json"), encoding="utf-8"))
    lists, types = js_lists(os.path.join(REPO, "apps/studio/codeassist.js"))
    L = []
    w = L.append
    w("[Contents](index.md) | Previous: [Plans and Specs](plans.md) | Next: [Testing Your App](testing.md)")
    w("")
    w("# Reference")
    w("")
    w("Everything a form and its elements have, and everything code can use, in one place. The")
    w("chapters before this one explain them with examples; this is for looking things up. (It's")
    w("made from the Studio's own lists, the ones the Properties window and the code window's")
    w("completion use, so it's always complete.)")
    w("")
    w("In code, a property is written by its name *in code*: a Label's **WordWrap** is")
    w("`label1.wordWrap`. Set it to change it as the program runs: `label1.wordWrap = true`.")
    w("")
    sections = ["The form", "Properties every element has"] + [e["type"] for e in reg["elements"]] + \
        ["Menu and tool bar Actions", "App", "App.http", "App.ws", "App.calendar", "App.tray", "App.system", "App.audio", "App.image", "App.drives", "App.cd", "App.tabs", "App.ai", "Db", "AppDates",
         "Also in code", "Test (in a test)"]
    w("**On this page:** " + ", ".join("[%s](#%s)" % (s, anchor(s)) for s in sections) + ".")
    w("")

    # the form
    w("## The form")
    w("")
    L.extend(props_table(reg["form"]["props"]))
    w("")
    L.extend(events_table(reg["form"]["events"]))
    w("")
    w("In code, the form is `form`:")
    w("")
    L.extend(members_table("form.", lists["FORM"]))
    w("")

    # every element
    w("## Properties every element has")
    w("")
    w("Every element has a **Name** (what code calls it), **Left**, **Top**, **Width** and **Height**")
    w("(`x`, `y`, `width`, `height`), and these:")
    w("")
    L.extend(props_table(reg["common"]))
    w("")
    w("Elements that show text have the **appearance** properties, and elements that show a field")
    w("of the form's record have **DataField** (each element below says which it has):")
    w("")
    L.extend(props_table(reg["appearance"] + reg["data"]))
    w("")
    w("And in code:")
    w("")
    L.extend(members_table("element.", lists["ELEMENT"]))
    w("")

    for e in reg["elements"]:
        t = e["type"]
        w("## " + t)
        w("")
        sets = [s for s in e.get("sets", [])]
        extra = []
        if "appearance" in sets:
            extra.append("the appearance properties")
        if "data" in sets:
            extra.append("DataField")
        note = "New ones are named %s1, %s2 and so on." % (e.get("prefix", t.lower()), e.get("prefix", t.lower()))
        if e.get("dock"):
            note += " It sits across the top of the form."
        if extra:
            note += " It has " + " and ".join(extra) + " too."
        if e.get("label") and e["label"] != t:
            note += " (The Toolbox calls it %s.)" % e["label"]
        w(note)
        w("")
        if e.get("props"):
            L.extend(props_table(e["props"]))
            w("")
        if e.get("events"):
            L.extend(events_table(e["events"]))
            w("")
        if types.get(t):
            w("In code:")
            w("")
            L.extend(members_table(e.get("prefix", t.lower()) + "1.", types[t]))
            w("")

    w("## Menu and tool bar Actions")
    w("")
    w("A menu item or a tool button can do one of these when it's chosen, with no code (the Menu")
    w("Editor's **Action**), before its `itemClicked` event. Code can do the same with")
    w("`form.runAction(\"openForm\", \"Orders\")`.")
    w("")
    w("| Action | What it does |")
    w("|---|---|")
    for a, d in ACTIONS:
        w("| `%s` | %s |" % (a, d))
    w("")

    for title, key, prefix in [("App", "APP", "App."), ("App.http", "HTTP", "App.http."), ("App.ws", "WS", "App.ws."),
                               ("App.calendar", "CALENDAR", "App.calendar."), ("App.tray", "TRAY", "App.tray."),
                               ("App.system", "SYSTEM", "App.system."), ("App.audio", "AUDIO", "App.audio."),
                               ("App.image", "IMAGE", "App.image."), ("App.drives", "DRIVES", "App.drives."), ("App.cd", "CD", "App.cd."), ("App.tabs", "TABS", "App.tabs."),
                               ("App.ai", "AI", "App.ai."), ("Db", "DB", "Db."), ("AppDates", "DATES", "AppDates.")]:
        w("## " + title)
        w("")
        L.extend(members_table(prefix, lists[key]))
        w("")

    w("## Also in code")
    w("")
    L.extend(members_table("", [g for g in lists["GLOBALS"] if g.get("kind") in ("function", "property")]))
    L.extend(members_table("console.", lists["CONSOLE"])[2:])
    L.extend(members_table("Math.", lists["MATH"])[2:])
    L.extend(members_table("JSON.", lists["JSON_"])[2:])
    w("")
    w("Text (`\"...\".`) and lists (`[...].`) have the usual JavaScript functions:")
    w(", ".join("`%s`" % i["name"] for i in lists["STRING"]) + "; " + ", ".join("`%s`" % i["name"] for i in lists["ARRAY"]) + ".")
    w("")

    w("## Test (in a test)")
    w("")
    w("A test (see [Testing Your App](testing.md)) has `App`, `Db` and the forms, and `Test`:")
    w("")
    w("| | |")
    w("|---|---|")
    for sig, d in TEST:
        w("| `%s` | %s |" % (cell(sig), cell(d)))
    w("")
    w("[Contents](index.md) | Previous: [Plans and Specs](plans.md) | Next: [Testing Your App](testing.md)")
    text = "\n".join(L) + "\n"
    if "--check" in sys.argv:
        now = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else ""
        if now != text:
            print("reference.md is out of date: python3 docs/studio-manual/make-reference.py")
            sys.exit(1)
        print("reference.md is up to date")
        return
    open(OUT, "w", encoding="utf-8").write(text)


main()
