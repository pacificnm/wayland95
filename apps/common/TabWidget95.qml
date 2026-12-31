import QtQuick

// Win95 property-sheet tabs: a row of tabs over a raised page. The selected
// tab stands 2px taller and merges into the page. Pages are the children,
// in order; only the current one is shown.
//
//   TabWidget95 {
//       titles: ["Background", "Settings"]
//       Item { ... }   // page 0
//       Item { ... }   // page 1
//   }
FocusScope {
    id: tabs

    property var titles: []
    property int currentIndex: 0
    default property alias pages: pageArea.data

    // called with a tab's number when it's chosen, instead of showing it
    // (for one whose currentIndex is a binding: a Studio app's TabControl)
    property var chosen: null
    property color textColor: Theme.text
    property string fontFamily: Theme.fontFamily
    property int fontSize: Theme.fontSize
    property bool fontBold: false
    property bool fontItalic: false
    property bool fontUnderline: false
    property string pageColor: ""       // "": the desktop's

    readonly property int tabHeight: 20

    // every page fills the tab area; only the current one is visible
    function updatePages() {
        for (var i = 0; i < pageArea.children.length; ++i) {
            var page = pageArea.children[i];
            if (page.anchors.fill !== pageArea)
                page.anchors.fill = pageArea;
            page.visible = (i === currentIndex);
        }
    }
    function choose(index) {
        if (chosen)
            chosen(index);
        else
            currentIndex = index;
    }
    // the tab under a point (-1: none)
    function tabAt(x, y) {
        for (var i = 0; i < tabRow.children.length; ++i) {
            var t = tabRow.children[i];
            if (t.index !== undefined && x >= tabRow.x + t.x && x < tabRow.x + t.x + t.width && y >= t.y && y < tabHeight)
                return t.index;
        }
        return -1;
    }
    onCurrentIndexChanged: updatePages()
    Component.onCompleted: updatePages()

    Keys.onPressed: (event) => {
        if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_Tab) {
            choose((currentIndex + 1) % titles.length);
            event.accepted = true;
        } else if ((event.modifiers & Qt.ControlModifier) && event.key === Qt.Key_Backtab) {
            choose((currentIndex + titles.length - 1) % titles.length);
            event.accepted = true;
        }
    }

    // the page frame
    Bevel {
        id: frame
        y: tabs.tabHeight
        width: parent.width
        height: parent.height - y
        style: "raised"
        role: "panel"
    }
    Rectangle {
        visible: tabs.pageColor !== ""
        x: frame.x + 2
        y: frame.y + 2
        width: frame.width - 4
        height: frame.height - 4
        color: visible ? tabs.pageColor : "transparent"
    }

    Item {
        id: pageArea
        x: 8
        y: frame.y + 10
        width: frame.width - 16
        height: frame.height - 18
    }

    Row {
        id: tabRow
        x: 2
        Repeater {
            model: tabs.titles
            delegate: Item {
                id: tab
                required property string modelData
                required property int index
                readonly property bool selected: tabs.currentIndex === index

                width: label.implicitWidth + 16
                height: tabs.tabHeight + (selected ? 2 : 0)
                y: selected && !Theme.flat && !Theme.square ? -2 : 0
                z: selected ? 1 : 0

                Bevel { // a square skin's: a row of joined buttons, the chosen one white
                    visible: Theme.square
                    width: parent.width
                    height: tabs.tabHeight
                    face: tab.selected ? Theme.highlight : Theme.face
                }
                Item {
                    anchors.fill: parent
                    visible: !Theme.flat && !Theme.square
                    Rectangle { // face, covering the page's top edge when selected
                        x: 1; y: 1
                        width: parent.width - 2
                        height: parent.height - (tab.selected ? 0 : 1)
                        color: Theme.face
                    }
                    Rectangle { x: 2; y: 0; width: parent.width - 4; height: 1; color: Theme.highlight }   // top
                    Rectangle { x: 0; y: 2; width: 1; height: parent.height - 2; color: Theme.highlight }  // left
                    Rectangle { x: 1; y: 1; width: 1; height: 1; color: Theme.highlight }                  // corner
                    Rectangle { x: parent.width - 2; y: 2; width: 1; height: parent.height - 2; color: Theme.shadow } // right
                    Rectangle { x: parent.width - 1; y: 2; width: 1; height: parent.height - 2; color: Theme.dark }
                    Rectangle { x: parent.width - 2; y: 1; width: 1; height: 1; color: Theme.dark }
                }
                Item { // a shaded skin's: a tab with round top corners, all as
                    // high as the selected one (which is in the accent color)
                    visible: Theme.shaded
                    width: parent.width + 1
                    height: tabs.tabHeight + 1
                    clip: true
                    Rectangle {
                        width: parent.width
                        height: parent.height + 6
                        radius: 4
                        gradient: tab.selected ? Theme.accentShade : Theme.buttonShade
                        border.color: tab.selected ? Theme.accentBorder : Theme.buttonBorder
                    }
                }
                Rectangle { // a flat skin's: a pill above the page
                    visible: Theme.flat && !Theme.shaded
                    x: 1
                    width: parent.width - 2
                    height: tabs.tabHeight - 2
                    radius: Math.min(Theme.buttonRadius, height / 2)
                    color: tab.selected ? Theme.accentFill : "transparent"
                    border.color: tab.selected ? Theme.accentBorder : "transparent"
                }

                Text {
                    id: label
                    anchors.centerIn: parent
                    // (in the middle of the tab, without the 2 pixels the selected one is over the page)
                    anchors.verticalCenterOffset: Theme.shaded || Theme.square ? (tab.selected ? -1 : 0) : Theme.flat ? (tab.selected ? -2 : -1) : tab.selected ? -1 : 1
                    text: tab.modelData
                    color: Theme.flat && tab.selected ? Theme.accentText : tabs.textColor
                    font.family: tabs.fontFamily
                    font.pixelSize: tabs.fontSize
                    font.bold: tabs.fontBold
                    font.italic: tabs.fontItalic
                    font.underline: tabs.fontUnderline
                }
                Loader {
                    active: tab.selected && tabs.activeFocus && !Theme.flat
                    x: label.x - 2
                    y: label.y - 1
                    width: label.implicitWidth + 4
                    height: label.implicitHeight + 2
                    sourceComponent: FocusRect95 {}
                }
                MouseArea {
                    anchors.fill: parent
                    onPressed: {
                        tabs.choose(tab.index);
                        tabs.forceActiveFocus();
                    }
                }
            }
        }
    }
}
