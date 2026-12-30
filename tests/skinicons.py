#!/usr/bin/env python3
"""Has a skin with icons of its own every one the desktop uses?
(tests/run.sh skins runs this)

- every name the programs and the shell can ask Theme.icon() for has a
  drawing in each skin's icons/ (skins that have none are skipped)
- the drawings are plain ones: no scripts, no other files, no text
- a small/, 16/, ... drawing has a big one, and those for one size are up to date

Prints what's wrong; exits with how many. With --count, how many names there
are in each place instead; with --list, the names."""
import glob, os, re, sys
import xml.etree.ElementTree as ET

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.dont_write_bytecode = True
import fiticons

os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
wrong = 0
wanted = {}  # where -> [[names to try, in order], ...]


def bad(text):
    global wrong
    wrong += 1
    print(text)


def read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


# the icon components: what each may try for a kind, and the kinds it draws
# (its cases), with those drawn by "default:"
components = {
    "qml/Win95Shell/MenuIcon.qml": (["{}"], ["folder"]),
    "apps/control/AppletIcon.qml": (["{}"], ["system"]),
    "apps/control/HardwareIcon.qml": (["hw-{}", "{}"], ["system"]),
    "apps/control/BluetoothDeviceIcon.qml": (["bt-{}", "{}"], ["other"]),
    "apps/control/PrinterIcon.qml": (["printer-{}", "printer"], ["printer", "add"]),
    "apps/control/FontIcon.qml": (["font-{}", "font"], ["truetype", "opentype", "other"]),
    "apps/disks/DriveIcon.qml": (["{}"], ["hdd"]),
    "apps/email/MailIcon.qml": (["mail-{}", "{}"], ["folder"]),
    "apps/netmanager/DeviceIcon.qml": (["device-{}", "{}"], ["other"]),
    "apps/repos/RepoIcon.qml": (["repo-{}", "repo"], ["repo"]),
    "apps/web/WebIcon.qml": (["web-{}", "{}"], ["page"]),
    "apps/archive/ArchiveIcon.qml": (["archive-{0}", "{0}", "file-{0}"], ["file"]),
}
for path, (tries, more) in components.items():
    kinds = set(more) | set(re.findall(r'case "([^"]+)":', read(path)))
    wanted[path] = [[t.format(k) for t in tries] for k in sorted(kinds)]
for path in ("apps/athenaeum/AthenaeumIcon.qml", "apps/photos/PhotoIcon.qml"):
    own = re.search(r"var own: \[(.*?)\]", read(path), re.S).group(1)
    wanted[path] = [[n] for n in re.findall(r'"([^"]+)"', own)]
names = re.search(r"var names: \[(.*?)\]", read("apps/common/Icon95.qml"), re.S).group(1)
wanted["apps/common/Icon95.qml"] = [[n] for n in re.findall(r'"([^"]+)"', names)]
kinds = re.findall(r"^//   ([a-z ]+?)(?:  +.*)?$", read("apps/common/FileIcon95.qml").split("//   FileIcon95")[0], re.M)
wanted["apps/common/FileIcon95.qml"] = [["file-" + k, k] for k in " ".join(kinds).split()]
wanted["apps/studio/runtime/elements.json"] = [["el-" + t.lower()] for t in
    ["Pointer", "Other"] + re.findall(r'"type": "(\w+)",(?: "label": "[^"]*",)?\s*"component"', read("apps/studio/runtime/elements.json"))]
wanted["the network icon"] = [["net-wired"], ["net-wired-off"], ["net-wired-limited"], ["net-wired-connecting"],
    ["net-wifi-off"], ["net-wifi-limited"], ["net-wifi-connecting"]] + [["net-wifi-%d" % i] for i in range(5)]
wanted["the battery icon"] = [["battery-charging"], ["battery-low"]] + [["battery-%d" % i] for i in range(1, 5)]
wanted["the desktop"] = [["computer"], ["network"], ["bin"], ["bin-full"], ["terminal"]]
wanted["message boxes"] = [["info"], ["warning"], ["error"], ["question"]]
wanted["the capture tool"] = [["capture-screen"], ["capture-window"], ["capture-region"]]
wanted["the chart's drawing tools"] = [["tool-" + k] for k in ("cursor", "trend", "ray", "hline", "fib", "rect")]

