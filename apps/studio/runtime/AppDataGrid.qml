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
        var w = width - 4, h = height - 4 - topHeight, tall = rows.length * rowHeight;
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

    // the rows read, before the filter boxes and rowFilter; rows: those shown
    property var allRows: []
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
    function refresh() {
        if (!db || source === "") {
            allRows = [];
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
                grid.rows = grid.filteredRows(grid.allRows);
                grid.hasMore = grid.paged && r.more;
                grid.offline = grid.info.offline ? grid.db.offlineState(grid.source) : ({});
                grid.currentIndex = grid.indexOfId(keep);
                grid.follow();
                grid.loaded();
            });
            return;
        }
        allRows = db.select(source, options);
        rows = filteredRows(allRows);
        hasMore = paged && db.hasMore(source);
        currentIndex = indexOfId(keep);
        follow();
        loaded();
    }
    // the next page, after the rows there are
    function loadMore() {
        if (!hasMore)
            return;
        shownRows = Math.max(shownRows, pageSize) + pageSize;
        refresh();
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
    // the form's record is the row that's marked
    function follow() {
        if (!following)
            return;
        var i = indexOfId(form.recordId);
        if (i !== currentIndex) {
            currentIndex = i;
            if (i >= 0)
                view.positionViewAtIndex(i, ListView.Contain);
        }
    }
    function select(i, activate) {
        if (i < 0 || i >= rows.length)
            return;
        currentIndex = i;
        view.positionViewAtIndex(i, ListView.Contain);
        if (following && String(form.recordId) !== String(rows[i].id))
            form.loadRecord(rows[i].id);
        rowSelected();
        if (activate)
            rowActivated();
    }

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
        refresh();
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
        var fields = shownFields;
        for (var name in filters) {
            var info = { name: name, type: "" };
            for (var i = 0; i < fields.length; ++i) {
                if (fields[i].name === name)
                    info = fields[i];
            }
            var t = filterTest(filters[name], info);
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
        var keep = currentId;
        rows = filteredRows(allRows);
        currentIndex = indexOfId(keep);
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

    onSourceChanged: { shownRows = 0; refresh(); }
    onSearchChanged: { shownRows = 0; refresh(); }
    onOrderByChanged: if (!settingOrder) { shownRows = 0; refresh(); }
    onDescendingChanged: if (!settingOrder) { shownRows = 0; refresh(); }
    onWhereChanged: { shownRows = 0; refresh(); }
    onFiltersChanged: refilter()
    onRowFilterChanged: refilter()
    onDbChanged: refresh()
    Component.onCompleted: refresh()
    Connections {
        target: grid.db
        function onChanged(table) {
            if (table === grid.source)
                grid.refresh();
        }
    }
    Connections {
        target: grid.following ? grid.form : null
        function onCurrent() { grid.follow(); }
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
        height: parent.height - 4 - (grid.layout.horizontal ? grid.barSize : 0)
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
                height: grid.hasMore || grid.loading || grid.loadError !== "" || grid.offlineText !== "" ? grid.rowHeight + 4 : 0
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
                width: view.contentWidth
                height: grid.rowHeight
                color: current ? Theme.selection : "transparent"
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
                                color: row.current ? Theme.selectionText : grid.textColor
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
                    onPressed: {
                        grid.forceActiveFocus();
                        grid.select(row.index, false);
                    }
                    onDoubleClicked: grid.select(row.index, true)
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
        anchors.bottomMargin: 2
        width: inside.width
    }

    Keys.onPressed: (event) => {
        if (event.key === Qt.Key_Down && currentIndex === rows.length - 1 && hasMore) {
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
