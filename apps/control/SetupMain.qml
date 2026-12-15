import QtQuick
import QtQuick.Window
import Win95Ui
import Win95Control

// Setup (win95control --install FILE.deb): installs a program from its
// installer, a Debian package such as Wayland Studio's Make Installer
// makes, the way Win95's Setup programs did: what it is and where it goes,
// Install, a progress bar, then Finish (and start it). PackageKit does the
// installing (InstallFiles), bringing what it needs from the software
// sources; polkit asks for the password.
Window {
    id: setup

    // context property: the package file
    readonly property string file: setupFile

    // "loading", "welcome", "installing", "done" or "failed"
    property string page: "loading"
    property var info: ({})
    property var others: []
    property string error: ""

    readonly property string programTitle: info.title || file.split("/").pop()

    width: 520
    height: 360
    minimumWidth: width
    maximumWidth: width
    minimumHeight: height
    maximumHeight: height
    visible: true
    color: Theme.face
    title: programTitle + " Setup"

    Component.onCompleted: Qt.callLater(function () { Software.prepareInstallFile(setup.file); })

    Connections {
        target: Software
        function onPlan(action, items, others, error) {
            if (action !== "installFile")
                return;
            setup.info = items[0] || {};
            setup.others = others;
            setup.error = error;
            setup.page = error === "" ? "welcome" : "failed";
        }
        function onTaskFinished(ok, message) {
            if (setup.page !== "installing")
                return;
            setup.error = message;
            setup.page = ok ? "done" : "failed";
        }
    }

    component Cell: Text {
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
        width: Math.min(implicitWidth, 250)
        elide: Text.ElideRight
    }
    component Text95: Text {
        width: setup.width - 186
        wrapMode: Text.Wrap
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
    }

    // the wizard's picture: a box of disks going into a computer
    Bevel {
        x: 12
        y: 12
        width: 150
        height: setup.height - 70
        style: "thinSunken"
        Rectangle {
            x: 1
            y: 1
            width: parent.width - 2
            height: parent.height - 2
            gradient: Gradient {
                GradientStop { position: 0; color: "#008080" }
                GradientStop { position: 1; color: "#002828" }
            }
            // the computer
            Rectangle {
                x: 30; y: 70; width: 90; height: 66
                color: "#c0c0c0"; border.color: "#000000"
                Rectangle { x: 7; y: 7; width: 76; height: 50; color: "#000080"; border.color: "#404040" }
            }
            Rectangle { x: 60; y: 136; width: 30; height: 8; color: "#808080"; border.color: "#000000" }
            Rectangle { x: 22; y: 144; width: 106; height: 14; color: "#c0c0c0"; border.color: "#000000" }
            FileIcon95 { x: 59; y: 81; kind: "exec" }
            // the disks, flying in while it installs
            Repeater {
                model: 3
                Rectangle {
                    required property int index
                    readonly property real t: (flight.t + index / 3) % 1
                    visible: setup.page === "installing"
                    x: 104 - t * 40
                    y: 180 - t * 100
                    width: 14
                    height: 14
                    color: "#202020"
                    border.color: "#000000"
                    opacity: t < 0.85 ? 1 : (1 - t) / 0.15
                    Rectangle { x: 3; y: 1; width: 8; height: 5; color: "#c0c0c0" }
                }
            }
            Text {
                x: 10
                y: parent.height - 28
                width: parent.width - 20
                horizontalAlignment: Text.AlignHCenter
                text: "Setup"
                color: "#ffffff"
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSize + 6
                font.bold: true
                font.italic: true
            }
        }
        QtObject {
            id: flight
            property real t: 0
            NumberAnimation on t { from: 0; to: 1; duration: 1500; loops: Animation.Infinite; running: setup.page === "installing" }
        }
    }

    // --- the pages -------------------------------------------------------------
    Column {
        x: 176
        y: 16
        spacing: 10

        Text95 {
            font.pixelSize: Theme.fontSize + 5
            font.bold: true
            text: setup.page === "loading" ? "Setup"
                : setup.page === "welcome" ? "Welcome"
                : setup.page === "installing" ? "Installing"
                : setup.page === "done" ? "Setup Is Complete"
                : "Setup Can't Continue"
        }

        // loading
        Text95 {
            visible: setup.page === "loading"
            text: "Setup is getting ready to install " + setup.programTitle + "..."
        }
        ProgressBar95 { visible: setup.page === "loading"; width: setup.width - 186; value: -1 }

        // welcome
        Text95 {
            visible: setup.page === "welcome"
            textFormat: Text.StyledText
            text: "This program installs <b>" + setup.programTitle.replace(/&/g, "&amp;").replace(/</g, "&lt;") + " "
                  + (setup.info.version || "") + "</b> on your computer."
        }
        Text95 {
            visible: setup.page === "welcome" && text !== ""
            text: setup.info.description || setup.info.summary || ""
            maximumLineCount: 4
            elide: Text.ElideRight
        }
        Grid {
            visible: setup.page === "welcome"
            columns: 2
            columnSpacing: 10
            rowSpacing: 4
            Cell { text: "Publisher:" }
            Cell { text: setup.info.publisher || "Unknown" }
            Cell { text: "Size:" }
            Cell { text: setup.info.sizeText || "" }
            Cell { text: "Goes in:"; visible: !!setup.info.desktopId }
            Cell { text: "Start > Programs > " + (setup.info.folder || ""); visible: !!setup.info.desktopId }
            Cell { text: "Also installs:"; visible: setup.others.length > 0 }
            Cell {
                visible: setup.others.length > 0
                text: setup.others.map(function (o) { return o.charAt(0) === "-" ? "(removes " + o.slice(1) + ")" : o; }).join(", ")
            }
        }
        Text95 {
            visible: setup.page === "welcome" && !!setup.info.installedVersion
            color: "#800000"
            text: setup.info.installedVersion === setup.info.version
                  ? "This version is installed already: Setup installs it again."
                  : "Version " + setup.info.installedVersion + " is installed now: Setup replaces it with this one."
        }
        Text95 {
            visible: setup.page === "welcome"
            text: "Click Install to go on. You'll be asked for your password first."
        }

        // installing
        Text95 {
            visible: setup.page === "installing"
            text: "Setup is installing " + setup.programTitle + ". This takes a moment."
        }
        Text95 {
            visible: setup.page === "installing"
            color: Theme.shadow
            text: Software.status
            elide: Text.ElideRight
            maximumLineCount: 1
        }
        ProgressBar95 { visible: setup.page === "installing"; width: setup.width - 186; value: Software.percent }

        // done
        Text95 {
            visible: setup.page === "done"
            text: setup.programTitle + " is installed."
                  + (setup.info.desktopId ? " You'll find it in Start > Programs > " + setup.info.folder + "." : "")
                  + "\n\nTo take it off again, use Add/Remove Programs in the Control Panel."
        }
        CheckBox95 {
            id: startNow
            visible: setup.page === "done" && !!setup.info.desktopId
            checked: true
            text: "Start " + setup.programTitle + " now"
        }

        // failed
        Text95 {
            visible: setup.page === "failed"
            text: "Setup couldn't install " + setup.programTitle + ":"
        }
        TextEdit {
            visible: setup.page === "failed"
            width: setup.width - 186
            readOnly: true
            selectByMouse: true
            wrapMode: TextEdit.Wrap
            color: "#800000"
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSize
            text: setup.error
        }
    }

    // --- the buttons -----------------------------------------------------------
    Rectangle { x: 12; y: setup.height - 48; width: setup.width - 24; height: 1; color: Theme.shadow }
    Rectangle { x: 12; y: setup.height - 47; width: setup.width - 24; height: 1; color: Theme.highlight }
    Row {
        anchors.right: parent.right
        anchors.rightMargin: 12
        y: setup.height - 36
        spacing: 6
        Button95 {
            width: 84
            height: 24
            visible: setup.page === "welcome"
            isDefault: true
            text: "Install"
            onClicked: {
                setup.page = "installing";
                Software.commit();
            }
        }
        Button95 {
            width: 84
            height: 24
            visible: setup.page === "done" || setup.page === "failed"
            isDefault: true
            text: setup.page === "done" ? "Finish" : "Close"
            onClicked: {
                if (setup.page === "done" && startNow.visible && startNow.checked)
                    Software.startProgram(setup.info.desktopId);
                Qt.quit();
            }
        }
        Button95 {
            width: 84
            height: 24
            visible: setup.page === "loading" || setup.page === "welcome" || setup.page === "installing"
            text: "Cancel"
            onClicked: {
                if (setup.page === "installing")
                    Software.cancel();
                else
                    Qt.quit();
            }
        }
    }

    Shortcut {
        sequences: ["Return", "Enter"]
        onActivated: {
            if (setup.page === "welcome") {
                setup.page = "installing";
                Software.commit();
            } else if (setup.page === "done" || setup.page === "failed") {
                if (setup.page === "done" && startNow.visible && startNow.checked)
                    Software.startProgram(setup.info.desktopId);
                Qt.quit();
            }
        }
    }
    Shortcut { sequence: "Escape"; enabled: setup.page !== "installing"; onActivated: Qt.quit() }
}
