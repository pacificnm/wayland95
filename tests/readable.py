#!/usr/bin/env python3
"""Can text be read in every skin? (tests/run.sh skins runs this)

- a skin's colors for text stand out enough from what they're drawn on
- no Text in the programs or the shell leaves its color out (it would be
  black, also on a dark skin): Theme.ink, or another of Theme's

Prints what's wrong; exits with how many."""
import configparser, glob, os, re, sys

os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
wrong = 0


def bad(text):
    global wrong
    wrong += 1
    print(text)


def luminance(color):
    part = [int(color[-6:][i:i + 2], 16) / 255 for i in (0, 2, 4)]
    part = [v / 12.92 if v <= 0.03928 else ((v + 0.055) / 1.055) ** 2.4 for v in part]
    return 0.2126 * part[0] + 0.7152 * part[1] + 0.0722 * part[2]


def contrast(a, b):
    a, b = sorted((luminance(a), luminance(b)))
    return (b + 0.05) / (a + 0.05)


PAIRS = [("ink", "face"), ("ink", "window"), ("windowText", "window"), ("windowText", "face"), ("menuText", "menu"),
         ("selectionText", "selection"), ("activeTitleText", "activeTitle"), ("activeTitleText", "activeTitle2"),
         ("inactiveTitleText", "inactiveTitle"), ("accentText", "face"), ("warningText", "face"),
         ("shadow", "face"), ("shadow", "window")]  # (shadow: notes and labels less important)
for path in sorted(glob.glob("skins/*/skin.ini")):
    ini = configparser.ConfigParser(comment_prefixes=(";",), interpolation=None)
    ini.optionxform = str
    ini.read(path)
    if not ini.has_section("Colors"):
        continue
    c = ini["Colors"]
    for text, back, least in [(*p, 4.5) for p in PAIRS] + [("disabledText", "face", 3), ("disabledText", "window", 3)]:
        if text in c and back in c and contrast(c[text], c[back]) < least:
            bad(f"{path}: {text} on {back} is {contrast(c[text], c[back]):.1f} to 1, less than {least}")

for path in sorted(p for d in ("apps", "qml", "shell") for p in glob.glob(d + "/**/*.qml", recursive=True)):
    source = open(path, encoding="utf-8").read()
    # (comments blanked, so that "// Text { ... }" in one doesn't count)
    source = re.sub(r"(?m)(^|\s)//.*$", lambda m: re.sub(r"\S", " ", m.group()), source)
    for m in re.finditer(r"(?<![\w.])(?:Text|TextInput|TextEdit)\s*\{", source):
        i, depth, own = m.end(), 1, ""
        while depth and i < len(source):
            ch = source[i]
            depth += (ch == "{") - (ch == "}")
            if depth == 1:
                own += ";" if ch == "}" else ch
            i += 1
        if own.strip("; \n") and not re.search(r"(^|[\s;])color\s*:", own):
            bad(f"{path}:{source.count(chr(10), 0, m.start()) + 1}: a Text without a color")
sys.exit(min(wrong, 99))
