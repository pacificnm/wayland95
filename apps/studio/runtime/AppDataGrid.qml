import QtQuick
import Win95Ui

// DataGrid: a table's records in rows. DataTable is the table (blank: the
// form's); Columns the fields to show (blank: all of them), each with its
// width in pixels if it's to have one ("Title:180"; the others share
// what's left, 72 at least). With
// FollowForm, choosing a row of the form's own table shows that record in
// the form's bound elements, and the grid follows the form's record.
//
// In code: grid.currentId, grid.currentRow (the record), grid.rows,
// grid.refresh(), grid.search = "text", grid.loading (an API's table: its
// rows on their way; the window goes on meanwhile), grid.loaded() when they come.
//
// Sorting: a click on a heading sorts by that column, a second click the other
// way (AllowSort); grid.sortBy(field, descending), grid.orderBy, grid.descending.
// Filtering: ShowFilters puts a box under each heading ("smith", ">= 18",
// "<> Yes", "=" for empty), grid.setFilter(field, text), grid.filters; and
// grid.where (Db.select's, asked of the database) and grid.rowFilter (a function
// of the record). Widths: drag a heading's right edge (ResizeColumns),
// double-click it to fit; grid.setColumnWidth(field, px), grid.fitColumn(field).
// Pages: RowsPerPage (0: all on one) and a bar at the foot to page through them;
// grid.page, grid.pageCount, grid.goToPage(n), nextPage()...
// Selection: MultiSelect lets Ctrl+click and Shift+click (and Shift+arrows,
// Ctrl+A) choose several; grid.selectedIds, grid.selectedRows, selectionChanged.
// MenuItems: a right-click menu on the rows ("Edit", "-", "Delete"):
// menuOpening, then menuItemClicked with grid.menuItem.
AppElement {
    id: grid

    property string table: ""
    property var columns: []
    property string search: ""
    property string orderBy: ""
    property bool followForm: true
    property bool descending: false
    property bool sortable: true
    property bool resizeColumns: true
    property bool showFilters: false
    // Db.select's where, asked of the database: { Kind: "Friend", Age: { op: ">=", value: 18 } }
    property var where: ({})
    // the filter boxes' text, by field: { Name: "smith", Age: ">= 18" }
    property var filters: ({})
    // a function of the record: true keeps its row
    property var rowFilter: null
    // the widths a person dragged, or code set, by field
    property var userWidths: ({})
    // the column last resized (columnResized)
    property string resizedColumn: ""
    // so many rows to a page, and the bar at the foot to page through them (0: all on one)
    property int rowsPerPage: 0
    // the page shown, from 1
    property int page: 1
    // Ctrl+click and Shift+click choose several rows
    property bool multiSelect: false
    // the rows chosen, by id (with MultiSelect, any number; without, the one)
    property var selectedIds: []
    // where a Shift+click's range starts: a record's id
    property var anchorId: null
    // the right-click menu's items: "Edit", "&View", "-" (a line), or { text, name, enabled }
    property var menuItems: []
    // in menuItemClicked: the item chosen (its name, else its text without &)
    property string menuItem: ""
    // items turned off with setMenuEnabled(item, false), by name
    property var menuOff: ({})
    signal selectionChanged()
    signal menuOpening()
    signal menuItemClicked()
    signal rowSelected()
    signal rowActivated()
    signal loaded()
    signal sorted()
    signal filtered()
    signal columnResized()

    // the Studio's canvas has no database: it hands over the headings
    // ([{ name, label, width }], width 0: a share of what's left)
    property var designColumns: []

    // "Title:180" -> { name: "Title", width: 180 }
    function columnSpec(c) {
        var m = /^\s*([^:]+?)\s*(?::\s*(\d+)\s*)?$/.exec(String(c));
        return m ? { name: m[1], width: m[2] ? parseInt(m[2]) : 0 } : { name: String(c).trim(), width: 0 };
    }

    defaultBack: Theme.window
    activeFocusOnTab: !designMode

    readonly property string source: table !== "" ? table : (form ? form.table : "")
    readonly property var db: form && !designMode ? form.db : null
    readonly property var info: db && source !== "" ? db.tableInfo(source) : ({})
    readonly property var shownFields: {
        if (designMode)
            return designColumns.map(function (c) {
                return typeof c === "string" ? { name: c, label: c, type: "text", width: 0 }
                                             : { name: c.name, label: c.label || c.name, type: "text", width: c.width || 0 };
            });
        var all = info.fields || [], out = [];
        if (!columns || columns.length === 0)
            return all.map(function (f) { return Object.assign({ width: 0 }, f); });
        for (var i = 0; i < columns.length; ++i) {
            var spec = columnSpec(columns[i]);
            if (spec.name === "id" || spec.name === "created_on" || spec.name === "modified_on") {
                out.push({ name: spec.name, label: spec.name, type: spec.name === "id" ? "integer" : "datetime", width: spec.width });
                continue;
            }
            for (var j = 0; j < all.length; ++j) {
                if (all[j].name === spec.name)
                    out.push(Object.assign({}, all[j], { width: spec.width }));
            }
        }
        return out;
    }
    readonly property int rowHeight: pixelSize + 6
    readonly property int barSize: 16
    readonly property int headerHeight: rowHeight + 2
    readonly property int filterHeight: showFilters ? rowHeight + 4 : 0
    readonly property int topHeight: headerHeight + filterHeight
    readonly property bool pages: rowsPerPage > 0
    readonly property int pagerHeight: pages ? rowHeight + 10 : 0

    // the columns' widths for `avail` pixels: those given, and the rest shared
    function widthsFor(avail) {
        var fixed = 0, shared = 0;
        var given = shownFields.map(function (f) { return userWidths[f.name] > 0 ? userWidths[f.name] : f.width; });
        given.forEach(function (w) { if (w > 0) fixed += w; else shared += 1; });
        var each = shared > 0 ? Math.max(72, Math.floor((avail - fixed) / shared)) : 0;
        return given.map(function (w) { return w > 0 ? w : each; });
    }
    // which scroll bars it needs, from the grid's size and its rows (not from
    // the bars themselves: the space each takes changes whether the other's needed)
    readonly property var layout: {
        // (the columns first: reading them can be what first reaches the
        // database, which reads the rows; rows read before that would change
        // under this, a binding loop)
        var fields = shownFields;
        var w = width - 4, h = height - 4 - topHeight - pagerHeight, tall = rows.length * rowHeight;
        var v = tall > h, widths = widthsFor(w - (v ? barSize : 0));
        var total = widths.reduce(function (a, b) { return a + b; }, 0);
        var hNeeded = total > w - (v ? barSize : 0) + 0.5;
        if (hNeeded && !v && tall > h - barSize) {
            v = true;
            widths = widthsFor(w - barSize);
            total = widths.reduce(function (a, b) { return a + b; }, 0);
            hNeeded = total > w - barSize + 0.5;
        }
        return { vertical: v, horizontal: hNeeded, widths: widths, total: total };
    }
    readonly property var columnWidths: layout.widths
    readonly property real rowsWidth: layout.total

    // the rows read, before the filter boxes and rowFilter; matching: those
    // that get through them; rows: those shown (with pages, the page's)
    property var allRows: []
    property var matching: []
    readonly property int pageCount: pages ? Math.max(1, Math.ceil(matching.length / rowsPerPage)) : 1
    property var rows: []
    property int currentIndex: -1
    readonly property var currentRow: currentIndex >= 0 && currentIndex < rows.length ? rows[currentIndex] : null
    readonly property var currentId: currentRow ? currentRow.id : null

    // an API's table read a page at a time: so many rows, and More... for the next page
    readonly property bool paged: db !== null && source !== "" && db.pages(source)
    readonly property int pageSize: Math.max(1, parseInt(info.pageSize, 10) || 50)
    property int shownRows: 0
    property bool hasMore: false
    // an API's table: asked for without waiting; the newest asking's answer is the one shown
    property bool loading: false
    property string loadError: ""
    // an API table that works offline: { offline, since, queued }
    property var offline: ({})
    readonly property string offlineText: offline.offline
        ? "Offline: the copy from " + offline.since + (offline.queued ? " (" + offline.queued + (offline.queued === 1 ? " change" : " changes") + " waiting)" : "")
        : offline.queued ? offline.queued + (offline.queued === 1 ? " change" : " changes") + " waiting to be sent" : ""
    property int asking: 0
    // refresh(how): which page after: "keep" (the one it's on, the default), "first",
    // "seek" (the chosen record's, else the first)
    function refresh(how) {
        if (!db || source === "") {
            allRows = [];
            matching = [];
            rows = [];
            currentIndex = -1;
            hasMore = false;
            loading = false;
            return;
        }
        var keep = currentId;
        var options = { search: search, orderBy: orderBy, descending: descending };
        if (where && Object.keys(where).length > 0)
            options.where = where;
        if (paged)
            options.limit = Math.max(shownRows, pageSize);
        if (info && info.source === "api") {
            var ticket = ++asking;
            loading = true;
            loadError = "";
            db.selectAsync(source, options, function (r) {
                if (ticket !== grid.asking)
                    return;
                grid.loading = false;
                grid.loadError = r.ok ? "" : r.error;
                grid.allRows = r.ok ? r.rows : [];
                grid.hasMore = grid.paged && r.more;
                grid.offline = grid.info.offline ? grid.db.offlineState(grid.source) : ({});
                grid.show(keep, how);
                grid.follow();
                grid.loaded();
            });
            return;
        }
        allRows = db.select(source, options);
        hasMore = paged && db.hasMore(source);
        show(keep, how);
        follow();
        loaded();
    }
    // the next page, after the rows there are
    function loadMore() {
        if (!hasMore)
            return;
        shownRows = Math.max(shownRows, pageSize) + pageSize;
        refresh("keep");
    }
    function indexOfId(id) {
        if (id === null || id === undefined)
            return -1;
        for (var i = 0; i < rows.length; ++i) {
            if (String(rows[i].id) === String(id))
                return i;
        }
        return -1;
    }
    readonly property bool following: followForm && form !== null && !designMode && source !== "" && source === form.table
    // the form's record is the row that's marked (`toPage`: the form moved to
    // another record, so its page, with RowsPerPage)
    function follow(toPage) {
        if (!following)
            return;
        var i = indexOfId(form.recordId);
        if (i < 0 && toPage && rowsPerPage > 0 && matchIndex(form.recordId) >= 0) {
            // (on another page: that page)
            showPage(Math.floor(matchIndex(form.recordId) / rowsPerPage) + 1);
            i = indexOfId(form.recordId);
        }
        if (i !== currentIndex) {
            currentIndex = i;
            if (i >= 0)
                view.positionViewAtIndex(i, ListView.Contain);
        }
        // (the form's record is the one chosen, unless several are)
        if (i >= 0 && (!multiSelect || selectedIds.length <= 1))
            setSelection([rows[i].id], rows[i].id);
        else if (i < 0 && !multiSelect)
            setSelection([]);
    }
    function select(i, activate) {
        if (i < 0 || i >= rows.length)
            return;
        currentIndex = i;
        setSelection(rows[i].id !== undefined ? [rows[i].id] : [], rows[i].id);
        view.positionViewAtIndex(i, ListView.Contain);
        if (following && String(form.recordId) !== String(rows[i].id))
            form.loadRecord(rows[i].id);
        rowSelected();
        if (activate)
            rowActivated();
    }

    // --- selection -----------------------------------------------------------

    readonly property var selectedSet: {
        var set = {};
        selectedIds.forEach(function (id) { set[String(id)] = true; });
        return set;
    }
    readonly property int selectionCount: selectedIds.length
    // the records chosen, in the order the grid has them (on any page)
    readonly property var selectedRows: {
        var set = selectedSet;
        return matching.filter(function (r) { return set[String(r.id)] === true; });
    }
    function isSelected(id) { return selectedSet[String(id)] === true; }
    function sameIds(a, b) {
        if (a.length !== b.length)
            return false;
        for (var i = 0; i < a.length; ++i) {
            if (String(a[i]) !== String(b[i]))
                return false;
        }
        return true;
    }
    function setSelection(ids, anchor) {
        if (anchor !== undefined)
            anchorId = anchor;
        if (sameIds(ids, selectedIds))
            return;
        selectedIds = ids;
        selectionChanged();
    }
    // the rows of these ids chosen (only one without MultiSelect)
    function selectIds(ids) {
        ids = (ids || []).filter(function (id) { return grid.matchIndex(id) >= 0; });
        if (!multiSelect)
            ids = ids.slice(0, 1);
        var last = ids.length > 0 ? ids[ids.length - 1] : null;
        // (on another page: that page)
        if (last !== null && indexOfId(last) < 0 && rowsPerPage > 0)
            showPage(Math.floor(matchIndex(last) / rowsPerPage) + 1, last);
        setSelection(ids, last);
        if (last !== null && indexOfId(last) >= 0)
            currentIndex = indexOfId(last);
    }
    function setSelected(id, on) {
        var ids = selectedIds.filter(function (x) { return String(x) !== String(id); });
        if (on && matchIndex(id) >= 0)
            ids = multiSelect ? ids.concat([id]) : [id];
        setSelection(ids);
    }
    function selectAll() {
        if (!multiSelect)
            return;
        setSelection(matching.filter(function (r) { return r.id !== undefined; }).map(function (r) { return r.id; }));
    }
    function clearSelection() { setSelection([], null); }
    // a click on row i, as the keys held say: "ctrl" adds or takes it away, "shift"
    // chooses from the last one clicked to it (MultiSelect); else it alone
    function clickRow(i, keys) {
        if (i < 0 || i >= rows.length)
            return;
        var id = rows[i].id;
        keys = String(keys || "");
        if (multiSelect && keys.indexOf("shift") >= 0 && anchorId !== null && matchIndex(anchorId) >= 0) {
            var a = matchIndex(anchorId), b = matchIndex(id), lo = Math.min(a, b), hi = Math.max(a, b);
            var ids = matching.slice(lo, hi + 1).map(function (r) { return r.id; });
            if (keys.indexOf("ctrl") >= 0)
                ids = selectedIds.filter(function (x) { return ids.every(function (y) { return String(y) !== String(x); }); }).concat(ids);
            currentIndex = i;
            view.positionViewAtIndex(i, ListView.Contain);
            setSelection(ids);
            rowSelected();
        } else if (multiSelect && keys.indexOf("ctrl") >= 0) {
            currentIndex = i;
            setSelection(isSelected(id) ? selectedIds.filter(function (x) { return String(x) !== String(id); })
                                        : selectedIds.concat([id]), id);
            rowSelected();
        } else {
            select(i, false);
        }
    }
    // the menu's items as Menu95 has them
    function menuEntry(it) {
        if (it === "-" || (it && it.separator))
            return { separator: true };
        var text = typeof it === "string" ? it : String(it.text || it.name || "");
        var name = typeof it === "string" || !it.name ? text.replace(/&&/g, "\u0001").replace(/&/g, "").replace(/\u0001/g, "&") : it.name;
        return { text: text, name: name, enabled: !(typeof it === "object" && it.enabled === false) && menuOff[name] !== true };
    }
    function menuEntries() {
        return (menuItems || []).map(menuEntry);
    }
    function setMenuEnabled(name, on) {
        var off = Object.assign({}, menuOff);
        if (on)
            delete off[name];
        else
            off[name] = true;
        menuOff = off;
    }
    // the right-click menu, at x, y in the grid (menuOpening runs first)
    function openMenu(x, y) {
        if (designMode || !menuItems || menuItems.length === 0 || !form || !form.popupMenu)
            return false;
        menuOpening();
        var entries = menuEntries().map(function (e) {
            if (e.separator)
                return e;
            return { text: e.text, enabled: e.enabled, action: function () { grid.chooseMenuItem(e.name); } };
        });
        var p = grid.mapToItem(form.popupMenu, x, y);
        form.popupMenu.popup(p.x, p.y, entries);
        return true;
    }
    function chooseMenuItem(name) {
        menuItem = name;
        menuItemClicked();
        grid.forceActiveFocus();
    }
    // a right-click on row i: it's chosen first unless it is already
    function rightClickRow(i) {
        if (i >= 0 && i < rows.length && !isSelected(rows[i].id))
            select(i, false);
        else if (i >= 0 && i < rows.length)
            currentIndex = i;
    }

    // --- pages ---------------------------------------------------------------

    function matchIndex(id) {
        if (id === null || id === undefined)
            return -1;
        for (var i = 0; i < matching.length; ++i) {
            if (String(matching[i].id) === String(id))
                return i;
        }
        return -1;
    }
    // the rows read, through the filters, onto the page: `how` which page
    // ("keep" the one it's on, "first"; else the record `keep`'s, or the first)
    function show(keep, how) {
        matching = filteredRows(allRows);
        var p = page;
        how = how || "keep";
        if (how === "first") {
            p = 1;
        } else if (how !== "keep") {
            var at = matchIndex(keep);
            p = at >= 0 && rowsPerPage > 0 ? Math.floor(at / rowsPerPage) + 1 : 1;
        }
        showPage(p, keep);
        // (the chosen ones that are gone, or filtered away, aren't chosen)
        var still = selectedIds.filter(function (id) { return grid.matchIndex(id) >= 0; });
        if (still.length !== selectedIds.length)
            setSelection(still);
    }
    property bool settingPage: false
    function showPage(p, keep) {
        if (keep === undefined)
            keep = currentId;
        // (from rowsPerPage itself: in its own changed handler the bindings on it can be behind)
        var per = rowsPerPage, count = per > 0 ? Math.max(1, Math.ceil(matching.length / per)) : 1;
        p = Math.max(1, Math.min(count, Math.floor(Number(p) || 1)));
        settingPage = true;
        page = p;
        settingPage = false;
        rows = per > 0 ? matching.slice((p - 1) * per, p * per) : matching;
        currentIndex = indexOfId(keep);
    }
    // another page (from 1); the chosen record stays chosen only if it's on it
    function goToPage(p) {
        var before = page;
        showPage(p);
        if (page !== before)
            view.positionViewAtBeginning();
    }
    function nextPage() { goToPage(page + 1); }
    function previousPage() { goToPage(page - 1); }
    function firstPage() { goToPage(1); }
    function lastPage() { goToPage(pageCount); }
    // what the bar at the foot says: "Page 2 of 7" and which rows
    readonly property string pageText: matching.length === 0 ? "No rows"
        : (page - 1) * rowsPerPage + 1 + "-" + Math.min(matching.length, page * rowsPerPage) + " of " + matching.length
            + (hasMore ? "+" : "")
    onPageChanged: if (!settingPage) goToPage(page)
    onRowsPerPageChanged: show(currentId, "seek")

    // --- sorting -------------------------------------------------------------

    // sorted by a field ("" the order they were made in), descending the other way
    property bool settingOrder: false
    function sortBy(name, down) {
        name = name === undefined || name === null ? "" : String(name);
        down = !!down;
        if (name === orderBy && down === descending)
            return;
        settingOrder = true;
        orderBy = name;
        descending = down;
        settingOrder = false;
        shownRows = 0;
        refresh("seek");
        sorted();
    }
    // a click on a heading: by it, and a second click the other way
    function clickHeading(name) {
        if (!sortable || designMode)
            return;
        sortBy(name, orderBy === name ? !descending : false);
    }

    // --- filtering -----------------------------------------------------------

    function setFilter(name, text) {
        var f = Object.assign({}, filters);
        text = text === undefined || text === null ? "" : String(text);
        if (text.trim() === "")
            delete f[name];
        else
            f[name] = text;
        filters = f;
    }
    function filterText(name) { return filters[name] !== undefined ? String(filters[name]) : ""; }
    function clearFilters() { filters = ({}); }
    // a filter box's text as a test of a value: "smith" (has it), "= x", "<> x",
    // "< x", "<= x", "> x", ">= x" (numbers as numbers), "=" (empty), "<>" (not)
    function filterTest(text, info) {
        var t = String(text).trim();
        if (t === "")
            return null;
        var numeric = ["integer", "decimal", "float", "currency"].indexOf(info.type) >= 0;
        var m = /^(>=|<=|<>|!=|=|>|<)\s*(.*)$/.exec(t);
        var shown = function (v) { return grid.display(v, info); };
        if (!m) {
            var want = t.toLowerCase();
            return function (v) { return shown(v).toLowerCase().indexOf(want) >= 0; };
        }
        var op = m[1] === "!=" ? "<>" : m[1], rest = m[2].trim();
        if (rest === "")
            return op === "<>" ? function (v) { return shown(v) !== ""; }
                 : op === "=" ? function (v) { return shown(v) === ""; } : null;
        var n = Number(rest);
        var asNumber = rest !== "" && !isNaN(n) && (numeric || info.type === "" || info.type === undefined);
        return function (v) {
            var c;
            if (asNumber && v !== null && v !== undefined && v !== "" && !isNaN(Number(v))) {
                var x = Number(v);
                c = x < n ? -1 : x > n ? 1 : 0;
            } else {
                var s = shown(v);
                if (s === "")
                    return op === "<>";
                var a = s.toLowerCase(), b = rest.toLowerCase();
                c = a < b ? -1 : a > b ? 1 : 0;
            }
            return op === "=" ? c === 0 : op === "<>" ? c !== 0 : op === "<" ? c < 0
                 : op === "<=" ? c <= 0 : op === ">" ? c > 0 : c >= 0;
        };
    }
    // the rows read, through the filter boxes and rowFilter
    function filteredRows(list) {
        var tests = [];
        // (the table's fields, not shownFields: this runs as the grid first reads
        // its rows, which can be while shownFields is being worked out)
        var table = db && source !== "" ? db.tableInfo(source) : null;
        var fields = table && table.fields ? table.fields : [];
        for (var name in filters) {
            var f = { name: name, type: name === "id" ? "integer" : name === "created_on" || name === "modified_on" ? "datetime" : "" };
            for (var i = 0; i < fields.length; ++i) {
                if (fields[i].name === name)
                    f = fields[i];
            }
            var t = filterTest(filters[name], f);
            if (t)
                tests.push({ name: name, test: t });
        }
        var fn = typeof rowFilter === "function" ? rowFilter : null;
        if (tests.length === 0 && !fn)
            return list;
        return list.filter(function (r) {
            for (var j = 0; j < tests.length; ++j) {
                if (!tests[j].test(r[tests[j].name]))
                    return false;
            }
            return !fn || !!fn(r);
        });
    }
    // the filters again, on the rows read (no reading)
    function refilter() {
        show(currentId, "seek");
        follow();
        filtered();
    }

    // --- widths --------------------------------------------------------------

    function fieldIndex(name) {
        for (var i = 0; i < shownFields.length; ++i) {
            if (shownFields[i].name === name)
                return i;
        }
        return -1;
    }
    function columnWidth(name) {
        var i = fieldIndex(name);
        return i >= 0 ? (columnWidths[i] || 0) : 0;
    }
    function setColumnWidth(name, px) {
        resizeTo(name, px);
        resizedColumn = name;
        columnResized();
    }
    // (while dragging: no columnResized until it's let go)
    function resizeTo(name, px) {
        var w = Object.assign({}, userWidths);
        w[name] = Math.max(16, Math.round(Number(px) || 0));
        userWidths = w;
    }
    // every column as wide as it is now, so that dragging one doesn't move the others' widths
    function holdWidths() {
        var w = Object.assign({}, userWidths), widths = columnWidths;
        shownFields.forEach(function (f, i) { if (!(w[f.name] > 0)) w[f.name] = widths[i]; });
        userWidths = w;
    }
    function resetColumnWidths() { userWidths = ({}); }
    // as wide as its heading and the widest of what it shows
    function fitColumn(name) {
        var i = fieldIndex(name);
        if (i < 0)
            return;
        var f = shownFields[i];
        var widest = headingMetrics.advanceWidth(f.label || f.name) + (orderBy === name ? 14 : 0);
        var n = Math.min(rows.length, 1000);
        for (var j = 0; j < n; ++j)
            widest = Math.max(widest, cellMetrics.advanceWidth(display(rows[j][name], f)));
        setColumnWidth(name, Math.min(1000, Math.ceil(widest) + 12));
    }
    FontMetrics { id: headingMetrics; font.family: grid.family; font.pixelSize: grid.pixelSize }
    FontMetrics { id: cellMetrics; font.family: grid.family; font.pixelSize: grid.pixelSize; font.bold: grid.fontBold; font.italic: grid.fontItalic }

    onSourceChanged: { shownRows = 0; refresh("first"); }
    onSearchChanged: { shownRows = 0; refresh("seek"); }
    onOrderByChanged: if (!settingOrder) { shownRows = 0; refresh("seek"); }
    onDescendingChanged: if (!settingOrder) { shownRows = 0; refresh("seek"); }
    onWhereChanged: { shownRows = 0; refresh("seek"); }
    onFiltersChanged: refilter()
    onRowFilterChanged: refilter()
    onDbChanged: refresh("first")
    Component.onCompleted: refresh("first")
    Connections {
        target: grid.db
        function onChanged(table) {
            if (table === grid.source)
                grid.refresh("keep");
        }
    }
    Connections {
        target: grid.following ? grid.form : null
        function onCurrent() { grid.follow(true); }
    }

    Bevel {
        anchors.fill: parent
        style: "sunken"
        face: grid.fillColor
    }

    Item {
        id: inside
        x: 2
        y: 2
        width: parent.width - 4 - (grid.layout.vertical ? grid.barSize : 0)
        height: parent.height - 4 - (grid.layout.horizontal ? grid.barSize : 0) - grid.pagerHeight
        clip: true

        // the headings, moving sideways with the rows (and the filter boxes under them)
        Column {
            id: header
            x: -view.contentX
            z: 2
            Row {
                height: grid.headerHeight
                Repeater {
                    model: grid.shownFields
                    delegate: Item {
                        id: heading
                        required property var modelData
                        required property int index
                        readonly property string fieldName: modelData.name
                        readonly property bool sortedBy: grid.orderBy !== "" && grid.orderBy === fieldName
                        readonly property bool down: headingMouse.pressed && headingMouse.containsMouse && grid.sortable
                        width: grid.columnWidths[index] || 0
                        height: grid.headerHeight
                        Bevel { anchors.fill: parent; style: heading.down ? "pressed" : "raised" }
                        Text {
                            id: headingText
                            x: 5 + (heading.down ? 1 : 0)
                            y: heading.down ? 1 : 0
                            width: parent.width - 10 - (heading.sortedBy ? 12 : 0)
                            height: parent.height
                            verticalAlignment: Text.AlignVCenter
                            text: heading.modelData.label || heading.modelData.name
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: Theme.text
                            font.family: grid.family
                            font.pixelSize: grid.pixelSize
                        }
                        // which way it's sorted
                        Text {
                            visible: heading.sortedBy && heading.width > 24
                            anchors.right: parent.right
                            anchors.rightMargin: 6 - (heading.down ? 1 : 0)
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.verticalCenterOffset: heading.down ? 1 : 0
                            text: grid.descending ? "▼" : "▲"
                            font.pixelSize: 7
                            color: Theme.text
                        }
                        MouseArea {
                            id: headingMouse
                            anchors.fill: parent
                            enabled: !grid.designMode
                            onClicked: grid.clickHeading(heading.fieldName)
                        }
                        // its right edge: drag to resize, double-click to fit
                        MouseArea {
                            id: grip
                            anchors.right: parent.right
                            width: 6
                            height: parent.height
                            enabled: !grid.designMode && grid.resizeColumns
                            visible: enabled
                            cursorShape: Qt.SplitHCursor
                            preventStealing: true
                            property real startX: 0
                            property real startWidth: 0
                            property bool dragged: false
                            onPressed: (mouse) => {
                                startX = mapToItem(grid, mouse.x, 0).x;
                                startWidth = heading.width;
                                dragged = false;
                                grid.holdWidths();
                            }
                            onPositionChanged: (mouse) => {
                                if (!pressed)
                                    return;
                                dragged = true;
                                grid.resizeTo(heading.fieldName, startWidth + mapToItem(grid, mouse.x, 0).x - startX);
                            }
                            onReleased: {
                                if (dragged) {
                                    grid.resizedColumn = heading.fieldName;
                                    grid.columnResized();
                                }
                            }
                            onDoubleClicked: grid.fitColumn(heading.fieldName)
                        }
                    }
                }
            }
            // ShowFilters: a box under each heading
            Rectangle {
                visible: grid.showFilters
                width: filterRow.width
                height: grid.filterHeight
                color: Theme.face
                Row {
                    id: filterRow
                    Repeater {
                        model: grid.showFilters ? grid.shownFields : []
                        delegate: Item {
                            id: filterCell
                            required property var modelData
                            required property int index
                            width: grid.columnWidths[index] || 0
                            height: grid.filterHeight
                            TextField95 {
                                id: filterBox
                                x: 1
                                y: 1
                                width: parent.width - 2
                                height: parent.height - 2
                                enabled: !grid.designMode
                                activeFocusOnTab: true
                                // (from grid.filters, and back to it as it's typed)
                                Component.onCompleted: text = grid.filterText(filterCell.modelData.name)
                                onTextChanged: if (text !== grid.filterText(filterCell.modelData.name)) grid.setFilter(filterCell.modelData.name, text)
                                Connections {
                                    target: grid
                                    function onFiltersChanged() {
                                        var t = grid.filterText(filterCell.modelData.name);
                                        if (filterBox.text !== t)
                                            filterBox.text = t;
                                    }
                                }
                                onEscaped: grid.setFilter(filterCell.modelData.name, "")
                            }
                        }
                    }
                }
            }
        }

        ListView {
            id: view
            y: grid.topHeight
            width: parent.width
            height: parent.height - grid.topHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            flickableDirection: Flickable.HorizontalAndVerticalFlick
            contentWidth: Math.max(width, grid.rowsWidth)
            interactive: !grid.designMode
            model: grid.rows
            // More...: the API's next page
            footer: Item {
                width: view.width
                height: (grid.hasMore && grid.page === grid.pageCount) || grid.loading || grid.loadError !== "" || grid.offlineText !== "" ? grid.rowHeight + 4 : 0
                visible: height > 0
                Text {
                    id: moreText
                    x: 5
                    width: view.width - 10
                    elide: Text.ElideRight
                    anchors.verticalCenter: parent.verticalCenter
                    text: grid.loading ? "Loading…" : grid.loadError !== "" ? grid.loadError
                        : grid.hasMore ? "More..." + (grid.offlineText !== "" ? "   " + grid.offlineText : "") : grid.offlineText
                    color: grid.loading || (!grid.hasMore && grid.offlineText !== "") ? Theme.shadow : grid.loadError !== "" ? "#c00000" : "#0000c0"
                    font.family: grid.family
                    font.pixelSize: grid.pixelSize
                    font.underline: moreArea.containsMouse
                }
                MouseArea {
                    id: moreArea
                    anchors.fill: moreText
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    enabled: !grid.designMode && !grid.loading && grid.hasMore
                    onClicked: grid.loadMore()
                }
            }
            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                readonly property bool current: index === grid.currentIndex
                readonly property bool chosen: modelData.id !== undefined ? grid.selectedSet[String(modelData.id)] === true : current
                width: view.contentWidth
                height: grid.rowHeight
                color: chosen ? Theme.selection : "transparent"
                // the row the keys are on, with MultiSelect: Win95's dotted frame
                FocusRect95 {
                    visible: grid.multiSelect && row.current && grid.activeFocus
                    anchors.fill: parent
                    color: row.chosen ? Theme.selectionText : Theme.text
                    z: 1
                }
                Row {
                    Repeater {
                        model: grid.shownFields
                        delegate: Item {
                            id: cell
                            required property var modelData
                            required property int index
                            width: grid.columnWidths[index] || 0
                            height: grid.rowHeight
                            Text {
                                x: 5
                                width: parent.width - 10
                                anchors.verticalCenter: parent.verticalCenter
                                text: grid.display(row.modelData[cell.modelData.name], cell.modelData)
                                textFormat: Text.PlainText
                                elide: Text.ElideRight
                                maximumLineCount: 1
                                horizontalAlignment: cell.modelData.type === "integer" || cell.modelData.type === "decimal"
                                                     || cell.modelData.type === "float" || cell.modelData.type === "currency"
                                                     ? Text.AlignRight : Text.AlignLeft
                                color: row.chosen ? Theme.selectionText : grid.textColor
                                font.family: grid.family
                                font.pixelSize: grid.pixelSize
                                font.bold: grid.fontBold
                                font.italic: grid.fontItalic
                                font.underline: grid.fontUnderline
                            }
                            // the grid's lines
                            Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.face }
                            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.face }
                        }
                    }
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: !grid.designMode
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onPressed: (mouse) => {
                        grid.forceActiveFocus();
                        if (mouse.button === Qt.RightButton) {
                            grid.rightClickRow(row.index);
                            var p = mapToItem(grid, mouse.x, mouse.y);
                            grid.openMenu(p.x, p.y);
                            return;
                        }
                        grid.clickRow(row.index, ((mouse.modifiers & Qt.ControlModifier) ? "ctrl " : "")
                                                 + ((mouse.modifiers & Qt.ShiftModifier) ? "shift" : ""));
                    }
                    onDoubleClicked: (mouse) => {
                        if (mouse.button === Qt.LeftButton)
                            grid.select(row.index, true);
                    }
                }
            }
        }
    }
    ScrollBar95 {
        id: vbar
        flickable: view
        anchors.right: parent.right
        anchors.rightMargin: 2
        y: 2 + grid.topHeight
        height: inside.height - grid.topHeight
    }
    ScrollBar95 {
        id: hbar
        flickable: view
        orientation: Qt.Horizontal
        x: 2
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 2 + grid.pagerHeight
        width: inside.width
    }

    // RowsPerPage: the bar at the foot, |< < Page [2] of 7 > >|
    component PageButton: Item {
        id: pageButton
        property string glyph
        property bool bar: false        // |< or >|
        property bool barRight: false
        signal pressed()
        width: 20
        height: parent ? parent.height : 18
        readonly property bool down: pageMouse.pressed && pageMouse.containsMouse
        opacity: enabled ? 1 : 0.45
        Bevel { anchors.fill: parent; style: pageButton.down ? "pressed" : "raised" }
        Row {
            anchors.centerIn: parent
            anchors.horizontalCenterOffset: pageButton.down ? 1 : 0
            anchors.verticalCenterOffset: pageButton.down ? 1 : 0
            spacing: 0
            layoutDirection: pageButton.barRight ? Qt.RightToLeft : Qt.LeftToRight
            Rectangle { visible: pageButton.bar; width: 1; height: 7; color: Theme.text; anchors.verticalCenter: parent.verticalCenter }
            Text { text: pageButton.glyph; font.pixelSize: 7; color: Theme.text }
        }
        MouseArea {
            id: pageMouse
            anchors.fill: parent
            enabled: pageButton.enabled
            onClicked: pageButton.pressed()
        }
    }
    Item {
        id: pager
        visible: grid.pages
        x: 2
        width: parent.width - 4
        height: grid.pagerHeight
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 2
        Rectangle { anchors.fill: parent; color: Theme.face }
        Rectangle { width: parent.width; height: 1; color: Theme.shadow }
        Row {
            x: 3
            y: 4
            height: parent.height - 6
            spacing: 2
            PageButton { glyph: "◀"; bar: true; enabled: !grid.designMode && grid.page > 1; onPressed: grid.firstPage() }
            PageButton { glyph: "◀"; enabled: !grid.designMode && grid.page > 1; onPressed: grid.previousPage() }
            Text {
                height: parent.height
                verticalAlignment: Text.AlignVCenter
                leftPadding: 4
                text: "Page"
                color: Theme.text
                font.family: grid.family
                font.pixelSize: grid.pixelSize
            }
            TextField95 {
                id: pageBox
                width: 36
                height: parent.height
                enabled: !grid.designMode
                text: grid.page
                onAccepted: { grid.goToPage(parseInt(text, 10) || 1); text = Qt.binding(function () { return grid.page; }); }
                onEscaped: text = Qt.binding(function () { return grid.page; })
            }
            Text {
                height: parent.height
                verticalAlignment: Text.AlignVCenter
                rightPadding: 4
                text: "of " + grid.pageCount
                color: Theme.text
                font.family: grid.family
                font.pixelSize: grid.pixelSize
            }
            PageButton { glyph: "▶"; enabled: !grid.designMode && grid.page < grid.pageCount; onPressed: grid.nextPage() }
            PageButton { glyph: "▶"; bar: true; barRight: true; enabled: !grid.designMode && grid.page < grid.pageCount; onPressed: grid.lastPage() }
        }
        Text {
            anchors.right: parent.right
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: 1
            text: grid.pageText
            color: Theme.shadow
            font.family: grid.family
            font.pixelSize: grid.pixelSize
        }
    }

    Keys.onPressed: (event) => {
        var shift = (event.modifiers & Qt.ShiftModifier) && multiSelect;
        if (event.key === Qt.Key_A && (event.modifiers & Qt.ControlModifier) && multiSelect) {
            selectAll();
            event.accepted = true;
            return;
        }
        if (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))) {
            // the right-click menu, by the row the keys are on
            var at = currentIndex >= 0 ? view.itemAtIndex(currentIndex) : null;
            var p = at ? at.mapToItem(grid, 20, at.height) : Qt.point(20, topHeight);
            openMenu(p.x, p.y);
            event.accepted = true;
            return;
        }
        if (shift && (event.key === Qt.Key_Down || event.key === Qt.Key_Up)) {
            // Shift+arrow: the range from where it started grows (on this page)
            var to = Math.max(0, Math.min(rows.length - 1, currentIndex + (event.key === Qt.Key_Down ? 1 : -1)));
            if (anchorId === null && currentIndex >= 0)
                anchorId = rows[currentIndex].id;
            clickRow(to, "shift");
            event.accepted = true;
            return;
        }
        if (pages && (event.key === Qt.Key_PageDown || (event.key === Qt.Key_Down && currentIndex === rows.length - 1)) && page < pageCount) {
            nextPage();
            select(0, false);
        } else if (pages && (event.key === Qt.Key_PageUp || (event.key === Qt.Key_Up && currentIndex === 0)) && page > 1) {
            previousPage();
            select(rows.length - 1, false);
        } else if (event.key === Qt.Key_Down && currentIndex === rows.length - 1 && hasMore) {
            loadMore();
            select(Math.min(rows.length - 1, currentIndex + 1), false);
        } else if (event.key === Qt.Key_Down)
            select(Math.min(rows.length - 1, currentIndex + 1), false);
        else if (event.key === Qt.Key_Up)
            select(Math.max(0, currentIndex - 1), false);
        else if (event.key === Qt.Key_Home)
            select(0, false);
        else if (event.key === Qt.Key_End)
            select(rows.length - 1, false);
        else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
            select(currentIndex, true);
        else
            return;
        event.accepted = true;
    }
}
