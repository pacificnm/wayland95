import QtQuick
import QtQuick.Window
import Win95Ui

// The Print dialog (tabs1.print()): which printer, or a PDF file, which pages,
// how many copies, and the paper. It only asks: answered(null) is Cancel, else
// { printer ("": a PDF file), from, to (0: the last), copies, paper, landscape }.
Window {
    id: box

    property string what: ""
    property bool landscape: false
    property PrinterList printers
    signal answered(var choice)

    title: "Print"
    flags: Qt.Dialog
    modality: Qt.ApplicationModal
    color: Theme.face
    width: 390
    height: 306
    minimumWidth: width
    maximumWidth: width
    minimumHeight: height
    maximumHeight: height

    readonly property var papers: ["A4", "Letter", "Legal", "A3", "A5", "Tabloid"]
    readonly property string fileItem: "PDF file"
    readonly property bool toFile: printerBox.currentText === fileItem
    readonly property bool looking: !known
    property bool known: false
    property bool allPages: true

    property bool done: false
    function finish(ok) {
        if (done)
            return;
        if (ok && looking)
            return;
        okButton.forceActiveFocus(); // (a number being typed is taken)
        done = true;
        visible = false;
        if (!ok) {
            answered(null);
            return;
        }
        answered({
            printer: toFile ? "" : printerBox.currentText,
            from: allPages ? 1 : Math.min(fromBox.value, toBox.value),
            to: allPages ? 0 : Math.max(fromBox.value, toBox.value),
            copies: toFile ? 1 : copiesBox.value,
            paper: papers[paperBox.currentIndex],
            landscape: landscapeBox.checked
        });
    }
    onClosing: finish(false)
    Component.onCompleted: {
        requestActivate();
        printers.refresh();
        okButton.forceActiveFocus();
    }
    Connections {
        target: box.printers
        function onFound() {
            box.known = true;
            printerBox.currentIndex = Math.max(0, box.printers.printers.indexOf(box.printers.defaultPrinter));
        }
    }
    Shortcut { sequence: "Escape"; onActivated: box.finish(false) }
    Shortcut { sequence: "Return"; onActivated: box.finish(true) }

    component Say: Text {
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
        textFormat: Text.PlainText
    }
    component Group: Item {
        id: group
        property string title: ""
        Rectangle { x: 1; y: 7; width: parent.width - 1; height: parent.height - 7; color: "transparent"; border.color: Theme.highlight }
        Rectangle { x: 0; y: 6; width: parent.width - 1; height: parent.height - 7; color: "transparent"; border.color: Theme.shadow }
        Rectangle {
            x: 7
            width: caption.implicitWidth + 4
            height: caption.implicitHeight
            color: Theme.face
            Say { id: caption; x: 2; text: group.title }
        }
    }

    Group {
        x: 12; y: 10
        width: box.width - 24
        height: 84
        title: "Printer"
        Say { x: 12; y: 26; text: "Name:" }
        ComboBox95 {
            id: printerBox
            x: 64; y: 22
            width: parent.width - 76
            enabled: !box.looking
            model: box.looking ? ["Looking for printers..."] : box.printers.printers.concat([box.fileItem])
            popupMenu: popup
        }
        Say {
            x: 64; y: 54
            width: parent.width - 76
            elide: Text.ElideRight
            text: box.looking ? "" : box.toFile ? (box.printers.printers.length === 0 ? box.printers.error + " It can be saved as a PDF file." : "Asks where to save it.")
                                                : box.what
        }
    }

    Group {
        x: 12; y: 102
        width: 208
        height: 84
        title: "Print range"
        RadioButton95 { x: 12; y: 22; text: "All"; checked: box.allPages; onClicked: box.allPages = true }
        RadioButton95 { x: 12; y: 50; text: "Pages"; checked: !box.allPages; onClicked: box.allPages = false }
        SpinBox95 {
            id: fromBox
            x: 72; y: 48
            width: 50
            from: 1; to: 999; value: 1
            onValueModified: box.allPages = false
            onActiveFocusChanged: if (activeFocus) box.allPages = false
        }
        Say { x: 128; y: 52; text: "to" }
        SpinBox95 {
            id: toBox
            x: 146; y: 48
            width: 50
            from: 1; to: 999; value: 1
            onValueModified: box.allPages = false
            onActiveFocusChanged: if (activeFocus) box.allPages = false
        }
    }

    Group {
        x: 228; y: 102
        width: box.width - 240
        height: 84
        title: "Copies"
        Say { x: 12; y: 36; text: "Number:" }
        SpinBox95 {
            id: copiesBox
            x: 72; y: 32
            width: 56
            from: 1; to: 99; value: 1
            enabled: !box.toFile
        }
    }

    Group {
        x: 12; y: 194
        width: box.width - 24
        height: 60
        title: "Paper"
        Say { x: 12; y: 28; text: "Size:" }
        ComboBox95 {
            id: paperBox
            x: 64; y: 24
            width: 130
            model: box.papers
            currentIndex: Math.max(0, box.papers.indexOf(box.printers ? box.printers.usualPaper() : "A4"))
            popupMenu: popup
        }
        CheckBox95 { id: landscapeBox; x: 216; y: 25; text: "Landscape"; checked: box.landscape }
    }

    Row {
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 12
        spacing: 6
        Button95 { id: okButton; text: "OK"; isDefault: true; enabled: !box.looking; onClicked: box.finish(true) }
        Button95 { text: "Cancel"; onClicked: box.finish(false) }
    }

    Menu95 { id: popup }
}
