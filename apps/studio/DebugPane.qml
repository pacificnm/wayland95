import QtQuick
import Win95Ui
import Win95Studio

// Beside Output while an app runs with breakpoints: where it's paused, going
// on a line at a time, and what its variables hold. An object opens with its +;
// "Look at" takes any JavaScript (form.record.Name, list.length), kept at the
// top and worked out again each time it pauses.
Item {
    id: pane

    property var studio
    property alias frame: calls.currentIndex
    // [{ path, name, text, type, more, open, depth, watch }]
    property var rows: []
    property var watches: []
    property var asked: ({}) // evaluate's number -> what to do with its answer

    readonly property var frames: AppDebugger.frames
    function placeText(f) {
        if (!f)
            return "";
        return (f.form === "_shared" ? "Shared Code" : f.form + ", " + f.what) + (f.name ? ", " + f.name : "") + ", line " + f.line;
    }
    function refresh() {
        asked = {};
        if (AppDebugger.paused)
            AppDebugger.readVariables(frame);
        else
            rows = [];
    }
    function ask(expression, then) {
        var id = AppDebugger.evaluate(frame, expression);
        asked[id] = then;
    }
    function row(path, v, depth, watch) {
        return { path: path, name: watch ? path : v.name, text: v.text || "", type: v.type || "", more: !!v.more, open: false, depth: depth, watch: !!watch };
    }
    function inside(path, name) {
        return "(" + path + ")" + (/^[A-Za-z_$][\w$]*$/.test(name) ? "." + name : "[" + JSON.stringify(name) + "]");
    }
    // the row of a path, and how many rows are in it
    function indexOf(path, watch) {
        for (var i = 0; i < rows.length; ++i) {
            if (rows[i].path === path && rows[i].watch === watch)
                return i;
        }
        return -1;
    }
    function toggle(index) {
        var r = rows[index];
        if (!r || !r.more)
            return;
        var list = rows.slice();
        if (r.open) {
            var end = index + 1;
            while (end < list.length && list[end].depth > r.depth)
                ++end;
            list.splice(index + 1, end - index - 1);
            list[index] = Object.assign({}, r, { open: false });
            rows = list;
            return;
        }
        var place = frame;
        ask(r.path, function (v) {
            var at = pane.rows.indexOf(r);
            if (at < 0 || place !== pane.frame)
                return;
            var now = pane.rows.slice(), more = (v.children || []).slice(0, 500);
            now[at] = Object.assign({}, r, { open: true });
            now.splice.apply(now, [at + 1, 0].concat(more.map(function (c) { return pane.row(pane.inside(r.path, c.name), c, r.depth + 1); })));
            pane.rows = now;
        });
    }
    function lookAt(expression) {
        expression = expression.trim();
        if (expression === "")
            return;
        watches = watches.filter(function (w) { return w !== expression; }).concat([expression]);
        refresh();
    }
    function forget(expression) {
        watches = watches.filter(function (w) { return w !== expression; });
        refresh();
    }
    // an array or a small object in a few words: [1, 2, 3], { Name: "Ann" }
    function peek(r) {
        ask(r.path, function (v) {
            var at = pane.rows.indexOf(r);
            if (at < 0 || !v.ok)
                return;
            var kids = v.children || [], list = kids.length > 0 && kids.every(function (k, i) { return k.name === String(i); });
            var words = kids.slice(0, 8).map(function (k) { return (list ? "" : k.name + ": ") + k.text; }).join(", ") + (kids.length > 8 ? ", ..." : "");
            var now = pane.rows.slice();
            now[at] = Object.assign({}, r, { text: list ? "[" + words + "]" : "{ " + words + " }" });
            pane.rows = now;
        });
    }

    onFrameChanged: refresh()
    Connections {
        target: AppDebugger
        function onPausedChanged() {
            if (calls.currentIndex !== 0)
                calls.currentIndex = 0; // (reads them)
            else
                pane.refresh();
        }
        function onVariables(frame, list) {
            if (frame !== pane.frame)
                return;
            pane.rows = list.map(function (v) { return pane.row(v.name, v, 0); });
            pane.rows.filter(function (r) { return r.more; }).slice(0, 40).forEach(pane.peek);
            pane.watches.slice().reverse().forEach(function (w) {
                pane.ask(w, function (v) {
                    var r = pane.row(w, v, 0, true);
                    if (!v.ok)
                        r.type = "error";
                    pane.rows = [r].concat(pane.rows);
                    if (r.more)
                        pane.peek(r);
                });
            });
        }
        function onEvaluated(id, value) {
            var then = pane.asked[id];
            delete pane.asked[id];
            if (then)
                then(value);
        }
    }

    Rectangle {
        width: parent.width
        height: 18
        color: Theme.titleActiveStart
        Label95 {
            x: 4
            width: parent.width - 8
            height: parent.height
            elide: Text.ElideRight
            color: Theme.titleActiveText
            font.bold: true
            text: !AppDebugger.paused ? "Running"
                : AppDebugger.reason === "error" ? "Paused: an error, here"
                : AppDebugger.reason === "breakpoint" ? "Paused at a breakpoint" : "Paused"
        }
    }
    Row {
        id: buttons
        y: 21
        spacing: 2
        ToolButton95 { height: 22; text: "Continue"; enabled: AppDebugger.paused; onClicked: AppDebugger.resume() }
        ToolButton95 { height: 22; text: "Pause"; enabled: !AppDebugger.paused; onClicked: AppDebugger.pause() }
        ToolButton95 { height: 22; text: "Step Into"; enabled: AppDebugger.paused; onClicked: AppDebugger.stepInto() }
        ToolButton95 { height: 22; text: "Step Over"; enabled: AppDebugger.paused; onClicked: AppDebugger.stepOver() }
        ToolButton95 { height: 22; text: "Step Out"; enabled: AppDebugger.paused; onClicked: AppDebugger.stepOut() }
    }
    ComboBox95 {
        id: calls
        x: 0
        y: 46
        width: parent.width
        popupMenu: pane.studio.popupMenu
        model: AppDebugger.paused ? pane.frames.map(pane.placeText) : [""]
        currentIndex: 0
        onActivated: (index) => {
            currentIndex = index;
            pane.studio.showPlace(pane.frames[index]);
        }
    }

    Bevel { y: 70; width: parent.width; height: parent.height - 70 - 24; style: "sunken"; face: Theme.window }
    ListView {
        id: list
        x: 2
        y: 72
        width: parent.width - 4 - (bar.needed ? bar.width : 0)
        height: parent.height - 72 - 26
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: pane.rows
        delegate: Item {
            id: line
            required property var modelData
            required property int index
            readonly property int indent: 4 + modelData.depth * 14
            width: list.width
            height: 17
            Rectangle {
                visible: line.modelData.more
                x: line.indent
                y: 4
                width: 9
                height: 9
                color: Theme.window
                border.color: Theme.shadow
                Rectangle { x: 2; y: 4; width: 5; height: 1; color: Theme.text }
                Rectangle { visible: !line.modelData.open; x: 4; y: 2; width: 1; height: 5; color: Theme.text }
            }
            Label95 {
                id: nameText
                x: line.indent + 14
                width: Math.max(60, Math.min(implicitWidth, line.width * 0.5))
                height: parent.height
                elide: Text.ElideRight
                color: Theme.text
                font.bold: line.modelData.watch
                text: line.modelData.name
            }
            Label95 {
                x: Math.max(nameText.x + nameText.width + 8, 130)
                width: line.width - x - (line.modelData.watch ? 18 : 2)
                height: parent.height
                elide: Text.ElideRight
                color: line.modelData.type === "error" ? Theme.onWindow("#c00000") : Theme.text
                font.family: Theme.monoFamily
                text: line.modelData.text.replace(/\n/g, " ")
            }
            MouseArea { anchors.fill: parent; onClicked: pane.toggle(line.index) }
            Label95 {
                visible: line.modelData.watch
                anchors.right: parent.right
                anchors.rightMargin: 4
                height: parent.height
                color: Theme.text
                text: "×"
                MouseArea { anchors.fill: parent; anchors.margins: -3; onClicked: pane.forget(line.modelData.path) }
            }
        }
        Label95 {
            visible: AppDebugger.paused && pane.rows.length === 0
            x: 6
            y: 2
            color: Theme.disabledText !== undefined ? Theme.disabledText : Theme.shadow
            text: "No variables here."
        }
    }
    ScrollBar95 { id: bar; flickable: list; anchors.right: parent.right; anchors.rightMargin: 2; y: list.y; height: list.height }

    Label95 { x: 2; y: parent.height - 21; height: 21; text: "Look at:" }
    TextField95 {
        id: look
        x: 52
        y: parent.height - 21
        width: parent.width - 52
        height: 21
        enabled: AppDebugger.paused
        onAccepted: {
            pane.lookAt(text);
            text = "";
        }
    }
}
