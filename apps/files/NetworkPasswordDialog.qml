import QtQuick
import Win95Ui

// The password for a network folder that signs in with one, asked as it
// connects. Remembered (in the desktop's keyring, never a file) if the
// box is ticked.
//
//   NetworkPasswordDialog { id: passwordDialog; transientParent: window
//       onEntered: (id, password, remember) => ... }
//   passwordDialog.ask(id)
DialogWindow95 {
    id: dialog

    component Label95: Text {
        verticalAlignment: Text.AlignVCenter
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
    }

    property string folderId: ""
    property string label: ""
    signal entered(string id, string password, bool remember)
    signal cancelled()

    title: "Enter Network Password"
    width: 340
    height: 160

    function ask(id) {
        var f = NetworkFolders.folder(id);
        folderId = id;
        label = (f.user ? f.user + "@" : "") + (f.host || "");
        password.text = "";
        remember.checked = false;
        show();
        password.input.forceActiveFocus();
    }

    function done() {
        if (password.text === "")
            return;
        var pw = password.text;
        password.text = "";
        close();
        entered(folderId, pw, remember.checked);
    }

    onAccepted: done()

    Text {
        color: Theme.ink
        x: 12
        y: 12
        width: dialog.width - 24
        wrapMode: Text.Wrap
        text: "Type the password for " + dialog.label + ":"
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
    }
    Row {
        x: 12
        y: 44
        Label95 { width: 70; height: 21; text: "Password:" }
        TextField95 {
            id: password
            width: dialog.width - 24 - 70
            input.echoMode: TextInput.Password
        }
    }
    CheckBox95 {
        id: remember
        x: 82
        y: 74
        text: "Remember this password (in the keyring)"
    }
    Button95 {
        x: dialog.width - 2 * 75 - 6 - 12
        y: dialog.height - 23 - 12
        width: 75
        height: 23
        text: "OK"
        isDefault: true
        enabled: password.text !== ""
        onClicked: dialog.done()
    }
    Button95 {
        x: dialog.width - 75 - 12
        y: dialog.height - 23 - 12
        width: 75
        height: 23
        text: "Cancel"
        onClicked: { password.text = ""; dialog.close(); dialog.cancelled(); }
    }
}
