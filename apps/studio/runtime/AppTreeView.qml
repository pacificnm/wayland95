import QtQuick
import Win95Ui

// TreeView: things inside things, opened and closed with their +/- boxes:
// folders, or artist > album > track. Its nodes come from one of
//
//   items     lines typed in the Studio, each level two more spaces in
//   table     a table's records, grouped by `groupBy`'s fields (no code)
//   nodes     code: [{ text: "Queen", icon: "people", children: [{ text: "Jazz" }] }]
//
// A node is any object with a `text`; `icon` is one of Wayland 95's, and the
// rest is the code's own. One with `lazy: true` and no children yet has a +
// all the same: opening it runs the `opening` event, whose code gives them:
// treeView1.setChildren(treeView1.openedNode, [...]).
AppElement {
    id: tree

    property var items: []
    property string table: ""
    property var groupBy: []
    property string labelField: ""
    property string orderBy: ""
    property var levelIcons: []         // an icon's name for each level
    property int openLevels: 0          // how many are open to start with
    property var nodes: null

    property var selected: null         // the chosen node
    property var openedNode: null
    signal changed()                    // the person chose another node
    signal doubleClicked()              // or Enter
    signal opening()                    // openedNode is opening

    readonly property string text: selected ? String(selected.text) : ""
    readonly property var path: { rows; return selectedKey === "" ? [] : keyNames(selectedKey); }
    readonly property var record: selected && selected.record ? selected.record : null
    readonly property int count: rows.length    // the rows showing

    defaultBack: Theme.window
    activeFocusOnTab: !designMode

    // --- the nodes -------------------------------------------------------

    property var roots: []
    property var open: ({})             // key: true or false, once it's been said
    property string selectedKey: ""
    property var rows: []               // the ones that show: { node, key, depth, last, lines, more, open }
    readonly property string gap: "\u0001"

    function childrenOf(node) { return node.children && node.children.length ? node.children : []; }
    function keyOf(parentKey, node) {
        return (parentKey === "" ? "" : parentKey + gap) + String(node.key !== undefined ? node.key : node.text);
    }
    function keyNames(key) {
        var out = [];
        find(function (node, k) {
            if (k === key || key.indexOf(k + gap) === 0)
                out.push(String(node.text));
            return k === key;
        });
        return out;
    }
    // the first node fn(node, key, depth) says yes to: { node, key }, or null
    function find(fn, list, parentKey, depth) {
        list = list || roots;
        for (var i = 0; i < list.length; ++i) {
            var key = keyOf(parentKey || "", list[i]);
            if (fn(list[i], key, depth || 0))
                return { node: list[i], key: key };
            var below = childrenOf(list[i]);
            var hit = below.length ? find(fn, below, key, (depth || 0) + 1) : null;
            if (hit)
                return hit;
        }
        return null;
    }
    function isOpen(key, depth) { return open[key] !== undefined ? open[key] : depth < (designMode ? 99 : openLevels); }

    // lines, each level two more spaces (or a tab) in than the one it's under
    function parsed(lines) {
        var out = [], above = [];
        (lines || []).forEach(function (line) {
            line = String(line).replace(/\t/g, "  ");
            if (line.trim() === "")
                return;
            var depth = Math.min(above.length, Math.floor(/^ */.exec(line)[0].length / 2));
            var node = { text: line.trim(), children: [] };
            (depth === 0 ? out : above[depth - 1].children).push(node);
            above = above.slice(0, depth).concat([node]);
        });
        return out;
    }
    readonly property var db: form && !designMode ? form.db : null
    function fromTable() {
        var info = db.tableInfo(table), fields = {}, labels = {};
        (info.fields || []).forEach(function (f) { fields[f.name] = f; });
        var label = labelField || ((info.fields || [])[0] || {}).name || "id";
        var said = function (record, name) {
            var v = record[name], at = name + gap + v;
            if (labels[at] === undefined)
                labels[at] = tree.display(v, fields[name]);
            return labels[at];
        };
        var out = [], groups = (groupBy || []).filter(function (g) { return String(g).trim() !== ""; });
        var made = {};
        db.select(table, { orderBy: orderBy || label }).forEach(function (record) {
            var list = out, key = "";
            groups.forEach(function (g) {
                var name = said(record, String(g).trim()) || "(none)";
                key += gap + name;
                if (!made[key]) {
                    made[key] = { text: name, children: [], group: true };
                    list.push(made[key]);
                }
                list = made[key].children;
            });
            list.push({ text: said(record, label), key: "#" + record.id, record: record });
        });
        var sort = function (list, depth) {
            if (depth >= groups.length)
                return;
            list.sort(function (a, b) { return a.text.localeCompare(b.text); });
            list.forEach(function (n) { sort(n.children, depth + 1); });
        };
        sort(out, 0);
        return out;
    }

    // read again: the table's records, or the nodes code has changed
    function refresh() {
        roots = nodes ? nodes : table !== "" ? (db ? fromTable() : parsed([table].concat((groupBy || []).map(function (g, i) {
            return new Array(i + 2).join("  ") + g;
        })))) : parsed(items);
        rebuild();
    }
    property bool ready: false
    Component.onCompleted: {
        ready = true;
        refresh();
    }
    onNodesChanged: if (ready) refresh()
    onItemsChanged: if (ready) refresh()
    onTableChanged: if (ready) refresh()
    onGroupByChanged: if (ready) refresh()
    onLabelFieldChanged: if (ready) refresh()
    onOrderByChanged: if (ready) refresh()
    Connections {
        target: tree.table !== "" && !tree.nodes ? tree.db : null
        function onChanged(name) {
            if (name === tree.table)
                tree.refresh();
        }
    }

    // the rows that show, from the nodes and which are open
    function rebuild() {
        var out = [], still = null;
        var walk = function (list, parentKey, depth, lines) {
            list.forEach(function (node, i) {
                var key = keyOf(parentKey, node), below = childrenOf(node), last = i === list.length - 1;
                var more = below.length > 0 || node.lazy === true, on = more && isOpen(key, depth);
                out.push({ node: node, key: key, depth: depth, last: last, lines: lines, more: more, open: on && below.length > 0 });
                if (key === selectedKey)
                    still = node;
                if (on)
                    walk(below, key, depth + 1, lines.concat([!last]));
            });
        };
        walk(roots, "", 0, []);
        if (selectedKey !== "" && !still) {
            var hit = find(function (n, k) { return k === selectedKey; });
            still = hit ? hit.node : null;
            if (!hit)
                selectedKey = "";
        }
        rows = out;
        if (selected !== still)
            selected = still;
    }
    function rowOf(key) {
        for (var i = 0; i < rows.length; ++i) {
            if (rows[i].key === key)
                return i;
        }
        return -1;
    }

    // --- opening and choosing --------------------------------------------

    function setOpen(key, on) {
        var hit = find(function (n, k) { return k === key; });
        if (!hit)
            return false;
        var o = Object.assign({}, open);
        o[key] = !!on;
        open = o;
        if (on && hit.node.lazy === true && !childrenOf(hit.node).length) {
            openedNode = hit.node;
            opening();
        }
        // (what was chosen under it isn't seen now: it is, as Windows 95 did)
        if (!on && selectedKey.indexOf(key + gap) === 0)
            choose(key);
        rebuild();
        return true;
    }
    function setChildren(node, children) {
        node.children = children || [];
        node.lazy = false;
        rebuild();
    }
    // code's way to say one: its path (["Queen", "Jazz"]), its text, or itself
    function located(what) {
        if (Array.isArray(what)) {
            // (each level opened on the way, in case it's lazy)
            var list = roots, key = "", node = null;
            for (var i = 0; i < what.length; ++i) {
                node = list.filter(function (n) { return String(n.text) === String(what[i]); })[0];
                if (!node)
                    return null;
                key = keyOf(key, node);
                if (i < what.length - 1 && node.lazy === true && !childrenOf(node).length)
                    setOpen(key, true);
                list = childrenOf(node);
            }
            return node ? { node: node, key: key } : null;
        }
        return find(function (n) { return n === what || String(n.text) === String(what); });
    }
    function select(what) {
        if (what === null || what === undefined) {
            selectedKey = "";
            rebuild();
            return true;
        }
        var hit = located(what);
        if (!hit)
            return false;
        reveal(hit.key);
        selectedKey = hit.key;
        rebuild();
        view.positionViewAtIndex(Math.max(0, rowOf(hit.key)), ListView.Contain);
        return true;
    }
    function reveal(key) {
        var parts = key.split(gap), o = Object.assign({}, open);
        for (var i = 1; i < parts.length; ++i)
            o[parts.slice(0, i).join(gap)] = true;
        open = o;
    }
    function expand(what) { var hit = located(what); return hit ? (reveal(hit.key), setOpen(hit.key, true)) : false; }
    function collapse(what) { var hit = located(what); return hit ? setOpen(hit.key, false) : false; }
    function expandAll() { every(true); }
    function collapseAll() { every(false); }
    function every(on) {
        var o = {};
        find(function (n, k) {
            if (childrenOf(n).length)
                o[k] = on;
            return false;
        });
        open = o;
        if (!on && selectedKey !== "")
            selectedKey = selectedKey.split(gap)[0];
        rebuild();
    }

    // the person's
    function choose(key) {
        if (key === selectedKey)
            return;
        selectedKey = key;
        rebuild();
        view.positionViewAtIndex(Math.max(0, rowOf(key)), ListView.Contain);
        changed();
    }

    // --- drawn -----------------------------------------------------------

    Bevel {
        anchors.fill: parent
        style: "sunken"
        face: tree.fillColor
    }
    ListView {
        id: view
        x: 2
        y: 2
        width: parent.width - 4 - (bar.needed ? bar.width : 0)
        height: parent.height - 4
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        interactive: !tree.designMode
        topMargin: 2
        model: tree.rows.length
        delegate: Item {
            id: row
            required property int index
            readonly property var entry: tree.rows[index] || ({ node: { text: "" }, key: "", depth: 0, last: true, lines: [], more: false, open: false })
            readonly property bool current: entry.key !== "" && entry.key === tree.selectedKey
            readonly property int boxX: entry.depth * 19 + 9
            readonly property string icon: entry.node.icon || (tree.levelIcons || [])[entry.depth] || ""
            width: view.width
            height: Math.max(18, tree.pixelSize + 5)

            Canvas {
                width: row.boxX + 10
                height: row.height
                property var entry: row.entry
                property color ink: Theme.shadow
                onEntryChanged: requestPaint()
                onInkChanged: requestPaint()
                onPaint: {
                    var ctx = getContext("2d");
                    ctx.clearRect(0, 0, width, height);
                    ctx.fillStyle = ink;
                    var mid = Math.floor(height / 2);
                    function down(x, from, to) { for (var y = from; y < to; y += 2) ctx.fillRect(x, y, 1, 1); }
                    entry.lines.forEach(function (on, c) { if (on) down(c * 19 + 9, 0, height); });
                    down(row.boxX, row.index === 0 ? mid : 0, entry.last ? mid + 1 : height);
                    for (var x = row.boxX; x < row.boxX + 10; x += 2)
                        ctx.fillRect(x, mid, 1, 1);
                }
            }
            Rectangle {
                visible: row.entry.more
                x: row.boxX - 4
                y: Math.floor(row.height / 2) - 4
                width: 9
                height: 9
                color: tree.fillColor
                border.color: Theme.shadow
                Rectangle { x: 2; y: 4; width: 5; height: 1; color: tree.textColor }
                Rectangle { visible: !row.entry.open; x: 4; y: 2; width: 1; height: 5; color: tree.textColor }
            }
            Icon95 {
                id: art
                visible: row.icon !== ""
                x: row.boxX + 11
                anchors.verticalCenter: parent.verticalCenter
                name: row.icon
                enabled: tree.enabled
            }
            Rectangle {
                x: art.visible ? art.x + 19 : row.boxX + 11
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(0, Math.min(label.implicitWidth + 4, row.width - x - 2))
                height: tree.pixelSize + 4
                color: row.current ? Theme.selection : "transparent"
                Text {
                    id: label
                    x: 2
                    width: parent.width - 4
                    anchors.verticalCenter: parent.verticalCenter
                    text: String(row.entry.node.text)
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    color: row.current ? Theme.selectionText : tree.textColor
                    font.family: tree.family
                    font.pixelSize: tree.pixelSize
                    font.bold: tree.fontBold
                    font.italic: tree.fontItalic
                    font.underline: tree.fontUnderline
                }
            }
            MouseArea {
                anchors.fill: parent
                enabled: !tree.designMode
                property bool onBox: false
                onPressed: (event) => {
                    tree.forceActiveFocus();
                    onBox = row.entry.more && Math.abs(event.x - row.boxX) <= 7;
                    if (onBox)
                        tree.setOpen(row.entry.key, !row.entry.open);
                    else
                        tree.choose(row.entry.key);
                }
                onDoubleClicked: {
                    if (onBox)
                        return;
                    if (row.entry.more)
                        tree.setOpen(row.entry.key, !row.entry.open);
                    tree.doubleClicked();
                }
            }
        }
    }
    ScrollBar95 {
        id: bar
        flickable: view
        anchors.right: parent.right
        anchors.rightMargin: 2
        y: 2
        height: parent.height - 4
    }

    Keys.onPressed: (event) => {
        var at = rowOf(selectedKey), row = rows[at], to = -1;
        switch (event.key) {
        case Qt.Key_Down: to = Math.min(rows.length - 1, at + 1); break;
        case Qt.Key_Up: to = Math.max(0, at - 1); break;
        case Qt.Key_Home: to = 0; break;
        case Qt.Key_End: to = rows.length - 1; break;
        case Qt.Key_PageDown: to = Math.min(rows.length - 1, at + Math.floor(view.height / 18)); break;
        case Qt.Key_PageUp: to = Math.max(0, at - Math.floor(view.height / 18)); break;
        case Qt.Key_Right: case Qt.Key_Plus:
            if (row && row.more && !row.open)
                setOpen(row.key, true);
            else if (row && row.open && event.key === Qt.Key_Right)
                to = at + 1;
            break;
        case Qt.Key_Left: case Qt.Key_Minus:
            if (row && row.open)
                setOpen(row.key, false);
            else if (row && row.depth > 0 && event.key === Qt.Key_Left)
                to = rowOf(row.key.split(gap).slice(0, -1).join(gap));
            break;
        case Qt.Key_Return: case Qt.Key_Enter:
            if (row)
                doubleClicked();
            break;
        default:
            return;
        }
        if (to >= 0 && rows[to])
            choose(rows[to].key);
        event.accepted = true;
    }
}
