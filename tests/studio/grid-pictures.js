// tests/studio/run.sh: a DataGrid's icon and picture cells, an icon from
// cellStyle before a cell's text, and RowHeight
["Ann", "Bob"].forEach(function (n) {
    var r = Db.insert("Contacts", { Name: n, Notes: "/tmp/" + n + ".png" });
    if (!r.ok) throw new Error(JSON.stringify(r.errors));
});
var g = Test.element("Main", "grid");
g.columns = ["Name", "Kind:24:icon", "Notes:48:image", "=Flag:icon"];
g.computed = { Flag: function (r) { return r.Name === "Ann" ? "ok" : "error"; } };
g.table = "Contacts";
function col(name) { return g.shownFields[g.fieldIndex(name)]; }

Test.equal(g.shownFields.map(function (f) { return f.look.kind; }), ["", "icon", "image", "icon"], "Columns: \"Kind:24:icon\", \"Notes:48:image\", and a calculated \"=Flag:icon\"");
Test.equal([g.cellText("star", col("Kind")), g.cellText(null, col("Notes"))], ["star", ""], "an icon's or a picture's cell holds its name or path (for filters and sorting)");
Test.equal(g.rows.map(function (r) { return r.Flag; }), ["ok", "error"], "a calculated icon column: the icon's name worked out from the record");

// what a picture can be
Test.equal([g.pictureUrl("/srv/covers/a b.jpg"), g.pictureUrl("https://example.com/a.png"), g.pictureUrl("file:///tmp/x.png"),
            g.pictureUrl("data:image/png;base64,AAAA"), g.pictureUrl(""), g.pictureUrl(null), g.pictureUrl("not a picture")],
           ["file:///srv/covers/a%20b.jpg", "https://example.com/a.png", "file:///tmp/x.png", "data:image/png;base64,AAAA", "", "", ""],
           "a picture: a path, a web address, a file: or data: URL (nothing for what isn't one)");
Test.check(g.pictureUrl("~/Pictures/a.png").indexOf("file:///") === 0 && /\/Pictures\/a\.png$/.test(g.pictureUrl("~/Pictures/a.png"))
           && g.pictureUrl("~/Pictures/a.png").indexOf("~") < 0, "~/: the home folder (" + g.pictureUrl("~/Pictures/a.png") + ")");
var b64 = "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQGAhKmMIQAAAABJRU5ErkJggg==";
Test.equal(g.pictureUrl(b64), "data:image/png;base64," + b64, "plain base64 kept in the record: a picture too");

// an icon before a cell's text, by rule; RowHeight
g.cellStyle = function (field, value, r) { return field === "Name" && r.Name === "Bob" ? { icon: "warning", foreColor: "#c00000" } : null; };
g.rowStyle = function (r) { return r.Name === "Ann" ? { icon: "star" } : null; };
Test.equal([g.styleOf(col("Name"), "Bob", g.rows[1]).icon, g.styleOf(col("Name"), "Ann", g.rows[0]).icon], ["warning", "star"],
           "cellStyle and rowStyle can give an icon before the text");
var lineHeight = g.cellHeight;
Test.equal([g.rowHeight, g.iconSize], [0, 16], "RowHeight 0: a line of text's height, 16-pixel icons");
g.rowHeight = 40;
Test.equal([g.cellHeight, g.iconSize, g.headerHeight === lineHeight + 2], [40, 32, true], "RowHeight 40: taller rows and 32-pixel icons; the headings as they were");
g.fitColumn("Kind");
Test.check(g.columnWidth("Kind") >= 44 && g.columnWidth("Kind") < 80, "fitting an icon column: an icon's width, or its heading's (" + g.columnWidth("Kind") + ")");
g.fitColumn("Notes");
Test.check(g.columnWidth("Notes") >= 57, "fitting a picture column: a picture's width at this height (" + g.columnWidth("Notes") + ")");
Test.done();
