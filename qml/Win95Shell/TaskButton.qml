import QtQuick
import Win95Ui as Ui

Item {
    id: taskButton
    width: 150
    clip: narrow
    // with many windows open there's room for little more than the icon
    readonly property bool narrow: width < 24 + 2 * inset + 12
    readonly property int iconX: narrow ? Math.round((width - 16) / 2) + shift : 4 + shift + inset
    readonly property bool titleCut: narrow || label.truncated
    readonly property bool hovered: mouse.containsMouse
    signal pressed()

    property string text: ""
    property bool active: false
    // the program's (Wayland app id, or X11 class): its icon
    property string appId: ""
    // Wayland 95's own programs have drawn icons (MenuIcon); others the
    // icon their .desktop file names, or a plain window
    readonly property var ownIcons: ({
        win95notepad: "notepad", win95files: "files", win95terminal: "terminal", win95control: "control",
        win95sysmon: "sysmon", win95volume: "volume", win95imagewriter: "imagewriter", win95disks: "disks", win95machines: "machines",
        win95solitaire: "solitaire", win95mines: "mines", win95find: "find", win95repos: "repos", win95markdown: "markdown", win95photos: "photos", win95archive: "archive", "win95archive-progress": "archive", win95calc: "calc", win95email: "email", win95web: "web", win95studio: "studio", win95athenaeum: "athenaeum", win95tradinglab: "tradinglab", win95netmanager: "netmanager",
    })
    readonly property string iconUrl: ownIcons[appId] || !appId ? "" : ProgramMenu.iconFor(appId)
    signal clicked()
    // right-click: the window menu, at x, y in the button
    signal menuRequested(real x, real y)

    Bevel { anchors.fill: parent; raised: !taskButton.active || Theme.flat; role: Ui.Theme.shaded ? "task" : "button"; active: taskButton.active && !Ui.Theme.shaded; visible: !Ui.Theme.shaded || taskButton.active }
    // a flat skin's: the dot the active window's frame has too
    Rectangle {
        id: dot
        visible: Theme.flat && taskButton.active && !Ui.Theme.shaded && taskButton.width >= 70
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        width: 6
        height: 6
        radius: 3
        color: Ui.Theme.accent
    }

    // (pressed in, the icon and text move with the button face)
    readonly property int shift: taskButton.active && !Theme.flat && !Ui.Theme.square ? 1 : 0
    readonly property int inset: Theme.flat ? 4 : 0 // clear of a rounded corner
    Image {
        id: appIcon
        x: taskButton.iconX
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: taskButton.shift
        width: 16
        height: 16
        sourceSize: Qt.size(16, 16)
        source: Ui.Theme.programIcon(taskButton.iconUrl)
        visible: status === Image.Ready
        fillMode: Image.PreserveAspectFit
        smooth: true
    }
    MenuIcon {
        x: taskButton.iconX
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: taskButton.shift
        size: 16
        visible: !appIcon.visible
        kind: taskButton.ownIcons[taskButton.appId] || "app"
    }

    Text {
        id: label
        visible: !taskButton.narrow
        color: Theme.flat && taskButton.active ? Ui.Theme.accentText : Theme.ink
        anchors.left: parent.left
        anchors.leftMargin: 24 + taskButton.shift + taskButton.inset
        anchors.right: parent.right
        anchors.rightMargin: dot.visible ? 20 : 4 + taskButton.inset
        anchors.verticalCenter: parent.verticalCenter
        anchors.verticalCenterOffset: taskButton.shift
        text: taskButton.text
        elide: Text.ElideRight
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
        font.bold: taskButton.active && !Theme.flat
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onPressed: taskButton.pressed()
        onClicked: (mouse) => {
            if (mouse.button === Qt.RightButton)
                taskButton.menuRequested(mouse.x, mouse.y);
            else
                taskButton.clicked();
        }
    }
}
