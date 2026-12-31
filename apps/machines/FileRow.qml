import QtQuick
import Win95Ui

// "Label: [file        ] [Browse...]": a file to use, or none. `browse` is
// emitted for the window to ask with its file dialog.
FocusScope {
    id: row

    property string label: ""
    property int labelWidth: 80
    property alias file: field.text
    signal browse()

    height: 22

    Label95 {
        width: row.labelWidth
        height: parent.height
        verticalAlignment: Text.AlignVCenter
        text: row.label
        color: row.enabled ? Theme.text : Theme.disabledText
    }
    TextField95 {
        id: field
        focus: true
        x: row.labelWidth
        width: parent.width - x - button.width - 6
        input.color: row.enabled ? Theme.text : Theme.disabledText
    }
    Button95 {
        id: button
        anchors.right: parent.right
        text: "Browse..."
        enabled: row.enabled
        onClicked: row.browse()
    }
}
