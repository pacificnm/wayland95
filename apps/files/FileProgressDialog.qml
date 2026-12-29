import QtQuick
import Win95Ui
import Win95Files

// Win95's "Copying..." box: a page flying from one folder to the other (or
// into the Recycle Bin when deleting), the file it's on, From and To, a
// progress bar, the time left and Cancel. It shows when a copy, move or
// delete has run for half a second (quick ones never flash it up) and goes
// when that's done. Not modal: the window can still be browsed. Closing it
// is Cancel.
//
//   FileProgressDialog { transientParent: window; operation: dir.operation }
DialogWindow95 {
    id: dlg

    property FileOperation operation: null

    readonly property string kind: operation ? operation.kind : ""
    readonly property bool deleting: kind === "delete" || kind === "trash"
    readonly property string verb: kind === "copy" ? "copy" : kind === "move" ? "move" : "delete"
    readonly property bool preparing: operation ? operation.preparing : false

    // bring it to the front (asked to start another while this one runs)
    function bringForward() {
        if (!operation || !operation.running)
            return;
        showTimer.stop();
        show();
        raise();
    }

    title: kind === "copy" ? "Copying..." : kind === "move" ? "Moving..." : "Deleting..."
    modality: Qt.NonModal
    width: 380
    height: 176

    Timer {
        id: showTimer
        interval: 500
        onTriggered: if (dlg.operation && dlg.operation.running) dlg.show()
    }
    Connections {
        target: dlg.operation
        function onRunningChanged() {
            if (dlg.operation.running) {
                showTimer.restart();
            } else {
                showTimer.stop();
                dlg.close();
            }
        }
    }
    // the close box and Escape are Cancel (a finished one closing it has
    // nothing left to cancel)
    onVisibleChanged: if (!visible && operation && operation.running) operation.cancel()

    component Line95: Text {
        x: 12
        width: dlg.width - 24
        elide: Text.ElideMiddle
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
    }

    // the animation: from folder, a page in flight, to folder or bin
    Item {
        id: stage
        x: 12
        y: 8
        width: dlg.width - 24
        height: 48

        readonly property real fromX: 24
        readonly property real toX: width - 56

        FileIcon95 {
            x: stage.fromX
            y: 14
            kind: "folder"
        }
        FileIcon95 {
            x: stage.toX
            y: 14
            kind: "folder"
            visible: !dlg.deleting
        }
        Canvas {
            // the Recycle Bin's wire-mesh wastebasket
            x: stage.toX
            y: 14
            width: 32
            height: 32
            visible: dlg.deleting
            readonly property string skinArt: Theme.icon(["bin"], 32)
            onSkinArtChanged: requestPaint()
            SkinIcon { anchors.fill: parent; source: parent.skinArt }
            onPaint: {
                var ctx = getContext("2d");
                ctx.reset();
                if (skinArt !== "") {
                    ctx.clearRect(0, 0, width, height);
                    return;
                }
                ctx.lineWidth = 1;
                ctx.beginPath();
                ctx.moveTo(5.5, 9.5); ctx.lineTo(26.5, 9.5); ctx.lineTo(23.5, 30.5); ctx.lineTo(8.5, 30.5);
                ctx.closePath();
                ctx.fillStyle = "#e8e8e8";
                ctx.fill();
                ctx.strokeStyle = "#808080";
                for (var i = 1; i < 6; ++i) {
                    var t = i / 6;
                    ctx.beginPath();
                    ctx.moveTo(5.5 + 21 * t, 9.5);
                    ctx.lineTo(8.5 + 15 * t, 30.5);
                    ctx.stroke();
                }
                for (var y = 14.5; y < 30; y += 5) {
                    var inset = (y - 9.5) / 21 * 3;
                    ctx.beginPath();
                    ctx.moveTo(5.5 + inset, y);
                    ctx.lineTo(26.5 - inset, y);
                    ctx.stroke();
                }
                ctx.strokeStyle = "#000000";
                ctx.beginPath();
                ctx.moveTo(5.5, 9.5); ctx.lineTo(26.5, 9.5); ctx.lineTo(23.5, 30.5); ctx.lineTo(8.5, 30.5);
                ctx.closePath();
                ctx.stroke();
                ctx.fillStyle = "#c0c0c0";
                ctx.fillRect(3.5, 8.5, 25, 3);
                ctx.strokeRect(3.5, 8.5, 25, 3);
            }
        }
        FileIcon95 {
            id: page
            // 0 at the from folder, 1 at the other end; arcs over the gap
            property real t: 0
            size: 16
            kind: "file"
            x: stage.fromX + 8 + (stage.toX - stage.fromX) * t
            y: 16 - Math.sin(t * Math.PI) * 16
            rotation: (t - 0.5) * 40
            visible: !dlg.preparing && t > 0.04 && t < 0.96

            NumberAnimation on t {
                from: 0
                to: 1
                duration: 1100
                loops: Animation.Infinite
                running: dlg.visible && !dlg.preparing
            }
        }
    }

    Line95 {
        y: 64
        text: dlg.preparing ? "Preparing to " + dlg.verb + "..." : (dlg.operation ? dlg.operation.file : "")
    }
    Line95 {
        y: 82
        visible: !dlg.preparing && dlg.operation !== null && dlg.operation.fromDir !== ""
        text: !dlg.operation ? ""
            : dlg.operation.toDir !== "" ? "From '" + dlg.operation.fromDir + "' to '" + dlg.operation.toDir + "'"
            : "From '" + dlg.operation.fromDir + "'"
    }
    ProgressBar95 {
        x: 12
        y: 104
        width: dlg.width - 24
        height: 18
        value: dlg.operation ? dlg.operation.percent : -1
    }
    Line95 {
        y: 132
        width: dlg.width - 120
        text: !dlg.operation ? "" : dlg.operation.cancelling ? "Cancelling..." : dlg.operation.remainingText
    }
    Button95 {
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 10
        text: "Cancel"
        isDefault: true
        enabled: dlg.operation !== null && !dlg.operation.cancelling
        onClicked: dlg.operation.cancel()
    }
    onAccepted: if (operation) operation.cancel() // Enter: the default button
}
