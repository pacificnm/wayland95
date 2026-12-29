import QtQuick
import QtQuick.Window
import Win95Ui
import "netmocks.js" as NetMocks

// View > Network: every request the running app makes (its APIs, App.http),
// as it makes them: when, what, the answer's status and how long it took;
// the one chosen in full below (headers and bodies, keys and passwords hidden).
// StudioTools.network brings each one; add(entry). Copyable: Ctrl+C in the
// list copies the chosen request in full, the text below is selectable, and
// right-click either for Copy, Copy Address, Copy All. The Studio keeps what
// it shows for the Assistant too (its studio_output tool).
Window {
    id: net
    title: "Network - " + appName
    width: 760
    height: 520
    minimumWidth: 420
    minimumHeight: 260
    color: Theme.face
    visible: false

    property string appName: ""
    property var entries: []
    property int current: -1
    readonly property var chosen: current >= 0 && current < entries.length ? entries[current] : null

    function add(entry) {
        var list = entries;
        list.push(entry);
        if (list.length > 500) {
            list.splice(0, list.length - 500);
            current = Math.max(-1, current - 1);
        }
        entries = list;
        // (following the newest, unless one further up is being read)
        if (current < 0 || current === entries.length - 2)
            listView.positionViewAtEnd();
    }
    // the answers the app got, as a test's own (netmocks.js)
    function mocksText() {
        return NetMocks.mocksText(entries, appName, new Date().toLocaleString(Qt.locale(), "yyyy-MM-dd hh:mm"));
    }
    property string toolNote: ""
    function clear() {
        entries = [];
        current = -1;
    }
    function statusText(e) {
        if (!e.status)
            return e.error ? "failed" : "-";
        return String(e.status);
    }
    function statusColor(e) {
        return !e.status || e.status >= 400 ? Theme.onWindow("#c00000") : e.status >= 300 ? Theme.onWindow("#806000") : Theme.text;
    }
    function pretty(body) {
        if (!body)
            return "(nothing)";
        try {
            return JSON.stringify(JSON.parse(body), null, 2);
        } catch (e) {
            return body;
        }
    }
    function headersText(h) {
        var out = [];
        for (var k in h)
            out.push(k + ": " + h[k]);
        return out.length ? out.join("\n") : "(none)";
    }
    function details(e) {
        if (!e)
            return "Choose a request above to see it in full.";
        var lines = [e.method + " " + e.url,
                     "Status: " + statusText(e) + (e.error ? "  (" + e.error + ")" : "") + "    " + e.ms + " ms"
                     + (e.attempts > 1 ? "    tried " + e.attempts + " times" : "")
                     + (e.mocked ? "    answered by the test" : "")
                     + (e.proxy ? "    through the proxy " + e.proxy : ""),
                     "",
                     "--- Sent", headersText(e.requestHeaders || {})];
        if (e.requestBody)
            lines.push("", pretty(e.requestBody));
        lines.push("", "--- Answer", headersText(e.responseHeaders || {}), "", pretty(e.responseBody));
        return lines.join("\n");
    }

    Shortcut { sequence: "Escape"; onActivated: net.close() }

    // every request in full, one after another
    function allText() {
        return entries.map(function (e, i) {
            return "#" + (i + 1) + " " + (e.time || "") + " " + (e.source === "http" ? "App.http" : e.source) + "\n" + details(e);
        }).join("\n\n========\n\n");
    }
    function rowMenu(item, mx, my) {
        listView.forceActiveFocus();
        var e = chosen;
        var p = item.mapToItem(popup, mx, my);
        popup.popup(p.x, p.y, [
            { text: "&Copy Request", shortcut: "Ctrl+C", enabled: e !== null, action: function () { StudioTools.copyText(net.details(e)); } },
            { text: "Copy A&ddress", enabled: e !== null, action: function () { StudioTools.copyText(e.url); } },
            { text: "Copy &Answer", enabled: e !== null && !!e.responseBody, action: function () { StudioTools.copyText(net.pretty(e.responseBody)); } },
            { separator: true },
            { text: "Copy A&ll Requests", enabled: net.entries.length > 0, action: function () { StudioTools.copyText(net.allText()); } },
        ]);
    }
    function detailMenu(mx, my) {
        detailText.forceActiveFocus();
        var p = detailText.mapToItem(popup, mx, my);
        popup.popup(p.x, p.y, [
            { text: "&Copy", shortcut: "Ctrl+C", enabled: detailText.selectedText !== "", action: function () { detailText.copy(); } },
            { text: "Copy A&ll", enabled: net.chosen !== null, action: function () { StudioTools.copyText(detailText.text); } },
            { separator: true },
            { text: "Select &All", shortcut: "Ctrl+A", action: function () { detailText.forceActiveFocus(); detailText.selectAll(); } },
        ]);
    }

    // the tool bar: Clear, and how many
    Row {
        x: 6; y: 4; spacing: 4; height: 26
        ToolButton95 { height: 24; text: "Clear"; onClicked: { net.clear(); net.toolNote = ""; } }
        ToolButton95 {
            height: 24
            text: "Copy All"
            enabled: net.entries.length > 0
            onClicked: {
                StudioTools.copyText(net.allText());
                net.toolNote = "Copied " + net.entries.length + (net.entries.length === 1 ? " request" : " requests") + " in full.";
            }
        }
        ToolButton95 {
            height: 24
            text: "Copy as Test Mocks"
            enabled: net.entries.length > 0
            onClicked: {
                var m = net.mocksText();
                StudioTools.copyText(m.text);
                net.toolNote = m.count ? "Copied " + m.count + (m.count === 1 ? " answer" : " answers")
                                         + " as Test.mockApi lines: paste them at the start of a test."
                                       : "No answers to copy (the test's own aren't).";
            }
        }
        Label95 {
            height: 24
            leftPadding: 8
            color: Theme.shadow
            text: net.toolNote !== "" ? net.toolNote : net.entries.length === 0
                  ? "Nothing yet: the requests the app makes while it runs (Run > Start) come here."
                  : net.entries.length + (net.entries.length === 1 ? " request" : " requests")
                    + (net.entries.filter(function (e) { return !e.status || e.status >= 400; }).length
                       ? ", " + net.entries.filter(function (e) { return !e.status || e.status >= 400; }).length + " failed" : "")
        }
    }

    // the requests
    readonly property int listHeight: Math.round((height - 40) * 0.45)
    Bevel { id: listFrame; x: 6; y: 34; width: net.width - 12; height: net.listHeight; style: "sunken"; face: Theme.window }
    Row {
        id: heads
        x: 8; y: 36
        height: 18
        Repeater {
            model: [{ t: "Time", w: 64 }, { t: "API", w: 80 }, { t: "Method", w: 58 }, { t: "Status", w: 54 }, { t: "ms", w: 50 },
                    { t: "Address", w: net.width - 16 - 306 }]
            delegate: Item {
                required property var modelData
                width: modelData.w; height: 18
                Bevel { anchors.fill: parent; style: "raised" }
                Label95 { x: 4; height: parent.height; width: parent.width - 6; elide: Text.ElideRight; text: modelData.t }
            }
        }
    }
    ListView {
        id: listView
        x: 8; y: 55
        width: listFrame.width - 4 - (listBar.needed ? listBar.width : 0)
        height: listFrame.height - 23
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        model: net.entries
        delegate: Rectangle {
            id: row
            required property var modelData
            required property int index
            readonly property bool picked: net.current === index
            width: listView.width
            height: 17
            color: picked ? Theme.selection : "transparent"
            Row {
                height: parent.height
                Repeater {
                    model: [{ t: row.modelData.time || "", w: 64 }, { t: row.modelData.source === "http" ? "App.http" : row.modelData.source, w: 80 },
                            { t: row.modelData.method, w: 58 }, { t: net.statusText(row.modelData), w: 54, status: true },
                            { t: String(row.modelData.ms), w: 50 }, { t: row.modelData.url, w: listView.width - 306 }]
                    delegate: Text {
                        required property var modelData
                        width: modelData.w
                        height: 17
                        leftPadding: 4
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSize
                        text: modelData.t
                        color: row.picked ? Theme.selectionText : modelData.status ? net.statusColor(row.modelData) : Theme.text
                    }
                }
            }
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onClicked: (mouse) => {
                    net.current = row.index;
                    listView.forceActiveFocus();
                    if (mouse.button === Qt.RightButton)
                        net.rowMenu(row, mouse.x, mouse.y);
                }
            }
        }
        Keys.onUpPressed: net.current = Math.max(0, net.current - 1)
        Keys.onDownPressed: net.current = Math.min(net.entries.length - 1, net.current + 1)
        Keys.onPressed: (event) => {
            if (event.matches(StandardKey.Copy) && net.chosen) {
                StudioTools.copyText(net.details(net.chosen));
                event.accepted = true;
            }
        }
    }
    ScrollBar95 { id: listBar; flickable: listView; x: listFrame.x + listFrame.width - width - 2; y: 36; height: listFrame.height - 4 }

    // the one chosen, in full
    Bevel { id: detailFrame; x: 6; y: listFrame.y + listFrame.height + 6; width: net.width - 12; height: net.height - y - 6; style: "sunken"; face: Theme.window }
    Flickable {
        id: detailView
        x: detailFrame.x + 4; y: detailFrame.y + 3
        width: detailFrame.width - 8 - (detailBar.needed ? detailBar.width : 0)
        height: detailFrame.height - 6
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        contentHeight: detailText.height
        contentWidth: width
        TextEdit {
            id: detailText
            width: detailView.width
            readOnly: true
            selectByMouse: true
            selectByKeyboard: true
            persistentSelection: true // through its right-click menu
            selectionColor: Theme.selection
            selectedTextColor: Theme.selectionText
            wrapMode: TextEdit.WrapAnywhere
            textFormat: TextEdit.PlainText
            font.family: Theme.monoFamily
            font.pixelSize: Theme.fontSize
            color: net.chosen ? Theme.text : Theme.shadow
            text: net.details(net.chosen)
            HoverHandler { cursorShape: Qt.IBeamCursor }
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.RightButton
                onClicked: (mouse) => net.detailMenu(mouse.x, mouse.y)
            }
        }
    }
    ScrollBar95 { id: detailBar; flickable: detailView; x: detailFrame.x + detailFrame.width - width - 2; y: detailFrame.y + 2; height: detailFrame.height - 4 }

    Menu95 { id: popup }
}