theme = read("apps/common/Theme.qml")
wanted["the controls' marks"] = [["mark-" + n] for n in sorted(set(re.findall(r'"[^"]+": "([a-z]+)"', theme.split("markNames")[1].split("})")[0])))] + [["mark-play"]]
wanted["Solitaire"] = [["suit-" + s] for s in ("clubs", "diamonds", "hearts", "spades")] + [["card-" + c] for c in ("jack", "queen", "king")]
wanted["Mines"] = [["mine-" + k] for k in re.findall(r'case "([a-z]+)":', read("apps/games/mines/Glyph.qml"))]

# everywhere else a name is written out: Theme.icon([...]), and the
# toolbar buttons' `icon:` beside their `glyph:`
dynamic = re.compile(r'"[a-z-]*-" \+')
for path in sorted(glob.glob("apps/**/*.qml", recursive=True) + glob.glob("qml/**/*.qml", recursive=True)):
    text = read(path)
    found = set(re.findall(r'glyph: "[^"]*"; icon: "([^"]+)"', text))
    for args in re.findall(r"Theme\.icon\((\[.*?\]), [\w.]+\)", text):
        if dynamic.search(args) or re.search(r"\b(kind|name|type|icon)\b(?! ===)", args):
            continue
        # (what's compared with isn't a name)
        found |= set(re.findall(r'"([a-z][a-zA-Z0-9-]*)"', re.sub(r'[!=]== "[^"]*"', "", args)))
    if found:
        wanted.setdefault(path, []).extend([n] for n in sorted(found))

if "--count" in sys.argv:
    for where, names in wanted.items():
        print("%4d  %s" % (len(names), where))
    print("%4d  in all" % sum(map(len, wanted.values())))
    sys.exit()

for skin in sorted(glob.glob("skins/*/icons")):
    have = {os.path.basename(f)[:-4] for f in glob.glob(skin + "/*.svg")}
    used = set()
    for where, names in wanted.items():
        for tries in names:
            hit = next((n for n in tries if n in have), None)
            if hit is None:
                bad("%s has no icon for %s (%s)" % (skin, " or ".join(tries), where))
            used.add(hit)
    if "--list" in sys.argv:
        print("\n".join(sorted(used - {None})))
    for name in sorted(have - used):
        bad("%s/%s.svg is used nowhere" % (skin, name))
    for path in sorted(glob.glob(skin + "/**/*.svg", recursive=True)):
        try:
            root = ET.parse(path).getroot()
        except ET.ParseError as e:
            bad("%s: %s" % (path, e))
            continue
        for node in root.iter():
            tag = node.tag.split("}")[-1]
            if tag not in ("svg", "g", "path", "mask", "rect", "defs", "linearGradient", "stop"):
                bad("%s: <%s>" % (path, tag))
            if any("href" in a or a.startswith("on") for a in node.attrib):
                bad("%s: a link or script" % path)
        if re.search(r"/(small|\d+)/", path) and os.path.basename(path)[:-4] not in have:
            bad("%s has no big one" % path)
    # those for one size (tests/fiticons.py): all of them, as made from the others
    for size in [n for n in fiticons.SIZES if os.path.isdir("%s/%d" % (skin, n))]:
        for path in sorted(glob.glob(skin + "/*.svg")):
            name = os.path.basename(path)
            fit = None if name.startswith(fiticons.OTHER_SIZES) else fiticons.fitted(read(fiticons.source(path, size)), size)
            if fit is None:
                continue
            made = "%s/%d/%s" % (skin, size, name)
            if not os.path.exists(made):
                bad("%s is missing: run tests/fiticons.py" % made)
            elif "by hand" not in read(made) and read(made) != fit:
                bad("%s isn't what %s gives: run tests/fiticons.py" % (made, name))
            elif ET.parse(made).getroot().get("viewBox") != "0 0 %d %d" % (size, size):
                bad("%s isn't on a grid of %d" % (made, size))
sys.exit(min(wrong, 99))
