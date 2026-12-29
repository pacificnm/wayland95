import QtQuick
import Win95Ui
import Win95Files

// win95files --open-with FILE: the Open With box on its own, for Find and
// the Run box when nothing opens a file's type. Quits when it's done.
OpenWithDialog {
    id: openWith
    model: DirectoryModel {}
    // a dialog with no window of its own program behind it
    modality: Qt.NonModal
    onFailed: (message) => problem.show(message)
    onFinished: if (!problem.visible) Qt.quit()
    Component.onCompleted: openFor(openWithFile)

    // what went wrong: a window of its own (the box is gone by then)
    DialogWindow95 {
        id: problem
        title: openWith.fileName
        width: 320
        height: 110
        property string message: ""
        function show(m) { message = m; visible = true; requestActivate(); }
        onAccepted: close()
        onClosing: Qt.quit()
        Text {
            color: Theme.ink
            x: 12
            y: 14
            width: parent.width - 24
            wrapMode: Text.Wrap
            text: problem.message
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSize
        }
        Button95 {
            x: (parent.width - width) / 2
            y: parent.height - 35
            width: 75
            height: 23
            text: "OK"
            isDefault: true
            onClicked: problem.close()
        }
    }
}
