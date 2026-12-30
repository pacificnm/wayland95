#!/usr/bin/env python3
"""Makes morelements.w95proj in DIR (a NumberBox, a TreeView of a table, one
of code's nodes, and a StatusBar) and morelements.test.js, which uses them as
a person would.

    morelements.py DIR
"""
import json, os, sys
def el(t, n, x, y, w, h, **props):
    events = props.pop("events", {})
    return {"type": t, "name": n, "x": x, "y": y, "width": w, "height": h, "props": props, "events": events}
load = r'''
[["Queen", "Jazz", 2, "Bicycle Race"], ["Queen", "Jazz", 1, "Mustapha"], ["Queen", "", 1, "Loose"], ["ABBA", "Arrival", 10, "Tiger"], ["ABBA", "Arrival", 9, "Money"]].forEach(function (s) {
    Db.insert("Songs", { Artist: s[0], Album: s[1], Track: s[2], Title: s[3], Price: 1234.5 });
});
folders.nodes = [{ text: "Home", icon: "home", folder: "/home", lazy: true }, { text: "Empty", lazy: true }];
'''
p = {"format": 1, "app": {"name": "morelements", "title": "More", "version": "1.0", "startForm": "Main"},
     "database": {"driver": "sqlite", "file": "morelements.db"},
     "tables": [{"name": "Songs", "fields": [{"name": "Artist", "type": "text"}, {"name": "Album", "type": "text"}, {"name": "Track", "type": "integer"},
                                              {"name": "Title", "type": "text"}, {"name": "Price", "type": "decimal"}]}],
     "forms": [{"name": "Main", "width": 440, "height": 262, "props": {"title": "Music", "table": "Songs"}, "code": {"load": load}, "controls": [
        el("TreeView", "songs", 8, 8, 200, 160, table="Songs", groupBy=["Artist", "Album"], labelField="Title", orderBy="Track",
           levelIcons=["people", "book", "music"], openLevels=1, anchorDown="Stretch",
           events={"changed": 'console.log("T chose " + songs.path.join(" > ") + (songs.record ? " #" + songs.record.Track : ""));'}),
        el("TreeView", "folders", 216, 8, 200, 80, events={"opening": 'console.log("T opening " + folders.openedNode.text); if (folders.openedNode.folder) folders.setChildren(folders.openedNode, [{ text: "jaimie", n: 7 }, { text: "guest" }]);'}),
        el("TreeView", "typed", 216, 92, 200, 76, items=["Fruit", "  Apple", "    Cox", "  Pear", "Nuts"]),
        el("NumberBox", "rate", 8, 180, 100, 21, value=320, min=32, max=320, step=32, suffix="kbps", events={"changed": 'console.log("T rate " + rate.value);'}),
        el("NumberBox", "price", 116, 180, 100, 21, field="Price", decimals=2, thousands=True, max=99999),
        el("NumberBox", "offset", 224, 180, 100, 21, value=-1.5, min=-5, max=5, step=0.1, decimals=1),
        el("StatusBar", "bar", 0, 240, 440, 22, panels=["Ready", "0 songs:100", "12:30:60"], events={"clicked": 'console.log("T panel " + bar.panel);'})]}]}
json.dump(p, open(os.path.join(sys.argv[1], "morelements.w95proj"), "w"), indent=1)
open(os.path.join(sys.argv[1], "morelements.test.js"), "w").write(r'''
var f = Test.form("Main"), e = function (n) { return Test.element(f, n); };
var shown = function (n) { return e(n).rows.map(function (r) { return new Array(r.depth + 1).join(".") + r.node.text + (r.more ? (r.open ? "-" : "+") : ""); }).join(" "); };
// --- TreeView: a table's
Test.equal(shown("songs"), "ABBA- .Arrival+ Queen- .(none)+ .Jazz+", "the table's artists open, their albums closed, in order");
Test.pick(f, "songs", ["Queen", "Jazz", "Bicycle Race"]);
Test.equal(shown("songs"), "ABBA- .Arrival+ Queen- .(none)+ .Jazz- ..Mustapha ..Bicycle Race", "choosing a song opens its album, in Track order");
Test.equal(e("songs").record.Title, "Bicycle Race", "its record");
Db.insert("Songs", { Artist: "Queen", Album: "Jazz", Track: 3, Title: "Fun It" });
Test.check(/Fun It$/.test(shown("songs")), "a new record is there at once");
Test.equal(e("songs").path.join(" > "), "Queen > Jazz > Bicycle Race", "and the chosen one still is");
e("songs").collapse(["Queen"]);
Test.equal(e("songs").text, "Queen", "closing what it's in chooses that instead");
e("songs").expandAll(); Test.equal(e("songs").count, 11, "expandAll");
e("songs").collapseAll(); Test.equal(shown("songs"), "ABBA+ Queen+", "collapseAll");
Test.check(!e("songs").select("Nobody"), "select: false when there isn't one");
// --- code's, read as it's opened
Test.equal(shown("folders"), "Home+ Empty+", "lazy nodes have a +");
Test.doubleClick(f, "folders", "Home");
Test.equal(shown("folders"), "Home- .jaimie .guest Empty+", "opened: opening's code gave its nodes");
Test.pick(f, "folders", "jaimie");
Test.equal(e("folders").selected.n, 7, "selected has all that code gave it");
Test.equal(e("typed").count, 2, "typed nodes, closed");
Test.pick(f, "typed", "Cox");
Test.equal(shown("typed"), "Fruit- .Apple- ..Cox .Pear Nuts", "typed ones, by their spaces");
// --- NumberBox
Test.equal(e("rate").text, "320", "a number");
e("rate").stepBy(-1); Test.equal(e("rate").value, 288, "an arrow: a Step less");
e("rate").stepBy(-10); Test.equal(e("rate").value, 32, "and no less than Min");
Test.type(f, "rate", "999"); Test.equal(e("rate").value, 320, "a number typed that's over Max");
Test.equal([e("price").text, e("price").blank].join(), ",true", "an empty field: blank");
Test.type(f, "price", "1,234.567"); Test.equal([f.record.Price, e("price").text].join(" "), "1234.57 1,234.57", "typed with a comma, in the record");
Test.type(f, "price", ""); Test.equal([f.record.Price, e("price").blank].join(), ",true", "emptied: the field is empty");
Test.equal(e("offset").text, "-1.5", "a decimal less than 0");
for (var i = 0; i < 15; ++i) e("offset").stepBy(1);
Test.equal([e("offset").value, e("offset").text].join(" "), "0 0.0", "fifteen steps of 0.1 are exactly 0");
// --- StatusBar
Test.equal([e("bar").text, e("bar").textOf(1), e("bar").textOf(2)].join("|"), "Ready|0 songs|12:30", "its panels");
e("bar").setText(1, "6 songs: more"); e("bar").text = "Done";
Test.equal([e("bar").textOf(0), e("bar").textOf(1)].join("|"), "Done|6 songs: more", "said by code");
Test.click(f, "bar", 2);
f.reset(); Test.equal(e("bar").text, "Ready", "form.reset()");
f.width = 540; f.height = 300;
Test.wait(300, function () { Test.equal([e("bar").x, e("bar").y, e("bar").width, e("bar").height, e("songs").height].join(","), "0,278,540,22,198", "at the bottom of a bigger form, as wide"); });
''')
