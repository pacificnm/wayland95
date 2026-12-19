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
AppElement {
    id: grid

    property string table: ""
    property var columns: []
    property string search: ""
    property string orderBy: ""
    property bool followForm: true
    signal rowSelected()
    signal rowActivated()
    signal loaded()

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

    // the columns' widths for `avail` pixels: those given, and the rest shared
    function widthsFor(avail) {
        var fixed = 0, shared = 0;
        shownFields.forEach(function (f) { if (f.width > 0) fixed += f.width; else shared += 1; });
        var each = shared > 0 ? Math.max(72, Math.floor((avail - fixed) / shared)) : 0;
        return shownFields.map(function (f) { return f.width > 0 ? f.width : each; });
    }
    // which scroll bars it needs, from the grid's size and its rows (not from
    // the bars themselves: the space each takes changes whether the other's needed)
    readonly property var layout: {
        // (the columns first: reading them can be what first reaches the
        // database, which reads the rows; rows read before that would change
        // under this, a binding loop)
        var fields = shownFields;
        var w = width - 4, h = height - 4 - headerHeight, tall = rows.length * rowHeight;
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
            rows = [];
            currentIndex = -1;
            hasMore = false;
            loading = false;
            return;
        }
        var keep = currentId;
        var options = { search: search, orderBy: orderBy };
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
                grid.rows = r.ok ? r.rows : [];
                grid.hasMore = grid.paged && r.more;
                grid.offline = grid.info.offline ? grid.db.offlineState(grid.source) : ({});
                grid.currentIndex = grid.indexOfId(keep);
                grid.follow();
                grid.loaded();
            });
            return;
        }
        rows = db.select(source, options);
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

    onSourceChanged: { shownRows = 0; refresh(); }
    onSearchChanged: { shownRows = 0; refresh(); }
    onOrderByChanged: { shownRows = 0; refresh(); }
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

        // the headings, moving sideways with the rows
        Row {
            id: header
            x: -view.contentX
            height: grid.rowHeight + 2
            z: 2
            Repeater {
                model: grid.shownFields
                delegate: Item {
                    id: heading
                    required property var modelData
                    required property int index
                    width: grid.columnWidths[index] || 0
                    height: header.height
                    Bevel { anchors.fill: parent; style: "raised" }
                    Text {
                        x: 5
                        width: parent.width - 10
                        anchors.verticalCenter: parent.verticalCenter
                        text: heading.modelData.label || heading.modelData.name
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        color: Theme.text
                        font.family: grid.family
                        font.pixelSize: grid.pixelSize
                    }
                }
            }
        }

        ListView {
            id: view
            y: header.height
            width: parent.width
            height: parent.height - header.height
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
        y: 2 + header.height
        height: inside.height - header.height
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
