import QtQuick
import Win95Ui
import Win95Files

// Move To Folder... / Copy To Folder... (the right-click menu, Edit): the
// Browse for Folder box. The folders as a tree (FolderTreeModel: home open,
// then the File System) with Win95's dotted lines and +/- boxes; Make New
// Folder makes one in the folder chosen and lets you name it.
//
//   BrowseForFolderDialog { id: browse; transientParent: window
//       onChosen: (path, copy) => ... }
//   browse.openFor("'notes.txt'", false, startFolder)
DialogWindow95 {
    id: dialog

    property bool copy: false
    property string what: "" // "'notes.txt'" or "these 3 items"
    property int renameRow: -1
    property string typeAhead: ""
    signal chosen(string path, bool copy)
    signal failed(string title, string message)

    title: "Browse for Folder"
    width: 320
    height: 340
    keysClose: renameRow < 0

    function openFor(whatText, copying, startPath) {
        what = whatText;
        copy = copying;
        renameRow = -1;
        tree.reset();
        var row = tree.reveal(startPath);
        setCurrent(row >= 0 ? row : 0);
        show();
        list.forceActiveFocus();
    }

    function setCurrent(row) {
        list.currentIndex = row;
        if (row >= 0)
            list.positionViewAtIndex(row, ListView.Contain);
    }

    readonly property string chosenPath: tree.pathAt(list.currentIndex)
    readonly property bool canChoose: list.currentIndex >= 0 && tree.count > 0 && tree.isWritable(list.currentIndex)

    function done() {
        if (renameRow >= 0 || !canChoose)
            return;
        var path = chosenPath;
        close();
        chosen(path, copy);
    }
    onAccepted: done()

    function makeFolder() {
        var row = list.currentIndex;
        if (row < 0)
            return;
        var made = tree.makeFolder(row);
        if (made < 0) {
            failed("Error Creating Folder", tree.errorString());
            return;
        }
        setCurrent(made);
        renameRow = made;
    }

    function startRename() {
        if (list.currentIndex >= 0 && tree.parentRow(list.currentIndex) >= 0)
            renameRow = list.currentIndex;
    }

    function commitRename(row, text) {
        // (a row going away has index -1: not the one being named)
        if (row < 0 || renameRow !== row)
            return;
        renameRow = -1;
        var parentPath = tree.pathAt(tree.parentRow(row));
        if (!tree.rename(row, text)) {
            failed("Error Renaming Folder", tree.errorString());
        } else {
            var at = tree.reveal(parentPath.replace(/\/$/, "") + "/" + text.trim());
            if (at >= 0)
                setCurrent(at);
        }
        list.forceActiveFocus();
    }

    function cancelRename() {
        renameRow = -1;
        list.forceActiveFocus();
    }

    function handleKey(event) {
        var row = list.currentIndex;
        var k = event.key;
        if (k === Qt.Key_Up) setCurrent(Math.max(0, row - 1));
        else if (k === Qt.Key_Down) setCurrent(Math.min(tree.count - 1, row + 1));
        else if (k === Qt.Key_Home) setCurrent(0);
        else if (k === Qt.Key_End) setCurrent(tree.count - 1);
        else if (k === Qt.Key_PageUp) setCurrent(Math.max(0, row - 10));
        else if (k === Qt.Key_PageDown) setCurrent(Math.min(tree.count - 1, row + 10));
        else if (k === Qt.Key_Right || k === Qt.Key_Plus) {
            // open it; open already: into its first folder
            var it = list.currentItem;
            if (!it) return;
            if (!it.expanded) tree.expand(row);
            else if (k === Qt.Key_Right && it.hasChildren) setCurrent(row + 1);
        } else if (k === Qt.Key_Left || k === Qt.Key_Minus) {
            // close it; closed already: up to the folder it's in
            var cur = list.currentItem;
            if (!cur) return;
            if (cur.expanded) tree.collapse(row);
            else if (k === Qt.Key_Left && tree.parentRow(row) >= 0) setCurrent(tree.parentRow(row));
        } else if (k === Qt.Key_F2) startRename();
        else if (event.text.length === 1 && event.text > " " && !(event.modifiers & (Qt.ControlModifier | Qt.AltModifier))) {
            typeAhead += event.text;
            typeAheadReset.restart();
            var found = tree.findNextByPrefix(typeAhead, typeAhead.length > 1 ? row - 1 : row);
            if (found >= 0)
                setCurrent(found);
        } else {
            return;
        }
        event.accepted = true;
    }

    Timer {
        id: typeAheadReset
        interval: 1000
        onTriggered: dialog.typeAhead = ""
    }

    FolderTreeModel { id: tree }

    // Alt+M: Make New Folder (its underlined M)
    Shortcut {
        sequence: "Alt+M"
        enabled: dialog.canChoose && dialog.renameRow < 0
        onActivated: dialog.makeFolder()
    }

    Text {
        id: prompt
        x: 12
        y: 10
        width: dialog.width - 24
        wrapMode: Text.Wrap
        text: "Select the place where you want to " + (dialog.copy ? "copy " : "move ") + dialog.what
              + ". Then click the " + (dialog.copy ? "Copy" : "Move") + " button."
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
    }

    Bevel {
        id: well
        x: 12
        y: prompt.y + prompt.height + 8
        width: dialog.width - 24
        height: dialog.height - y - 23 - 12 - 10
        style: "sunken"
        face: Theme.window

        Item {
            anchors.fill: parent
            anchors.margins: 2
            clip: true

            MouseArea {
                anchors.fill: parent
                onPressed: list.forceActiveFocus()
                onWheel: (wheel) => treeBar.scrollBy(-wheel.angleDelta.y / 120 * 54)
            }

            ListView {
                id: list
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: treeBar.visible ? treeBar.left : parent.right
                interactive: false
                currentIndex: -1
                model: tree
                topMargin: 2
                Keys.onPressed: (event) => dialog.handleKey(event)

                delegate: Item {
                    id: node
                    required property int index
                    required property string name
                    required property int depth
                    required property bool expanded
                    required property bool hasChildren
                    required property bool last
                    required property var lines
                    required property string iconKind

                    readonly property bool isCurrent: list.currentIndex === index
                    readonly property bool editing: index >= 0 && dialog.renameRow === index
                    readonly property int indent: 19
                    // the column of this folder's own +/- box (its line)
                    readonly property real boxX: depth * indent + 9

                    width: list.width
                    height: 18

                    // the dotted lines: the levels above that go on, and
                    // this one's to its +/- box
                    Canvas {
                        id: linesCanvas
                        width: node.boxX + 10
                        height: node.height
                        property var linesNow: node.lines
                        property bool lastNow: node.last
                        onLinesNowChanged: requestPaint()
                        onLastNowChanged: requestPaint()
                        onPaint: {
                            var ctx = getContext("2d");
                            ctx.clearRect(0, 0, width, height);
                            ctx.fillStyle = Theme.shadow;
                            var mid = Math.floor(height / 2);
                            function vline(x, y0, y1) { for (var y = y0; y < y1; y += 2) ctx.fillRect(x, y, 1, 1); }
                            for (var c = 0; c < node.lines.length; ++c)
                                if (node.lines[c])
                                    vline(c * node.indent + 9, 0, height);
                            var x = Math.floor(node.boxX);
                            vline(x, node.index === 0 ? mid : 0, node.last ? mid + 1 : height);
                            for (var xx = x; xx < x + 10; xx += 2)
                                ctx.fillRect(xx, mid, 1, 1);
                        }
                    }

                    // the +/- box: opens and closes it
                    Rectangle {
                        visible: node.hasChildren
                        x: node.boxX - 4
                        y: Math.floor(node.height / 2) - 4
                        width: 9
                        height: 9
                        color: Theme.window
                        border.color: Theme.shadow
                        Rectangle { x: 2; y: 4; width: 5; height: 1; color: Theme.text }
                        Rectangle { visible: !node.expanded; x: 4; y: 2; width: 1; height: 5; color: Theme.text }
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -3
                            onPressed: {
                                list.forceActiveFocus();
                                tree.toggle(node.index);
                            }
                        }
                    }

                    FileIcon95 {
                        id: icon
                        x: node.boxX + 11
                        anchors.verticalCenter: parent.verticalCenter
                        size: 16
                        kind: node.iconKind
                        selected: node.isCurrent
                    }

                    Rectangle {
                        id: nameBox
                        visible: !node.editing
                        x: icon.x + icon.width + 3
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(nameText.implicitWidth + 4, node.width - x - 2)
                        height: 15
                        color: node.isCurrent ? Theme.selection : "transparent"
                        Text {
                            id: nameText
                            x: 2
                            width: parent.width - 4
                            anchors.verticalCenter: parent.verticalCenter
                            text: node.name
                            elide: Text.ElideRight
                            color: node.isCurrent ? Theme.selectionText : Theme.text
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSize
                        }
                        Loader {
                            anchors.fill: parent
                            active: node.isCurrent && list.activeFocus
                            sourceComponent: FocusRect95 { color: "#ffff80" }
                        }
                    }

                    // the name, edited in place (Make New Folder, F2)
                    Rectangle {
                        id: editor
                        visible: node.editing
                        x: nameBox.x
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.max(80, Math.min(node.width - x - 2, input.contentWidth + 12))
                        height: 16
                        color: Theme.window
                        border.color: Theme.dark
                        onVisibleChanged: if (visible) {
                            input.text = node.name;
                            input.selectAll();
                            input.forceActiveFocus();
                        }
                        TextInput {
                            id: input
                            x: 2
                            y: 1
                            width: parent.width - 4
                            clip: true
                            selectByMouse: true
                            color: Theme.text
                            selectionColor: Theme.selection
                            selectedTextColor: Theme.selectionText
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSize
                            onAccepted: dialog.commitRename(node.index, text)
                            Keys.onEscapePressed: dialog.cancelRename()
                            onActiveFocusChanged: if (!activeFocus && node.editing) dialog.commitRename(node.index, text)
                        }
                    }

                    MouseArea {
                        x: icon.x
                        width: nameBox.x + nameBox.width - icon.x
                        height: parent.height
                        enabled: !node.editing
                        onPressed: {
                            list.forceActiveFocus();
                            dialog.setCurrent(node.index);
                        }
                        onDoubleClicked: tree.toggle(node.index)
                    }
                }
            }

            ScrollBar95 {
                id: treeBar
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                flickable: list
                stepSize: 18
                visible: needed
            }
        }
    }

    Button95 {
        x: 12
        y: dialog.height - 23 - 12
        width: 110
        height: 23
        text: "Make New Folder"
        enabled: dialog.canChoose && dialog.renameRow < 0
        onClicked: dialog.makeFolder()
    }
    Button95 {
        x: dialog.width - 2 * 75 - 6 - 12
        y: dialog.height - 23 - 12
        width: 75
        height: 23
        text: dialog.copy ? "Copy" : "Move"
        isDefault: true
        enabled: dialog.canChoose && dialog.renameRow < 0
        onClicked: dialog.done()
    }
    Button95 {
        x: dialog.width - 75 - 12
        y: dialog.height - 23 - 12
        width: 75
        height: 23
        text: "Cancel"
        onClicked: dialog.close()
    }
}
