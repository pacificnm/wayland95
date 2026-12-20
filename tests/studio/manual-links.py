#!/usr/bin/env python3
# tests/studio/run.sh: the Studio manual's links all lead somewhere: each
# page and picture is there, and each #anchor is one of the page's headings
# (as the Markdown Reader finds them: GitHub's way)
import glob, os, re, sys

D = sys.argv[1]
def slug(t):
    t = re.sub(r"[`*_]", lambda m: m.group(0) if m.group(0) == "_" else "", t.strip().lower())
    return "".join(c if (c.isalnum() or c in "_-") else "-" if c == " " else "" for c in t)
heads = {}
for f in glob.glob(os.path.join(D, "*.md")):
    text = re.sub(r"```.*?```", "", open(f, encoding="utf-8").read(), flags=re.S)
    heads[os.path.basename(f)] = {slug(h) for h in re.findall(r"^#{1,6}\s+(.+?)\s*$", text, re.M)}
bad = []
for f in sorted(glob.glob(os.path.join(D, "*.md"))):
    name = os.path.basename(f)
    text = re.sub(r"```.*?```", "", open(f, encoding="utf-8").read(), flags=re.S)
    text = re.sub(r"`[^`\n]*`", "", text)
    for target in re.findall(r"\]\(([^)\s]+)\)", text):
        if re.match(r"^[a-z]+:", target):
            continue
        page, _, anchor = target.partition("#")
        page = page or name
        if not os.path.exists(os.path.join(D, page)):
            bad.append("%s: %s isn't there" % (name, target))
        elif anchor and page.endswith(".md") and anchor not in heads.get(page, set()):
            bad.append("%s: %s, no such heading" % (name, target))
print("\n".join(bad) if bad else "ok")
sys.exit(1 if bad else 0)
