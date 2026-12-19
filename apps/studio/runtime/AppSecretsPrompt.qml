import QtQuick
import QtQuick.Window
import Win95Ui

// The first time a program runs without a key it needs (${secret:NAME}
// that the keyring doesn't have): it asks for each one, and keeps them
// in the keyring so it doesn't ask again (askForSecrets, appsecrets.cpp).
Window {
    id: box

    property string appTitle: ""
    // [{ name, label, help }]
    property var secrets: []
    property bool canKeep: true
    // the answer: accepted, answers { name: value }, keep
    property bool accepted: false
    property var answers: ({})
    property bool keep: keepBox.checked
    signal finished()

    title: appTitle
    flags: Qt.Dialog
    color: Theme.face
    readonly property int rowHeight: 64
    width: 400
    height: 96 + secrets.length * rowHeight + 66
    minimumWidth: width
    maximumWidth: width
    minimumHeight: height
    maximumHeight: height

    property bool done: false
    function finish(ok) {
        if (done)
            return;
        if (ok) {
            var a = {};
            for (var i = 0; i < fields.count; ++i) {
                var value = fields.itemAt(i).value;
                if (value === "") {
                    fields.itemAt(i).focusField();
                    return;
                }
                a[secrets[i].name] = value;
            }
            answers = a;
        }
        done = true;
        accepted = ok;
        visible = false;
        finished();
    }
    onClosing: finish(false)
    Component.onCompleted: {
        requestActivate();
        if (fields.count > 0)
            fields.itemAt(0).focusField();
    }
    Shortcut { sequence: "Escape"; onActivated: box.finish(false) }

    Text {
        x: 14; y: 12; width: box.width - 28
        wrapMode: Text.Wrap
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
        text: (box.appTitle || "This program") + " needs "
              + (box.secrets.length === 1 ? "a key" : "some keys") + " to work. Type "
              + (box.secrets.length === 1 ? "it" : "them") + " in below."
    }

    Column {
        x: 14; y: 52
        width: box.width - 28
        spacing: 0
        Repeater {
            id: fields
            model: box.secrets
            delegate: Item {
                id: row
                required property var modelData
                required property int index
                width: parent.width
                height: box.rowHeight
                property alias value: field.text
                function focusField() { field.forceActiveFocus(); }
                Text {
                    y: 0; height: 18
                    text: row.modelData.label + ":"
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSize
                }
                TextField95 {
                    id: field
                    y: 18; width: parent.width
                    input.echoMode: TextInput.Password
                    onAccepted: box.finish(true)
                }
                Text {
                    y: 42; width: parent.width
                    visible: (row.modelData.help || "") !== ""
                    text: row.modelData.help || ""
                    elide: Text.ElideRight
                    color: Theme.shadow
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSize - 1
                }
            }
        }
    }

    CheckBox95 {
        id: keepBox
        x: 14
        y: box.height - 70
        enabled: box.canKeep
        checked: box.canKeep
        text: box.canKeep ? "Keep in the keyring, so it isn't asked for again"
                          : "There's no keyring here: it's asked for each time"
    }

    Row {
        anchors.right: parent.right
        anchors.rightMargin: 14
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 12
        spacing: 6
        Button95 { text: "OK"; isDefault: true; onClicked: box.finish(true) }
        Button95 { text: "Cancel"; onClicked: box.finish(false) }
    }
}
