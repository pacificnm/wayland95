import QtQuick
import Win95Ui

// NumberBox: a number to type, or to step with its up and down arrows (or
// the Up and Down keys, Page Up and Page Down ten steps). What's typed is
// the value as soon as it's a number from Min to Max; on leaving, one
// that's outside is brought inside. With a DataField it shows and changes a
// number field (blank: the field is empty).
//
//   numberBox1.value  blank     changed: the person changed it
AppElement {
    id: box

    property real min: 0
    property real max: 100
    property real value: 0
    property real step: 1
    property int decimals: 0
    property bool thousands: false      // 12,500
    property string suffix: ""          // "kbps", drawn after the number
    property bool readOnly: false
    property bool blank: false
    signal changed()
    signal accepted()

    defaultBack: Theme.window
    activeFocusOnTab: !designMode
    resetProperties: ["value", "blank"]

    // the value as it's written
    readonly property string text: written(value, blank)
    function written(v, none) {
        if (none)
            return "";
        var t = v.toFixed(Math.max(0, Math.min(10, decimals)));
        if (Number(t) === 0)
            t = t.replace("-", "");
        if (!thousands)
            return t;
        var parts = t.split(".");
        parts[0] = parts[0].replace(/\B(?=(\d{3})+$)/g, ",");
        return parts.join(".");
    }
    // a number typed, null for nothing, undefined if it isn't one
    function read(t) {
        t = String(t).replace(/,/g, "").trim();
        if (t === "")
            return null;
        return /^[-+]?(\d+\.?\d*|\.\d+)$/.test(t) ? rounded(Number(t)) : undefined;
    }
    function rounded(v) { return Number(v.toFixed(Math.max(0, Math.min(10, decimals)))); }
    function within(v) { return rounded(Math.max(min, Math.min(Math.max(min, max), v))); }

    onFieldValueChanged: {
        if (!bound)
            return;
        var none = fieldValue === undefined || fieldValue === null || fieldValue === "" || isNaN(Number(fieldValue));
        blank = none;
        if (!none)
            value = Number(fieldValue);
    }
    // the person's: v is a number, or null for nothing (a DataField only)
    function put(v) {
        if (v === null ? blank : !blank && v === value)
            return;
        blank = v === null;
        if (v !== null)
            value = v;
        store(v);
        changed();
    }
    function stepBy(n) {
        if (readOnly || !enabled || designMode)
            return;
        put(within((blank ? 0 : value) + n * (step > 0 ? step : 1)));
        show();
        line.selectAll();
    }
    // what's typed so far: the value too, once it's one it can have
    function typed() {
        var v = read(line.text);
        if (v === null ? bound : v !== undefined && v === within(v))
            put(v);
    }
    // done typing
    function settle() {
        var v = read(line.text);
        if (v === null && bound)
            put(null);
        else if (v !== undefined && v !== null)
            put(within(v));
        show();
    }
    function show() {
        if (line.text !== text)
            line.text = text;
    }
    onTextChanged: if (!line.activeFocus || read(line.text) !== (blank ? null : value)) show()
    function selectAll() { line.selectAll(); }

    Bevel {
        anchors.fill: parent
        style: "sunken"
        face: box.fillColor
    }
    TextInput {
        id: line
        focus: true
        x: 4
        width: tail.x - x - 3
        height: parent.height
        verticalAlignment: TextInput.AlignVCenter
        horizontalAlignment: TextInput.AlignRight
        clip: true
        enabled: !box.designMode
        readOnly: box.readOnly
        selectByMouse: true
        validator: RegularExpressionValidator { regularExpression: box.decimals > 0 ? /[-+]?[\d,]*\.?\d*/ : /[-+]?[\d,]*/ }
        color: box.textColor
        selectionColor: Theme.selection
        selectedTextColor: Theme.selectionText
        font.family: box.family
        font.pixelSize: box.pixelSize
        font.bold: box.fontBold
        font.italic: box.fontItalic
        font.underline: box.fontUnderline
        onTextEdited: box.typed()
        onAccepted: {
            box.settle();
            box.accepted();
        }
        onActiveFocusChanged: {
            if (box.designMode)
                return;
            if (activeFocus)
                selectAll();
            else
                box.settle();
        }
        Component.onCompleted: box.show()
        Keys.onPressed: (event) => {
            var by = event.key === Qt.Key_Up ? 1 : event.key === Qt.Key_Down ? -1
                   : event.key === Qt.Key_PageUp ? 10 : event.key === Qt.Key_PageDown ? -10 : 0;
            if (by !== 0)
                box.stepBy(by);
            event.accepted = by !== 0;
        }
    }
    Text {
        id: tail
        x: arrows.x - (text !== "" ? width + 3 : 0)
        height: parent.height
        verticalAlignment: Text.AlignVCenter
        text: box.suffix
        textFormat: Text.PlainText
        color: box.textColor
        font: line.font
    }
    SpinArrows95 {
        id: arrows
        anchors.right: parent.right
        anchors.rightMargin: Theme.flat ? 1 : 2
        y: Theme.flat ? 1 : 2
        height: parent.height - 2 * y
        enabled: box.enabled && !box.readOnly && !box.designMode
        onStepped: (by) => {
            if (!line.activeFocus)
                line.forceActiveFocus();
            box.stepBy(by);
        }
    }
    WheelHandler {
        enabled: line.activeFocus && !box.readOnly
        onWheel: (event) => box.stepBy(event.angleDelta.y > 0 ? 1 : -1)
    }
}
