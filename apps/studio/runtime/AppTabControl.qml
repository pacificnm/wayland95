import QtQuick
import Win95Ui

// TabControl ("Tabs" in the Toolbox): pages, one showing at a time. The
// elements whose TabControl is this one are on the page their TabPage says
// (0 is the first): AppForm seats them here as it opens. They keep the
// form's coordinates, are shown with their page, and move, hide and go
// grey with this.
AppElement {
    id: tabs

    property var pages: []          // their titles
    property int currentPage: 0
    signal changed()                // the person chose another page

    readonly property string page: pages && pages[currentPage] !== undefined ? String(pages[currentPage]) : ""

    // the person chose this page
    function choose(number) {
        if (!(number >= 0) || number >= pages.length || number === currentPage)
            return;
        currentPage = number;
        changed();
    }
    // a page's number by its title (or its number): -1 if there's none
    function pageNumber(what) {
        return typeof what === "number" ? (what >= 0 && what < pages.length ? what : -1) : pages.indexOf(String(what));
    }
    // the tab under a point, for the form designer: -1 if there's none
    function tabAt(x, y) { return strip.tabAt(x, y); }

    resetProperties: ["currentPage"]

    // --- its pages: each an item over the form's own area, made when needed
    property var sheets: ({})
    property point origin           // where this was as the form opened
    function sheet(number) {
        if (!sheets[number])
            sheets[number] = sheetPart.createObject(tabs, { number: number });
        return sheets[number];
    }
    Component {
        id: sheetPart
        Item {
            property int number
            x: -tabs.origin.x
            y: -tabs.origin.y
            width: tabs.origin.x + tabs.width
            height: tabs.origin.y + tabs.height
            visible: number === tabs.currentPage
        }
    }

    TabWidget95 {
        id: strip
        anchors.fill: parent
        titles: tabs.pages || []
        currentIndex: tabs.currentPage
        chosen: tabs.designMode ? null : tabs.choose
        activeFocusOnTab: !tabs.designMode
        focus: true
        textColor: tabs.textColor
        fontFamily: tabs.family
        fontSize: tabs.pixelSize
        fontBold: tabs.fontBold
        fontItalic: tabs.fontItalic
        fontUnderline: tabs.fontUnderline
        pageColor: tabs.backColor
        Keys.onLeftPressed: tabs.choose(tabs.currentPage - 1)
        Keys.onRightPressed: tabs.choose(tabs.currentPage + 1)
    }

    // Ctrl+Tab, from anything on a page too
    Keys.onPressed: (event) => {
        var n = pages.length;
        if (!(event.modifiers & Qt.ControlModifier) || n < 2)
            return;
        if (event.key === Qt.Key_Tab && !(event.modifiers & Qt.ShiftModifier))
            choose((currentPage + 1) % n);
        else if (event.key === Qt.Key_Backtab || event.key === Qt.Key_Tab)
            choose((currentPage + n - 1) % n);
        else
            return;
        strip.forceActiveFocus();
        event.accepted = true;
    }
}
