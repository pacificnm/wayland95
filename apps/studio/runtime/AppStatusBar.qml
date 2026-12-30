import QtQuick
import Win95Ui

// StatusBar: messages and counts along the bottom of the form, in sunken
// panels. `panels` is the text of each as the form opens, with its width
// ("0 songs:120"); one without a width shares what's left. Code says the
// rest: statusBar1.text = "Ready" (the first), statusBar1.setText(1, "12 songs").
AppElement {
    id: bar
    docked: true

    property var panels: []
    property bool showGrip: true
    property int panel: -1          // the one clicked last
    signal clicked()

    readonly property var entries: (panels || []).map(function (p) {
        var m = /^(.*):\s*(\d+)\s*$/.exec(String(p));
        return m ? { text: m[1], width: Number(m[2]) } : { text: String(p), width: 0 };
    })
    readonly property int count: entries.length
    property var texts: ({})        // what code has said since
    property string text: ""        // the first panel's
    onTextChanged: if (textOf(0) !== text) setText(0, text)
    onEntriesChanged: text = textOf(0)

    function textOf(i) { return texts[i] !== undefined ? texts[i] : entries[i] ? entries[i].text : ""; }
    function setText(i, value) {
        if (!(i >= 0 && i < count))
            return false;
        var t = Object.assign({}, texts);
        t[i] = value === undefined || value === null ? "" : String(value);
        texts = t;
        if (i === 0)
            text = t[0];
        return true;
    }
    function resetValue() {
        texts = {};
        text = textOf(0);
    }
    function click(i) {
        if (designMode || !(i >= 0 && i < count))
            return;
        panel = i;
        clicked();
    }

    // each panel's place: the ones with no width share the rest
    readonly property var places: {
        var fixed = 0, sharing = 0, x = 0;
        entries.forEach(function (e) { if (e.width > 0) fixed += e.width; else ++sharing; });
        var rest = Math.max(0, width - fixed - 2 * (count - 1));
        return entries.map(function (e) {
            var w = e.width > 0 ? e.width : Math.floor(rest / sharing), at = x;
            x += w + 2;
            return { x: at, width: w };
        });
    }

    Rectangle { anchors.fill: parent; color: bar.fillColor }
    Repeater {
        model: bar.count
        delegate: Bevel {
            id: pane
            required property int index
            readonly property var place: bar.places[index] || { x: 0, width: 0 }
            x: place.x
            y: 2
            width: place.width
            height: bar.height - 2
            style: "thinSunken"
            face: bar.fillColor
            Text {
                x: 4
                width: parent.width - 8 - (grip.visible && pane.index === bar.count - 1 ? 12 : 0)
                anchors.verticalCenter: parent.verticalCenter
                text: { bar.texts; return bar.textOf(pane.index); }
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: bar.textColor
                font.family: bar.family
                font.pixelSize: bar.pixelSize
                font.bold: bar.fontBold
                font.italic: bar.fontItalic
                font.underline: bar.fontUnderline
            }
            MouseArea {
                anchors.fill: parent
                enabled: !bar.designMode
                onClicked: bar.click(pane.index)
            }
        }
    }
    Loader {
        id: grip
        visible: active
        active: bar.showGrip && (bar.designMode || (bar.form !== null && bar.form.resizable))
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 1
        sourceComponent: SizeGrip95 {}
    }
}
