import QtQuick
import Win95Ui as Ui
import Win95Shell

// The clipboard: a clipboard icon (with a sheet on it while something's
// copied). Click for what's been copied, text and pictures, newest first:
// click one to put it back on the clipboard; Clear All empties the
// clipboard and the list. (ClipboardHistory keeps it, in memory only.)
TrayIcon {
    id: clipboardTray

    readonly property int count: ClipboardHistory.count
    readonly property bool holding: ClipboardHistory.currentId >= 0

    toolTip: count === 0 ? "Clipboard: empty"
                         : "Clipboard: " + (count === 1 ? "1 item" : count + " items")
    popupWidth: 300
    popupHeight: 330

    icon: Component {
        Canvas {
            property bool holding: clipboardTray.holding
            readonly property string skinArt: Ui.Theme.icon([holding ? "paste" : "paste-empty"], 16)
            onSkinArtChanged: requestPaint()
            Ui.SkinIcon { anchors.fill: parent; source: parent.skinArt }
            onHoldingChanged: requestPaint()
            onPaint: {
                // a brown board, a white sheet (ruled while it holds
                // something) and a silver clip at the top
                var ctx = getContext("2d");
                ctx.reset();
                if (skinArt !== "") {
                    ctx.clearRect(0, 0, width, height);
                    return;
                }
                ctx.lineWidth = 1;
                ctx.strokeStyle = "#000000";
                ctx.fillStyle = "#a06428";
                ctx.fillRect(2.5, 2.5, 11, 13);
                ctx.strokeRect(2.5, 2.5, 11, 13);
                ctx.fillStyle = "#ffffff";
                ctx.fillRect(4, 5, 8, 9);
                if (holding) {
                    ctx.fillStyle = "#000080";
                    for (var y = 7; y <= 12; y += 2)
                        ctx.fillRect(5, y, y === 11 ? 4 : 6, 1);
                }
                ctx.fillStyle = "#c0c0c0";
                ctx.fillRect(5.5, 0.5, 5, 4);
                ctx.strokeRect(5.5, 0.5, 5, 4);
                ctx.fillStyle = "#ffffff";
                ctx.fillRect(6, 1, 4, 1);
            }
        }
    }

    onPopupOpened: {
        list.currentIndex = 0;
        list.forceActiveFocus();
    }

    function put(id) {
        ClipboardHistory.use(id);
        clipboardTray.closePopup();
    }

    Text {
        color: Theme.ink
        x: 10
        y: 8
        text: "Clipboard"
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
        font.bold: true
    }

    Ui.Bevel {
        id: listBox
        x: 10
        y: 28
        width: parent.width - 20
        height: parent.height - y - 46
        style: "sunken"
        face: Ui.Theme.window

        ListView {
            id: list
            x: 2; y: 2
            width: parent.width - 4 - bar.width
            height: parent.height - 4
            clip: true
            interactive: false
            focus: true
            model: ClipboardHistory.entries
            spacing: 1
            keyNavigationEnabled: true
            Keys.onReturnPressed: if (currentItem) clipboardTray.put(currentItem.modelData.id)
            Keys.onEnterPressed: if (currentItem) clipboardTray.put(currentItem.modelData.id)
            Keys.onDeletePressed: if (currentItem) ClipboardHistory.remove(currentItem.modelData.id)
            delegate: Item {
                id: entry
                required property var modelData
                required property int index
                readonly property bool picture: modelData.kind === "image"
                readonly property bool selected: ListView.isCurrentItem && list.activeFocus
                width: list.width
                height: Math.max(col.height, thumb.visible ? thumb.height : 0) + 8
                Rectangle {
                    anchors.fill: parent
                    color: entry.selected ? Theme.selectionBlue
                         : rowMouse.containsMouse ? (Theme.flat ? Ui.Theme.buttonFace : "#e8e8f8") : "transparent"
                }
                Image {
                    id: thumb
                    visible: entry.picture
                    x: 6
                    y: 4
                    width: 48
                    height: 36
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    source: entry.picture ? "image://clipboard/" + entry.modelData.id : ""
                    sourceSize: Qt.size(96, 72)
                }
                Column {
                    id: col
                    x: entry.picture ? 60 : 6
                    y: 4
                    width: parent.width - x - 20
                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: (entry.modelData.current ? "On the clipboard  •  " : "")
                              + Qt.formatTime(entry.modelData.time, Ui.Wayland95Settings.clock24Hour ? "HH:mm" : "h:mm ap")
                        color: entry.selected ? Theme.selectionText : Theme.shadow
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSize - 1
                        font.bold: entry.modelData.current
                    }
                    Text {
                        width: parent.width
                        wrapMode: Text.Wrap
                        maximumLineCount: entry.picture ? 1 : 2
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: entry.picture ? "Picture, " + entry.modelData.width + " × " + entry.modelData.height
                                            : entry.modelData.text
                        color: entry.selected ? Theme.selectionText : Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSize
                    }
                }
                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    onClicked: clipboardTray.put(entry.modelData.id)
                }
                // take it off the list
                Ui.Mark95 {
                    anchors.right: parent.right
                    anchors.rightMargin: 4
                    y: 3
                    visible: rowMouse.containsMouse || removeMouse.containsMouse || entry.selected
                    text: "✕"
                    color: removeMouse.containsMouse ? "#c00000" : entry.selected ? Theme.selectionText : Theme.shadow
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSize
                    MouseArea {
                        id: removeMouse
                        anchors.fill: parent
                        anchors.margins: -3
                        hoverEnabled: true
                        onClicked: ClipboardHistory.remove(entry.modelData.id)
                    }
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.flat ? Ui.Theme.border : "#e0e0e0" }
            }
            WheelHandler { acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad; onWheel: (event) => bar.scrollBy(-event.angleDelta.y / 120 * 60) }
        }
        Ui.ScrollBar95 {
            id: bar
            anchors.right: parent.right
            anchors.rightMargin: 2
            y: 2
            height: parent.height - 4
            flickable: list
            stepSize: 20
        }
        Text {
            anchors.centerIn: parent
            width: parent.width - 20
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            visible: clipboardTray.count === 0
            text: "Nothing copied yet.\nText and pictures you copy show here."
            color: Theme.shadow
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSize
        }
    }

    Text {
        x: 10
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 15
        text: "Click one to copy it again."
        visible: clipboardTray.count > 0
        color: Theme.shadow
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
    }
    Ui.Button95 {
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 10
        text: "<u>C</u>lear All"
        enabled: clipboardTray.count > 0 || clipboardTray.holding
        onClicked: ClipboardHistory.clear()
    }
}
