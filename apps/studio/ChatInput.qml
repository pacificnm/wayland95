import QtQuick
import Win95Ui

// What to ask the Assistant: a sunken white box that wraps, one line high to
// start, growing with what's typed up to `maxLines`, then scrolling. Enter
// sends (submitted); Shift+Enter starts a new line. `keyHook(event)` sees
// each key first (Paste, PageUp...): true takes it.
FocusScope {
    id: box

    property alias text: edit.text
    property alias edit: edit
    property int maxLines: 6
    property int minHeight: 23
    property string placeholder: ""
    property var keyHook: null

    signal submitted()

    readonly property real lineHeight: metrics.height
    readonly property real wanted: Math.min(edit.contentHeight, lineHeight * maxLines) + edit.topPadding + edit.bottomPadding + 4
    // more than maxLines: the scroll bar shows (set after layout, not bound:
    // the bar narrows the text, which wraps it again)
    property bool overflowing: false
    function checkOverflow() { overflowing = edit.contentHeight > lineHeight * maxLines + 1; }
    implicitHeight: Math.max(minHeight, Math.ceil(wanted))
    implicitWidth: 200

    FontMetrics { id: metrics; font: edit.font }

    Bevel {
        anchors.fill: parent
        style: "sunken"
        face: box.enabled ? Theme.window : Theme.face
    }
    Flickable {
        id: flick
        x: 2
        y: 2
        width: parent.width - 4 - (box.overflowing ? bar.width : 0)
        height: parent.height - 4
        clip: true
        interactive: false
        boundsBehavior: Flickable.StopAtBounds
        contentWidth: width
        contentHeight: edit.implicitHeight
        function ensureVisible(r) {
            if (contentY >= r.y)
                contentY = r.y;
            else if (contentY + height <= r.y + r.height)
                contentY = r.y + r.height - height;
        }
        TextEdit {
            id: edit
            width: flick.width
            leftPadding: 3
            rightPadding: 3
            topPadding: 2
            bottomPadding: 2
            focus: true
            selectByMouse: true
            persistentSelection: true // through its right-click menu
            wrapMode: TextEdit.Wrap
            textFormat: TextEdit.PlainText
            color: box.enabled ? Theme.text : Theme.shadow
            selectionColor: Theme.selection
            selectedTextColor: Theme.selectionText
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSize
            onCursorRectangleChanged: if (activeFocus) flick.ensureVisible(cursorRectangle)
            onContentHeightChanged: Qt.callLater(box.checkOverflow)
            Keys.onPressed: (event) => {
                if (box.keyHook && box.keyHook(event)) {
                    event.accepted = true;
                    return;
                }
                if (event.key !== Qt.Key_Return && event.key !== Qt.Key_Enter)
                    return;
                event.accepted = true;
                if (event.modifiers & Qt.ShiftModifier) {
                    // (a plain newline: TextEdit's own is a line separator)
                    if (edit.selectedText !== "")
                        edit.remove(edit.selectionStart, edit.selectionEnd);
                    edit.insert(edit.cursorPosition, "\n");
                } else if (!(event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))) {
                    box.submitted();
                }
            }
            Text {
                visible: edit.text === "" && !edit.activeFocus
                x: edit.leftPadding
                y: edit.topPadding
                width: edit.width - edit.leftPadding - edit.rightPadding
                elide: Text.ElideRight
                text: box.placeholder
                color: Theme.shadow
                font: edit.font
            }
        }
        WheelHandler {
            onWheel: (event) => {
                flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height,
                                                      flick.contentY - event.angleDelta.y / 120 * box.lineHeight * 3));
            }
        }
    }
    ScrollBar95 {
        id: bar
        visible: box.overflowing
        flickable: flick
        anchors.right: parent.right
        anchors.rightMargin: 2
        y: 2
        height: parent.height - 4
        stepSize: box.lineHeight
    }
}
