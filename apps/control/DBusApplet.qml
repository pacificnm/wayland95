import QtQuick
import QtQuick.Window
import Win95Ui
import Win95Control

// D-Bus: what programs offer each other. The services on the session bus or
// the system bus at the left; at the right the chosen one's objects, opened
// like folders into interfaces and their properties, methods and signals;
// underneath, everything about what's selected. It only looks: it calls
// nothing, changes nothing and starts nothing.
Window {
    id: win

    width: 780
    height: 520
    minimumWidth: 560
    minimumHeight: 320
    visible: true
    color: Theme.face
    title: "D-Bus - " + (viewer.bus === "system" ? "System Bus" : "Session Bus")

    // the selected row of the tree, or "": the details are the service's
    property string current: ""
    readonly property int rowHeight: 18
    // (nothing works by keys behind a message or menu)
    readonly property bool usable: !msgBox.visible && !popup.visible

    property var details: ({})
    function updateDetails() {
        var d = current ? viewer.treeDetails(current) : viewer.service ? viewer.serviceDetails(viewer.service) : {};
        // (the same again keeps what's selected in it)
        if (JSON.stringify(d) !== JSON.stringify(details))
            details = d;
    }
    onCurrentChanged: {
        updateDetails();
        detailBar.scrollTo(0);
    }

    function chooseBus(b) {
        current = "";
        viewer.bus = b;
    }
    function selectService(i) {
        if (viewer.services.count === 0)
            return;
        i = Math.max(0, Math.min(viewer.services.count - 1, i));
        current = "";
        viewer.service = viewer.services.keyAt(i);
        serviceList.positionViewAtIndex(i, ListView.Contain);
        updateDetails();
    }
    function selectRow(i) {
        if (viewer.tree.count === 0)
            return;
        i = Math.max(0, Math.min(viewer.tree.count - 1, i));
        current = viewer.tree.keyAt(i);
        tree.positionViewAtIndex(i, ListView.Contain);
    }
    function toggle(key) {
        var row = viewer.tree.get(viewer.tree.indexOf(key));
        if (row.expandable)
            viewer.setOpen(key, !row.open);
    }
    function find() {
        findField.forceActiveFocus();
        findField.input.selectAll();
    }
    function copyName() {
        viewer.copy(current ? details.title : viewer.service);
    }
    function copyDetails() {
        viewer.copy([details.title, details.info, details.body].filter(function (t) { return !!t; }).join("\n"));
    }

    DBusViewer {
        id: viewer
        filter: findField.text
        onServicesChanged: win.updateDetails()
        onTreeChanged: {
            // the selected row closed or gone
            if (win.current && viewer.tree.indexOf(win.current) < 0)
                win.current = "";
            win.updateDetails();
        }
    }

    readonly property var busMenu: [
        { text: "&Session Bus", checked: viewer.bus === "session", action: function () { win.chooseBus("session"); } },
        { text: "S&ystem Bus", checked: viewer.bus === "system", action: function () { win.chooseBus("system"); } },
        { separator: true },
        { text: "&Close", shortcut: "Ctrl+W", action: function () { win.close(); } },
    ]
    readonly property var viewMenu: [
        { text: "Services That &Aren't Running", checked: viewer.showStopped, action: function () { viewer.showStopped = !viewer.showStopped; } },
        { text: "&Unique Names (:1.x)", checked: viewer.showUnique, action: function () { viewer.showUnique = !viewer.showUnique; } },
        { text: "&Standard Interfaces", checked: viewer.showStandard, action: function () { viewer.showStandard = !viewer.showStandard; } },
        { separator: true },
        { text: "&Find...", shortcut: "Ctrl+F", action: win.find },
        { text: "&Refresh", shortcut: "F5", action: viewer.refresh },
    ]
    readonly property var editMenu: [
        { text: "Copy &Name", shortcut: "Ctrl+C", enabled: !!details.title, action: win.copyName },
        { text: "Copy &Details", enabled: !!details.title, action: win.copyDetails },
    ]

    Shortcut { sequence: "F5"; enabled: win.usable; onActivated: viewer.refresh() }
    Shortcut { sequence: "Ctrl+F"; enabled: win.usable; onActivated: win.find() }
    Shortcut { sequence: "Ctrl+W"; onActivated: win.close() }
    Shortcut {
        sequence: "Esc"
        enabled: win.usable
        onActivated: findField.activeFocus && findField.text ? findField.text = "" : win.close()
    }

    Component.onCompleted: serviceList.forceActiveFocus()

    component Label: Text {
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
        color: Theme.ink
    }

    MenuBar95 {
        id: menuBar
        x: 2
        y: 2
        width: parent.width - 4
        height: 20
        popupMenu: popup
        menus: [
            { title: "Bus", items: win.busMenu },
            { title: "Edit", items: win.editMenu },
            { title: "View", items: win.viewMenu },
            { title: "Help", items: [
                { text: "About D-Bus", action: function () {
                    msgBox.show("About D-Bus",
                                "D-Bus\n\nD-Bus is how programs ask each other for things. The session bus is your own programs', "
                                + "the system bus the whole computer's.\n\nThis window only looks: it calls no methods, changes no "
                                + "properties and starts no services.", "info", ["OK"]);
                } },
            ] },
        ]
    }

    // --- which bus, and Find
    Row {
        id: toolbar
        x: 8
        anchors.top: menuBar.bottom
        anchors.topMargin: 5
        height: 21
        spacing: 10
        RadioButton95 {
            anchors.verticalCenter: parent.verticalCenter
            text: "<u>S</u>ession bus"
            checked: viewer.bus === "session"
            onClicked: win.chooseBus("session")
        }
        RadioButton95 {
            anchors.verticalCenter: parent.verticalCenter
            text: "S<u>y</u>stem bus"
            checked: viewer.bus === "system"
            onClicked: win.chooseBus("system")
        }
    }
    Row {
        anchors.right: parent.right
        anchors.rightMargin: 6
        y: toolbar.y
        spacing: 6
        Label {
            anchors.verticalCenter: parent.verticalCenter
            text: "<u>F</u>ind service:"
            textFormat: Text.StyledText
        }
        TextField95 {
            id: findField
            width: 170
            onAccepted: serviceList.forceActiveFocus()
            Keys.onDownPressed: {
                serviceList.forceActiveFocus();
                if (serviceList.current < 0)
                    win.selectService(0);
            }
        }
        Button95 {
            width: 64
            text: "<u>R</u>efresh"
            enabled: !viewer.loading
            onClicked: viewer.refresh()
        }
    }

    // --- the services
    Bevel {
        id: servicesWell
        anchors.top: toolbar.bottom
        anchors.topMargin: 6
        anchors.bottom: showStoppedBox.top
        anchors.bottomMargin: 4
        x: 2
        width: divider.x - 2
        style: "sunken"
        face: Theme.window

        // Service, Process and PID
        readonly property int pidWidth: 50
        readonly property int processWidth: Math.round((width - 4) * 0.28)
        readonly property var widths: [width - 4 - processWidth - pidWidth, processWidth, pidWidth]

        Row {
            id: header
            x: 2
            y: 2
            Repeater {
                model: ["Service", "Process", "PID"]
                Item {
                    required property string modelData
                    required property int index
                    width: servicesWell.widths[index]
                    height: win.rowHeight
                    Bevel { anchors.fill: parent; style: "raised" }
                    Label {
                        x: 5
                        width: parent.width - 8
                        elide: Text.ElideRight
                        anchors.verticalCenter: parent.verticalCenter
                        text: parent.modelData
                    }
                }
            }
        }

        ListView {
            id: serviceList
            x: 2
            y: header.y + win.rowHeight
            width: parent.width - 4 - (serviceBar.visible ? serviceBar.width : 0)
            height: parent.height - y - 2
            clip: true
            interactive: false
            activeFocusOnTab: true
            keyNavigationEnabled: false
            model: viewer.services
            reuseItems: true
            boundsBehavior: Flickable.StopAtBounds

            // (counted again when the list changes)
            property int current: -1
            function locate() { current = viewer.services.indexOf(viewer.service); }
            Connections {
                target: viewer.services
                function onChanged() { serviceList.locate(); }
            }
            Connections {
                target: viewer
                function onServiceChanged() { serviceList.locate(); }
            }

            readonly property int page: Math.max(1, Math.floor(height / win.rowHeight) - 1)
            Keys.onPressed: (event) => {
                switch (event.key) {
                case Qt.Key_Up: win.selectService(current - 1); break;
                case Qt.Key_Down: win.selectService(current + 1); break;
                case Qt.Key_PageUp: win.selectService(current - page); break;
                case Qt.Key_PageDown: win.selectService(current + page); break;
                case Qt.Key_Home: win.selectService(0); break;
                case Qt.Key_End: win.selectService(viewer.services.count - 1); break;
                case Qt.Key_Right:
                case Qt.Key_Return:
                case Qt.Key_Enter:
                    tree.forceActiveFocus();
                    win.selectRow(0);
                    break;
                case Qt.Key_C:
                    if (!(event.modifiers & Qt.ControlModifier) || !viewer.service)
                        return;
                    win.copyName();
                    break;
                default:
                    return;
                }
                event.accepted = true;
            }

            delegate: Item {
                id: serviceRow
                required property var item
                required property int index
                readonly property bool isSelected: item.name === viewer.service
                readonly property bool lit: isSelected && serviceList.activeFocus
                readonly property color ink: lit ? Theme.selectionText : item.running ? Theme.text : Theme.disabledText
                width: serviceList.width
                height: win.rowHeight

                Rectangle {
                    anchors.fill: parent
                    color: serviceRow.lit ? Theme.selection : serviceRow.isSelected ? Theme.face : "transparent"
                }
                Label {
                    x: 4
                    width: servicesWell.widths[0] - 8
                    height: parent.height
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideMiddle
                    textFormat: Text.PlainText
                    text: serviceRow.item.name
                    color: serviceRow.ink
                }
                Label {
                    x: servicesWell.widths[0] + 4
                    width: servicesWell.widths[1] - 6
                    height: parent.height
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: !serviceRow.item.running ? "(not running)"
                        : serviceRow.item.process
                    color: serviceRow.ink
                }
                Label {
                    x: servicesWell.widths[0] + servicesWell.widths[1] + 4
                    width: parent.width - x - 1
                    height: parent.height
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    text: serviceRow.item.pid > 0 ? serviceRow.item.pid : ""
                    color: serviceRow.ink
                }
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onPressed: (mouse) => {
                        serviceList.forceActiveFocus();
                        win.selectService(serviceRow.index);
                        if (mouse.button === Qt.RightButton) {
                            var p = mapToItem(win.contentItem, mouse.x, mouse.y);
                            popup.popup(p.x, p.y, win.editMenu);
                        }
                    }
                }
            }

            WheelHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: (event) => serviceBar.scrollBy(-event.angleDelta.y / 120 * 54)
            }
        }
        ScrollBar95 {
            id: serviceBar
            anchors.right: parent.right
            anchors.rightMargin: 2
            y: serviceList.y
            height: serviceList.height
            flickable: serviceList
            stepSize: win.rowHeight
        }
        Label {
            anchors.centerIn: serviceList
            width: serviceList.width - 20
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            visible: viewer.services.count === 0
            textFormat: Text.PlainText
            text: viewer.error ? viewer.error
                : viewer.loading ? "Reading the bus..."
                : findField.text.trim() ? "No services match “" + findField.text.trim() + "”."
                : "There are no services to show."
            color: viewer.error ? Theme.onWindow("#c00000") : Theme.disabledText
        }
    }
    CheckBox95 {
        id: showStoppedBox
        x: 8
        anchors.bottom: showUniqueBox.top
        text: "Show services that <u>a</u>ren't running"
        checked: viewer.showStopped
        onToggled: (on) => {
            viewer.showStopped = on;
            checked = Qt.binding(function () { return viewer.showStopped; });
        }
    }
    CheckBox95 {
        id: showUniqueBox
        x: 8
        anchors.bottom: statusBar.top
        anchors.bottomMargin: 3
        text: "Show <u>u</u>nique names (:1.x)"
        checked: viewer.showUnique
        onToggled: (on) => {
            viewer.showUnique = on;
            checked = Qt.binding(function () { return viewer.showUnique; });
        }
    }

    // --- drag to share the width
    Item {
        id: divider
        property real share: 0.45
        x: Math.round(Math.max(200, Math.min(win.width - 260, win.width * share)))
        y: servicesWell.y
        width: 6
        height: statusBar.y - y
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.SizeHorCursor
            onPositionChanged: (mouse) => {
                if (pressed)
                    divider.share = mapToItem(win.contentItem, mouse.x, 0).x / win.width;
            }
        }
    }

    // --- the chosen service's objects
    Bevel {
        id: treeWell
        x: divider.x + divider.width
        y: servicesWell.y
        width: parent.width - x - 2
        height: splitter.y - y
        style: "sunken"
        face: Theme.window

        ListView {
            id: tree
            x: 2
            y: 2
            width: parent.width - 4 - (treeBar.visible ? treeBar.width : 0)
            height: parent.height - 4
            clip: true
            interactive: false
            activeFocusOnTab: true
            keyNavigationEnabled: false
            model: viewer.tree
            reuseItems: true
            boundsBehavior: Flickable.StopAtBounds

            readonly property int page: Math.max(1, Math.floor(height / win.rowHeight) - 1)
            Keys.onPressed: (event) => {
                var i = viewer.tree.indexOf(win.current);
                var row = viewer.tree.get(i);
                switch (event.key) {
                case Qt.Key_Up: win.selectRow(i - 1); break;
                case Qt.Key_Down: win.selectRow(i + 1); break;
                case Qt.Key_PageUp: win.selectRow(i - page); break;
                case Qt.Key_PageDown: win.selectRow(i + page); break;
                case Qt.Key_Home: win.selectRow(0); break;
                case Qt.Key_End: win.selectRow(viewer.tree.count - 1); break;
                case Qt.Key_Right:
                    // opens it, then goes in
                    if (row.expandable && !row.open)
                        viewer.setOpen(win.current, true);
                    else if (row.expandable)
                        win.selectRow(i + 1);
                    break;
                case Qt.Key_Left:
                    // closes it, or goes to what it's in
                    if (row.expandable && row.open) {
                        viewer.setOpen(win.current, false);
                    } else if (i > 0 && row.depth > 0) {
                        while (i > 0 && viewer.tree.get(i).depth >= row.depth)
                            --i;
                        win.selectRow(i);
                    } else {
                        serviceList.forceActiveFocus();
                        win.current = "";
                    }
                    break;
                case Qt.Key_Return:
                case Qt.Key_Enter:
                    win.toggle(win.current);
                    break;
                case Qt.Key_C:
                    if (!(event.modifiers & Qt.ControlModifier) || !win.current)
                        return;
                    win.copyName();
                    break;
                default:
                    return;
                }
                event.accepted = true;
            }

            delegate: Item {
                id: row
                required property var item
                required property int index
                readonly property string key: { item; return viewer.tree.keyAt(index); }
                readonly property bool isSelected: win.current !== "" && key === win.current
                readonly property bool lit: isSelected && tree.activeFocus
                readonly property color ink: lit ? Theme.selectionText : Theme.text
                width: tree.width
                height: win.rowHeight

                Rectangle {
                    anchors.fill: parent
                    color: row.lit ? Theme.selection : row.isSelected ? Theme.face : "transparent"
                }
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onPressed: (mouse) => {
                        tree.forceActiveFocus();
                        win.current = row.key;
                        if (mouse.button === Qt.RightButton) {
                            var p = mapToItem(win.contentItem, mouse.x, mouse.y);
                            popup.popup(p.x, p.y, win.editMenu);
                        }
                    }
                    onDoubleClicked: win.toggle(row.key)
                }

                // the [+]/[-] box
                Rectangle {
                    visible: row.item.expandable
                    x: 5 + row.item.depth * 16
                    anchors.verticalCenter: parent.verticalCenter
                    width: 9
                    height: 9
                    color: Theme.window
                    border.color: Theme.shadow
                    Rectangle { anchors.centerIn: parent; width: 5; height: 1; color: Theme.text }
                    Rectangle { anchors.centerIn: parent; width: 1; height: 5; color: Theme.text; visible: !row.item.open }
                    MouseArea {
                        anchors.fill: parent
                        anchors.margins: -3
                        onClicked: {
                            tree.forceActiveFocus();
                            win.current = row.key;
                            win.toggle(row.key);
                        }
                    }
                }
                Icon95 {
                    id: rowIcon
                    x: 18 + row.item.depth * 16
                    y: 1
                    name: row.item.problem ? "warning"
                        : row.item.kind === "object" ? "folder"
                        : row.item.kind === "interface" ? "book"
                        : row.item.kind === "method" ? "code"
                        : row.item.kind === "property" ? "tag"
                        : row.item.kind === "signal" ? "bell" : "info"
                }
                Label {
                    id: rowText
                    x: rowIcon.x + 20
                    width: Math.min(implicitWidth, Math.max(0, row.width - x - 2))
                    height: parent.height
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    text: row.item.text + (row.item.value !== "" ? " =" : "")
                    color: row.item.problem && row.item.kind === "note" && !row.lit ? Theme.onWindow("#c00000") : row.ink
                }
                Label {
                    x: rowText.x + rowText.width + 5
                    width: Math.max(0, row.width - x - 2)
                    height: parent.height
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                    visible: row.item.value !== ""
                    text: row.item.value
                    color: row.lit ? Theme.selectionText : row.item.problem ? Theme.onWindow("#c00000") : Theme.onWindow("#000080")
                }
            }

            WheelHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: (event) => treeBar.scrollBy(-event.angleDelta.y / 120 * 54)
            }
        }
        ScrollBar95 {
            id: treeBar
            anchors.right: parent.right
            anchors.rightMargin: 2
            y: tree.y
            height: tree.height
            flickable: tree
            stepSize: win.rowHeight
        }
        Label {
            anchors.centerIn: tree
            width: tree.width - 30
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: viewer.treeMessage
            color: Theme.disabledText
        }
    }

    // --- drag to share the height between the tree and the details
    Item {
        id: splitter
        property real share: 0.66
        x: treeWell.x
        y: Math.round(Math.max(treeWell.y + 80, Math.min(statusBar.y - 70, win.height * share)))
        width: treeWell.width
        height: 6
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.SizeVerCursor
            onPositionChanged: (mouse) => {
                if (pressed)
                    splitter.share = mapToItem(win.contentItem, 0, mouse.y).y / win.height;
            }
        }
    }

    // --- everything about what's selected
    Bevel {
        x: treeWell.x
        anchors.top: splitter.bottom
        anchors.bottom: statusBar.top
        anchors.bottomMargin: 2
        width: treeWell.width
        style: "sunken"
        face: Theme.window

        component Detail: TextEdit {
            width: parent.width
            visible: text !== ""
            readOnly: true
            selectByMouse: true
            wrapMode: TextEdit.WrapAtWordBoundaryOrAnywhere
            textFormat: TextEdit.PlainText
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSize
            color: Theme.text
            selectionColor: Theme.selection
            selectedTextColor: Theme.selectionText
        }

        Flickable {
            id: detailFlick
            x: 3
            y: 3
            width: parent.width - 6 - detailBar.width
            height: parent.height - 6
            clip: true
            contentWidth: width
            contentHeight: detailCol.height
            interactive: false
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: detailCol
                x: 2
                width: detailFlick.width - 4
                spacing: 4
                Detail { text: win.details.title || ""; font.bold: true }
                Detail { text: win.details.info || "" }
                Detail {
                    text: win.details.body || ""
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontSize - 1
                }
            }
            WheelHandler {
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                onWheel: (event) => detailBar.scrollBy(-event.angleDelta.y / 120 * 48)
            }
        }
        ScrollBar95 {
            id: detailBar
            anchors.right: parent.right
            anchors.rightMargin: 2
            y: 2
            height: parent.height - 4
            flickable: detailFlick
            stepSize: 16
        }
    }

    Bevel {
        id: statusBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 20
        style: "thinSunken"
        Label {
            x: 4
            width: parent.width - 24
            anchors.verticalCenter: parent.verticalCenter
            elide: Text.ElideRight
            text: viewer.loading ? "Reading the bus..."
                : viewer.error ? "Not connected to the bus"
                : viewer.runningCount + " service(s) running, " + viewer.stoppedCount + " more can be started"
                  + (findField.text.trim() ? "; " + viewer.services.count + " found" : "")
        }
        SizeGrip95 {
            anchors.right: parent.right
            anchors.rightMargin: 1
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 1
        }
    }

    Menu95 { id: popup }
    MessageBox95 { id: msgBox }
}
