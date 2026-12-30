import QtQuick
import QtQuick.Window
import Win95Ui
import "anchors.js" as Anchors

// A form: one window of an app made in Wayland Studio. The compiler writes
// one of these for each form, with the form's elements inside and its
// event code as handlers.
//
// With a DataTable the form holds one record of that table at a time:
// `record` (field -> value), which the elements with a DataField show and
// edit. save() sends it through the table's validation; what fails lands
// in `errors` (field -> message), which marks those elements and, with
// ShowErrors, is listed in a message box.
//
//   form.newRecord()          an empty record (the fields' defaults)
//   form.reset()              the form as it opened: a new record, and the
//                             elements without a DataField as they were designed
//   form.loadRecord(id)       show a record
//   form.save()               insert or update; false if it was refused
//   form.deleteRecord()       delete the record that's showing
//   form.first() previous() next() last()
//   form.setField("Name", v)  form.record.Name
//   form.msgBox("text", "title", "question", ["Yes", "No"], function (i) {})
//   form.close()
//   form.elements()  form.element("textBox1")   the elements, by Name
//   form.runAction("openForm", "Orders")   what a menu item's or tool
//   form.runAction("showHelp", "paying-a-bill")  (no page: the first)
//                             button's Action does (see runAction)
//   form.fillFromText(text, function (r) {})   Claude reads the text (an email,
//                             a signature, notes) and fills the record's fields
//                             from it: { ok, filled: ["Name", ...], error }; not saved
Window {
    id: form

    property string formName: ""
    property string backColor: ""
    property string picture: ""
    property string table: ""
    property bool resizable: true
    property bool showErrors: true
    // the smallest it can be made (0: 120 x 60, or as it was designed if it isn't resizable)
    property int minWidth: 0
    property int minHeight: 0

    // (the runner's: the database and the app)
    property var db: Db
    property var app: App
    // what App.openForm("Name", args) was given
    property var args: ({})

    property var record: ({})
    property var errors: ({})
    property var recordId: null
    property bool dirty: false
    readonly property bool isNew: recordId === null
    property alias popupMenu: popupMenu

    signal load()
    signal unload()
    signal current()
    signal saved()
    signal validationFailed()

    default property alias content: body.data

    visible: false
    color: backColor !== "" ? backColor : Theme.face
    minimumWidth: resizable ? (minWidth > 0 ? minWidth : 120) : width
    maximumWidth: resizable ? 16384 : width
    minimumHeight: resizable ? (minHeight > 0 ? minHeight : 60) : height
    maximumHeight: resizable ? 16384 : height

    // --- the record ------------------------------------------------------

    function fieldInfo(name) {
        return db && table !== "" ? db.fieldInfo(table, name) : ({});
    }

    function setField(name, value) {
        if (record[name] === value)
            return;
        var r = Object.assign({}, record);
        r[name] = value;
        record = r;
        dirty = true;
        if (errors[name]) {
            var e = Object.assign({}, errors);
            delete e[name];
            errors = e;
        }
    }

    // what Claude is asked for: each field the record has, empty (null) when the text doesn't say
    function fillSchema() {
        var props = {}, names = [], fields = db.tableInfo(table).fields || [];
        for (var i = 0; i < fields.length; ++i) {
            var f = fields[i], s;
            if (f.readOnly)
                continue;
            var what = f.label && f.label !== f.name ? f.label : f.name;
            switch (f.type) {
            case "integer": s = { type: ["integer", "null"] }; break;
            case "decimal": case "float": case "currency": s = { type: ["number", "null"] }; break;
            case "boolean": s = { type: ["boolean", "null"] }; break;
            case "date": s = { type: ["string", "null"], description: what + " (YYYY-MM-DD)" }; break;
            case "datetime": s = { type: ["string", "null"], description: what + " (YYYY-MM-DD HH:MM)" }; break;
            case "time": s = { type: ["string", "null"], description: what + " (HH:MM)" }; break;
            case "choice": s = { type: ["string", "null"], "enum": (f.choices || []).concat([null]) }; break;
            case "lookup":
                // (by its label: the id is found here)
                var labels = db.lookupChoices(f.lookupTable).map(function (c) { return c.label; });
                if (!labels.length || labels.length > 200)
                    continue;
                s = { type: ["string", "null"], "enum": labels.concat([null]) };
                break;
            case "picture": case "file": continue;
            default: s = { type: ["string", "null"] };
            }
            if (!s.description && what !== f.name)
                s.description = what;
            props[f.name] = s;
            names.push(f.name);
        }
        return { type: "object", properties: props, required: names, additionalProperties: false };
    }
    function fillFromText(text, fn) {
        var done = function (r) { if (typeof fn === "function") fn(r); return r; };
        if (!db || table === "" || !app.ai)
            return Promise.resolve(done({ ok: false, filled: [], error: "The form has no table to fill." }));
        if (String(text || "").trim() === "")
            return Promise.resolve(done({ ok: false, filled: [], error: "There's no text to read." }));
        var schema = fillSchema();
        return app.ai.ask("Fill in a record of " + (db.tableInfo(table).label || table) + " from this text. A field the text doesn't say is null:"
                          + " don't guess.\n\n" + text, {
            system: "You read text (an email, a signature, notes, a web page) and pull out the fields of one record, as they are written there.",
            schema: schema
        }).then(function (r) {
            if (!r.ok)
                return done({ ok: false, filled: [], error: r.error });
            var filled = [], fields = db.tableInfo(table).fields || [];
            for (var i = 0; i < fields.length; ++i) {
                var f = fields[i], v = r.data[f.name];
                if (v === null || v === undefined || !(f.name in schema.properties))
                    continue;
                if (f.type === "lookup") {
                    var hit = db.lookupChoices(f.lookupTable).filter(function (c) { return c.label === v; })[0];
                    if (!hit)
                        continue;
                    v = hit.id;
                }
                setField(f.name, v);
                filled.push(f.name);
            }
            return done({ ok: true, filled: filled, error: "" });
        });
    }

    function newRecord() {
        record = db && table !== "" ? db.defaults(table) : ({});
        recordId = null;
        errors = ({});
        dirty = false;
        current();
    }

    // everything back as it was when the form opened: the elements without
    // a DataField to what the Properties window gave them, no errors marked,
    // and (with a DataTable) a new record of the fields' defaults
    function reset() {
        var items = elements();
        for (var i = 0; i < items.length; ++i) {
            if (typeof items[i].resetValue === "function")
                items[i].resetValue();
        }
        errors = ({});
        if (db && table !== "")
            newRecord();
        else
            dirty = false;
    }

    function loadRecord(id) {
        if (!db || table === "")
            return false;
        var r = db.get(table, id);
        if (r.id === undefined)
            return false;
        record = r;
        recordId = r.id;
        errors = ({});
        dirty = false;
        current();
        return true;
    }

    function save() {
        if (!db || table === "")
            return false;
        var values = {}, fields = db.tableInfo(table).fields || [];
        for (var i = 0; i < fields.length; ++i) {
            if (record[fields[i].name] !== undefined)
                values[fields[i].name] = record[fields[i].name];
        }
        var r = isNew ? db.insert(table, values) : db.update(table, recordId, values);
        if (!r.ok) {
            errors = r.errors || ({});
            // (the first one it's about, if its page isn't the one showing)
            var wrong = elements().filter(function (e) { return e.fieldError !== undefined && e.fieldError !== ""; })[0];
            if (wrong)
                showPageOf(wrong);
            validationFailed();
            if (showErrors)
                msgBox((r.messages || [r.error]).join("\n"), title, "warning");
            return false;
        }
        loadRecord(r.id);
        saved();
        return true;
    }

    function deleteRecord() {
        if (isNew) {
            newRecord();
            return true;
        }
        var r = db.remove(table, recordId);
        if (!r.ok) {
            msgBox(r.error, title, "warning");
            return false;
        }
        newRecord();
        return true;
    }

    // to the first, previous, next or last record (by id)
    function move(where) {
        if (!db || table === "")
            return false;
        var rows = db.select(table, {}), at = -1;
        if (rows.length === 0)
            return false;
        for (var i = 0; i < rows.length; ++i) {
            if (String(rows[i].id) === String(recordId))
                at = i;
        }
        var to = where === "first" ? 0 : where === "last" ? rows.length - 1
               : where === "next" ? Math.min(rows.length - 1, at + 1) : Math.max(0, at - 1);
        return loadRecord(rows[to].id);
    }
    function first() { return move("first"); }
    function previous() { return move("previous"); }
    function next() { return move("next"); }
    function last() { return move("last"); }

    // --- actions -----------------------------------------------------------

    // A menu item's or a tool button's Action: "openForm" (`target` is the
    // form: shown, or brought to the front if it's open), "closeForm",
    // "newRecord", "save", "deleteRecord" (asks first), "first",
    // "previous", "next", "last", "quit", "print" (its DataGrid), "fillFromClipboard" (Claude fills
    // the record from the copied text: fillFromText); "" does nothing (its code runs).
    function runAction(action, target) {
        switch (action || "") {
        case "openForm":
            if (target)
                app.showForm(String(target));
            break;
        case "closeForm": close(); break;
        case "quit": app.quit(); break;
        case "showHelp": app.showHelp(target ? String(target) : ""); break;
        case "newRecord": newRecord(); break;
        case "save": save(); break;
        case "deleteRecord":
            msgBox("Delete this record?", title, "question", ["Yes", "No"], function (answer) {
                if (answer === 0)
                    deleteRecord();
            });
            break;
        case "first": first(); break;
        case "previous": previous(); break;
        case "next": next(); break;
        case "last": last(); break;
        case "print":
            // the first DataGrid (or TabPlayer) that's showing
            var paper = elements().filter(function (e) { return e.visible && typeof e.print === "function"; })[0];
            if (paper)
                paper.print();
            else
                msgBox("There's nothing here to print.", title, "info", ["OK"], null);
            break;
        case "fillFromClipboard":
            fillFromText(app.clipboard, function (r) {
                if (!r.ok)
                    msgBox(r.error, title, "warning", ["OK"], null);
                else if (!r.filled.length)
                    msgBox("Claude found nothing for this record in what was copied.", title, "info", ["OK"], null);
            });
            break;
        }
    }

    // --- reports -----------------------------------------------------------

    // A table's records (or code's own rows) on paper, with no DataGrid to see:
    //   form.printReport({ table: "Songs", where: { Genre: "Rock" }, orderBy: "Artist",
    //                      columns: ["Title:200", "Price:80:money"], groupBy: "Artist",
    //                      summary: { Price: "sum" }, title: "Songs" }, done)
    //   form.reportToPdf(path, options, done)
    // rows: [...] instead of table. The rest is as a DataGrid has it (formats, computed,
    // rowStyle, cellStyle, currencySymbol, negativeColor) and prints it (AppDataGrid.printed).
    function reportGrid(options) {
        var set = { form: form, visible: false, width: 700, height: 100 };
        ["table", "search", "orderBy", "descending", "summary", "formats", "computed", "rowStyle", "cellStyle", "currencySymbol", "negativeColor",
         "summaryLabel"].forEach(function (k) { if (options[k] !== undefined) set[k] = options[k]; });
        // (rows of code's own: each column's a value as it is)
        var own = Array.isArray(options.rows);
        if (options.columns)
            set.columns = options.columns.map(function (c) { return own && String(c).charAt(0) !== "=" ? "=" + c : c; });
        else if (own)
            set.columns = Object.keys(options.rows[0] || {}).map(function (k) { return "=" + k; });
        var grid = reportPart.createObject(form.contentItem, set);
        if (own)
            grid.matching = grid.sortedHere(grid.withComputed(options.rows));
        else if (options.where)
            grid.matching = grid.sortedHere(grid.withComputed(db.select(grid.source, { where: options.where, search: options.search || "",
                                                                                      orderBy: options.orderBy || "", descending: !!options.descending })));
        return grid;
    }
    function report(options, run) {
        var how = Object.assign({ title: title }, options || {}), grid = reportGrid(how);
        delete how.columns; // (the grid has them)
        var p = run(grid, how);
        p.then(function () { grid.destroy(); });
        return p;
    }
    function printReport(options, done) { return report(options, function (grid, how) { return grid.print(how, done); }); }
    function reportToPdf(path, options, done) { return report(options, function (grid, how) { return grid.printToPdf(path, how, done); }); }
    Component { id: reportPart; AppDataGrid {} }

    // --- its elements ------------------------------------------------------

    // the elements on the form, in the order they were placed (those on a
    // TabControl's pages too)
    property var placed: null
    function elements() {
        if (placed)
            return placed.slice();
        var out = [], items = body.children;
        for (var i = 0; i < items.length; ++i) {
            if (items[i].objectName !== "" && items[i].form === form)
                out.push(items[i]);
        }
        return out;
    }
    // one by its Name (null if there's none)
    function element(name) {
        var items = elements();
        for (var i = 0; i < items.length; ++i) {
            if (items[i].objectName === String(name))
                return items[i];
        }
        return null;
    }

    // --- TabControls: an element whose TabControl names one goes on its page

    // the TabControl an element is on, or null
    function tabsOf(item) {
        var t = item && !item.docked && item.tabControl ? element(item.tabControl) : null;
        return t && typeof t.sheet === "function" && t !== item ? t : null;
    }
    function seat() {
        placed = elements();
        placed.forEach(function (e) {
            if (typeof e.sheet === "function")
                e.origin = Qt.point(e.x, e.y);
        });
        placed.forEach(function (e) {
            var t = tabsOf(e);
            // (not one inside another inside the first)
            for (var up = t, n = 0; up; up = tabsOf(up)) {
                if (up === e || ++n > 20)
                    return;
            }
            if (t)
                e.parent = t.sheet(e.tabPage);
        });
    }
    // the page an element is on showing
    function showPageOf(item) {
        for (var t = tabsOf(item), n = 0; t && n < 20; item = t, t = tabsOf(t), ++n)
            t.currentPage = item.tabPage;
    }

    // --- anchors: the elements that move and stretch with the window --------

    // its size as designed, and where each element was designed
    // ({ item, x, y, width, height, now }: `now` is where arrange() last put it)
    property var designedSize: null
    property var anchored: []

    function startAnchors() {
        anchored = elements().filter(function (e) { return !e.docked; }).map(function (e) {
            var at = { x: e.x, y: e.y, width: e.width, height: e.height };
            return { item: e, x: e.x, y: e.y, width: e.width, height: e.height, now: at, was: at, on: tabsOf(e) };
        });
        designedSize = { x: 0, y: 0, width: width, height: height };
        // (a TabControl that code makes bigger, too)
        anchored.forEach(function (a) {
            if (typeof a.item.sheet === "function") {
                a.item.widthChanged.connect(arrange);
                a.item.heightChanged.connect(arrange);
            }
        });
    }
    property bool arranging: false
    function arrange() {
        if (arranging || !designedSize || !anchored.length || width <= 0 || height <= 0)
            return;
        arranging = true;
        arrangeIn(null, designedSize, form);
        arranging = false;
    }
    // what's on the form (null), then on each TabControl's pages: in the room it has
    function arrangeIn(on, was, room) {
        var keys = ["x", "y", "width", "height"], here = anchored.filter(function (a) { return a.on === on; });
        // (the others are left alone: their place may be a binding of the form's code)
        var moving = here.filter(function (a) { return Anchors.moves(a.item.anchorAcross, a.item.anchorDown); });
        var places = Anchors.arrange(moving.map(function (a) {
            // (code moved or sized it since: that much further, whatever the form's size)
            keys.forEach(function (k) { a[k] += a.item[k] - a.now[k]; });
            return { x: a.x - was.x, y: a.y - was.y, width: a.width, height: a.height, across: a.item.anchorAcross, down: a.item.anchorDown };
        }), was, room);
        moving.forEach(function (a, i) {
            places[i].x += was.x;
            places[i].y += was.y;
            keys.forEach(function (k) { a.item[k] = places[i][k]; });
            a.now = places[i];
        });
        here.forEach(function (a) {
            if (typeof a.item.sheet === "function")
                arrangeIn(a.item, a.was, a.item);
        });
    }
    onWidthChanged: arrange()
    onHeightChanged: arrange()

    // --- windows -----------------------------------------------------------

    function msgBox(text, boxTitle, icon, buttons, callback) {
        app.msgBox(String(text), boxTitle === undefined || boxTitle === null ? title : String(boxTitle),
                   icon || "info", buttons && buttons.length ? buttons : ["OK"], callback, form);
    }

    function showTip(item, text) {
        var p = item.mapToItem(form.contentItem, 0, item.height + 3);
        tip.owner = item;
        tip.text = text;
        tip.x = Math.max(2, Math.min(p.x + 8, form.width - tip.width - 2));
        tip.y = p.y + tip.height > form.height ? Math.max(0, p.y - item.height - tip.height - 6) : p.y;
        tip.visible = true;
    }
    function hideTip(item) {
        if (tip.owner === item)
            tip.visible = false;
    }

    Component.onCompleted: {
        seat();
        startAnchors();
        if (table !== "")
            newRecord();
        load();
    }
    onClosing: (close) => {
        unload();
        if (close.accepted)
            app.formClosed(form);
    }

    Image {
        anchors.fill: parent
        visible: form.picture !== ""
        source: form.picture
        fillMode: Image.Tile
    }

    // a click on the form itself takes the keyboard from a text box
    MouseArea {
        anchors.fill: parent
        onPressed: body.forceActiveFocus()
    }

    FocusScope {
        id: body
        anchors.fill: parent
        focus: true
    }

    Rectangle {
        id: tip
        property Item owner: null
        property alias text: tipLabel.text
        visible: false
        z: 3000
        width: tipLabel.width + 8
        height: tipLabel.height + 4
        color: Theme.tip
        border.color: Theme.tipBorder
        border.width: 1
        Text {
            id: tipLabel
            x: 4
            y: 2
            width: Math.min(implicitWidth, Math.max(80, form.width - 20))
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSize
        }
    }

    Menu95 { id: popupMenu }
    // F1: the app's help (the project's help pages), when it has some
    Shortcut { sequence: "F1"; enabled: !!form.app && form.app.hasHelp; onActivated: form.app.showHelp("") }
}
