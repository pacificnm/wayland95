import QtQuick
import Win95Ui

// Open With, as Windows 95 asked it: which program opens this file, and
// whether it always opens files of this type (the choice goes in the
// user's ~/.config/mimeapps.list, which every freedesktop program reads).
// Shown when nothing opens a file's type, and from File > Open With.
//
//   OpenWithDialog { id: openWith; model: dir; transientParent: window }
//   openWith.openFor("/home/me/song.ogg")
DialogWindow95 {
    id: dialog

    // a DirectoryModel: openWithChoices(), openWith(), typeOf()
    property var model
    property string path: ""
    property var choices: []
    property int current: -1
    // what went wrong opening it (the caller shows it)
    signal failed(string message)
    // opened, or cancelled
    signal finished()

    title: "Open With"
    width: 330
    height: 380

    readonly property string fileName: path.substring(path.lastIndexOf("/") + 1)

    function openFor(file) {
        path = file;
        choices = model.openWithChoices(file);
        always.checked = false;
        // the first program that opens the type, if any
        current = choices.length > 0 && choices[0].recommended ? 0 : -1;
        list.positionViewAtBeginning();
        show();
        list.forceActiveFocus();
    }

    function done() {
        if (current < 0)
            return;
        var problem = model.openWith(path, choices[current].id, always.checked);
        if (problem !== "")
            failed(problem);
        close(); // finished(), from onClosing
    }

    onAccepted: done()
    onClosing: finished()

    // Wayland 95's own programs have no icon file: the icon of what they open
    function kindFor(c) {
        return ({ notepad: "text", photos: "image", markdown: "markdown", web: "web", files: "folder",
                  archive: "archive" })[c.icon] || "exec";
    }

    FileIcon95 {
        id: fileIcon
        x: 12
        y: 12
        kind: dialog.path ? Win95Fs.iconKind(dialog.path) : "file"
    }
    Text {
        color: Theme.ink
        x: 56
        y: 12
        width: dialog.width - x - 12
        wrapMode: Text.Wrap
        text: "Click the program you want to use to open the file '" + dialog.fileName + "'."
              + (dialog.choices.length > 0 && !dialog.choices[0].recommended
                 ? "\n\nNo program on this computer is set up to open this type of file."
                 : "")
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
    }

    Text {
        id: typeLabel
        color: Theme.ink
        x: 12
        y: 84
        width: dialog.width - 24
        elide: Text.ElideRight
        text: "Type: " + (dialog.path ? dialog.model.typeOf(dialog.path) : "")
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
    }
    Text {
        color: Theme.ink
        x: 12
        y: 106
        textFormat: Text.StyledText
        text: "<u>C</u>hoose the program you want to use:"
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
    }

    Bevel {
        id: well
        x: 12
        y: 124
        width: dialog.width - 24
        height: 170
        style: "sunken"
        face: Theme.window

        ListView {
            id: list
            x: 2
            y: 2
            width: parent.width - 4 - (scroll.visible ? scroll.width : 0)
            height: parent.height - 4
            clip: true
            focus: true
            model: dialog.choices
            boundsBehavior: Flickable.StopAtBounds
            currentIndex: dialog.current
            Keys.onUpPressed: dialog.current = Math.max(0, dialog.current - 1)
            Keys.onDownPressed: dialog.current = Math.min(dialog.choices.length - 1, dialog.current + 1)

            delegate: Column {
                id: entry
                required property int index
                required property var modelData
                width: list.width
                // a caption where the programs for the type end
                readonly property bool firstOther: !modelData.recommended
                                                   && (index === 0 || dialog.choices[index - 1].recommended)
                Text {
                    visible: entry.firstOther
                    height: visible ? 20 : 0
                    leftPadding: 3
                    verticalAlignment: Text.AlignBottom
                    text: "Other programs:"
                    color: Theme.shadow
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSize
                }
                Item {
                    width: entry.width
                    height: 20
                    Image {
                        id: appIcon
                        x: 3
                        anchors.verticalCenter: parent.verticalCenter
                        width: 16
                        height: 16
                        sourceSize: Qt.size(16, 16)
                        source: Theme.programIcon(entry.modelData.iconSource)
                        visible: source != ""
                    }
                    FileIcon95 {
                        x: 3
                        anchors.verticalCenter: parent.verticalCenter
                        size: 16
                        kind: dialog.kindFor(entry.modelData)
                        visible: !appIcon.visible
                    }
                    Rectangle {
                        x: 23
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(label.implicitWidth + 4, parent.width - x - 2)
                        height: 15
                        color: dialog.current === entry.index ? Theme.selection : "transparent"
                        Text {
                            id: label
                            x: 2
                            width: parent.width - 4
                            anchors.verticalCenter: parent.verticalCenter
                            elide: Text.ElideRight
                            text: entry.modelData.name
                            color: dialog.current === entry.index ? Theme.selectionText : Theme.text
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSize
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        onClicked: { dialog.current = entry.index; list.forceActiveFocus(); }
                        onDoubleClicked: { dialog.current = entry.index; dialog.done(); }
                    }
                }
            }
        }
        ScrollBar95 {
            id: scroll
            flickable: list
            x: parent.width - width - 2
            y: 2
            height: parent.height - 4
        }
    }

    CheckBox95 {
        id: always
        x: 12
        y: 302
        text: "Always use this program to open this type of file"
    }

    Button95 {
        x: dialog.width - 2 * 75 - 6 - 12
        y: dialog.height - 23 - 12
        width: 75
        height: 23
        text: "OK"
        isDefault: true
        enabled: dialog.current >= 0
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
