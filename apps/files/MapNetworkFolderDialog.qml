import QtQuick
import Win95Ui

// Network > Map Network Folder: a folder on another computer, over SSH
// (the login scp and sftp use), shown here as a folder of this computer
// (NetworkFolders). Also Edit, for one that's already mapped.
//
//   MapNetworkFolderDialog { id: mapDialog; transientParent: window }
//   mapDialog.openNew()          mapDialog.openEdit(id)
//   onSaved: (id, connectNow) => ...
DialogWindow95 {
    id: dialog

    component Label95: Text {
        verticalAlignment: Text.AlignVCenter
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
    }

    property string editId: ""
    property string problem: ""
    signal saved(string id, bool connectNow)

    title: editId ? "Network Folder Properties" : "Map Network Folder"
    width: 400
    height: 352

    function openNew() {
        editId = "";
        fill({ host: "", port: 0, user: "", remotePath: "", name: "", auth: "key", keyFile: "" });
        connectNow.checked = true;
        showDialog();
    }

    function openEdit(id) {
        var f = NetworkFolders.folder(id);
        if (!f.id)
            return;
        editId = id;
        fill(f);
        connectNow.checked = false;
        showDialog();
    }

    function fill(f) {
        host.text = f.host || "";
        port.text = f.port > 0 ? String(f.port) : "";
        user.text = f.user || "";
        folder.text = f.remotePath || "";
        name.text = f.name || "";
        usePassword.checked = f.auth === "password";
        keyFile.text = f.keyFile || "";
        problem = "";
    }

    function showDialog() {
        show();
        host.input.forceActiveFocus();
    }

    function done() {
        var f = { host: host.text, port: port.text, user: user.text, remotePath: folder.text, name: name.text,
                  auth: usePassword.checked ? "password" : "key", keyFile: keyFile.text };
        var id = editId;
        if (editId) {
            problem = NetworkFolders.update(editId, f);
        } else {
            var r = NetworkFolders.add(f);
            problem = r.error || "";
            id = r.id || "";
        }
        if (problem !== "")
            return;
        close();
        saved(id, connectNow.checked);
    }

    onAccepted: done()

    readonly property int labelWidth: 86
    readonly property int fieldX: 12 + labelWidth

    Text {
        color: Theme.ink
        x: 12
        y: 10
        width: dialog.width - 24
        wrapMode: Text.Wrap
        text: "A folder on another computer you can sign in to with SSH (as for scp and sftp). It shows here as a folder of this computer."
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
    }

    Column {
        x: 12
        y: 50
        spacing: 6

        Row {
            spacing: 0
            Label95 { width: dialog.labelWidth; height: 21; text: "Server:" }
            TextField95 { id: host; width: 178 }
            Label95 { width: 40; height: 21; text: "  Port:" }
            TextField95 {
                id: port
                width: 52
                Text {
                    x: 4; height: parent.height; verticalAlignment: Text.AlignVCenter
                    visible: port.text === ""
                    text: "22"; color: Theme.shadow
                    font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize
                }
            }
        }
        Row {
            Label95 { width: dialog.labelWidth; height: 21; text: "User name:" }
            TextField95 {
                id: user
                width: 270
                Text {
                    x: 4; height: parent.height; verticalAlignment: Text.AlignVCenter
                    visible: user.text === ""
                    text: "blank: as in your SSH settings"; color: Theme.shadow
                    font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize
                }
            }
        }
        Row {
            Label95 { width: dialog.labelWidth; height: 21; text: "Folder:" }
            TextField95 {
                id: folder
                width: 270
                Text {
                    x: 4; height: parent.height; verticalAlignment: Text.AlignVCenter
                    visible: folder.text === ""
                    text: "blank: your home folder there"; color: Theme.shadow
                    font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize
                }
            }
        }
        Row {
            Label95 { width: dialog.labelWidth; height: 21; text: "Name:" }
            TextField95 {
                id: name
                width: 270
                Text {
                    x: 4; height: parent.height; verticalAlignment: Text.AlignVCenter
                    visible: name.text === ""
                    text: "blank: from the folder and server"; color: Theme.shadow
                    font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize
                }
            }
        }
        Item { width: 1; height: 2 }
        Row {
            Label95 { width: dialog.labelWidth; height: 18; text: "Sign in with:" }
            RadioButton95 {
                id: useKey
                width: 110
                text: "SSH key"
                checked: !usePassword.checked
                onClicked: usePassword.checked = false
            }
            RadioButton95 {
                id: usePassword
                text: "Password"
                onClicked: usePassword.checked = true
            }
        }
        Row {
            Label95 { width: dialog.labelWidth; height: 21; text: "Key file:"; color: useKey.checked ? Theme.text : Theme.disabledText }
            TextField95 {
                id: keyFile
                width: 270
                enabled: useKey.checked
                Text {
                    x: 4; height: parent.height; verticalAlignment: Text.AlignVCenter
                    visible: keyFile.text === ""
                    text: "blank: ssh's own keys and agent"; color: Theme.shadow
                    font.family: Theme.fontFamily; font.pixelSize: Theme.fontSize
                }
            }
        }
        Item { width: 1; height: 2 }
        CheckBox95 {
            id: connectNow
            text: "Connect now"
        }
    }

    Text {
        x: 12
        y: dialog.height - 23 - 12 - height - 8
        width: dialog.width - 24
        wrapMode: Text.Wrap
        visible: dialog.problem !== ""
        text: dialog.problem
        color: Theme.onWindow("#a00000")
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
    }

    Button95 {
        x: dialog.width - 2 * 75 - 6 - 12
        y: dialog.height - 23 - 12
        width: 75
        height: 23
        text: "OK"
        isDefault: true
        enabled: host.text.trim() !== ""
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
