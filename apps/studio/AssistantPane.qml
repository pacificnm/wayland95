import QtQuick
import QtCore
import Win95Ui
import Win95Studio

// The Assistant (View > Assistant): Claude or a model in Ollama building
// the open project with the Studio's tools. Claude is Claude Code run as a
// child (ClaudeAgent), paid for by the Claude subscription it's signed in
// with or by an API key; Ollama is StudioAgent. What's asked goes with the
// saved project; each tool it uses is a line here, a form's picture shows
// as it's drawn, and the Studio follows each change to the file.
Item {
    id: pane

    required property var studio
    property Menu95 popupMenu
    property alias agent: agent
    property alias claude: claude
    property bool showOptions: false

    signal closeRequested()

    StudioAgent { id: agent }
    ClaudeAgent { id: claude }

    Settings {
        id: choice
        category: "assistant"
        // "subscription", "apikey" (Claude) or "ollama"; "" not chosen yet:
        // Claude when Claude Code is here, else Ollama
        property string provider: ""
    }
    readonly property string provider: choice.provider !== "" ? choice.provider
                                       : (claude.program !== "" ? "subscription" : "ollama")
    readonly property bool usingClaude: provider !== "ollama"
    // the one asked, and shown
    readonly property var engine: usingClaude ? claude : agent

    function setProvider(p) {
        if (engine.busy)
            return;
        choice.provider = p;
        if (p !== "ollama")
            claude.auth = p;
        opened();
    }

    // the pane was opened, or what's used changed: is it ready?
    function opened() {
        if (usingClaude) {
            claude.auth = provider;
            claude.checkLogin();
        } else {
            agent.refreshModels();
        }
    }

    function sendText() {
        var text = input.text.trim();
        var files = pane.pending;
        if ((text === "" && !files.length) || engine.busy)
            return;
        var e = engine;
        studio.ensureSaved(function () {
            // (another project: the chat so far stays with the last one, and a new one starts)
            if (pane.chatProject !== "" && pane.chatProject !== studio.projectPath && e.transcript.length) {
                pane.saveChat();
                e.clear();
                pane.chatId = "";
            }
            pane.chatProject = studio.projectPath;
            talkView.pinned = true; // (what's asked, and its answer, at the end)
            pane.debug("send " + JSON.stringify(text) + " " + files.length);
            if (e.send(studio.projectPath, text, files)) {
                input.text = "";
                pane.pending = [];
            }
        });
    }

    // ------------------------------------------------ attachments
    // pictures pasted and files attached or dropped: kept in the project's
    // folder (attachments/), sent with the next request
    property var pending: []
    Attachments { id: attachments }
    // (W95_ASSISTANT_DEBUG: for the tests)
    function debug(what) { if (attachments.debug) console.info("assistant: " + what); }
    property int entriesMade: 0
    onPendingChanged: debug("pending " + JSON.stringify(pending.map(function (a) { return a.path; })))
    // the project needs a folder first (a new one: saved)
    function withProjectFolder(then) {
        if (studio.projectPath !== "")
            then();
        else
            studio.saveAs(then);
    }
    function addPending(list) {
        if (!list || !list.length)
            return;
        var have = pane.pending.map(function (a) { return a.file; });
        pane.pending = pane.pending.concat(list.filter(function (a) { return have.indexOf(a.file) < 0; }));
        focusInput();
    }
    function removePending(i) {
        var a = pane.pending[i];
        var left = pane.pending.slice();
        left.splice(i, 1);
        pane.pending = left;
        attachments.discard(a);
    }
    function attachFiles(files) {
        if (!files || !files.length)
            return;
        var list = [];
        for (var i = 0; i < files.length; ++i)
            list.push(String(files[i]));
        withProjectFolder(function () { pane.addPending(attachments.addFiles(studio.projectPath, list)); });
    }
    function pickAttachments() {
        if (engine.busy)
            return;
        studio.pickAttachments(function (paths) { pane.attachFiles(paths); });
    }
    // Paste with a picture or files on the clipboard: attached (true);
    // false: only text, pasted as usual
    function pasteAttachments() {
        if (!attachments.clipboardHasAttachment())
            return false;
        withProjectFolder(function () { pane.addPending(attachments.pasteClipboard(studio.projectPath)); });
        return true;
    }

    // ------------------------------------------------ chats, kept with the project
    // (beside it: money.w95proj's in money.chats/, StudioTools.saveChat)
    property string chatId: ""         // the one shown ("" a new one)
    property string chatProject: ""    // the project it's about
    function saveChat() {
        var e = engine;
        if (chatProject === "" || !e.transcript.some(function (x) { return x.kind === "user"; }))
            return;
        var state = e.saveState();
        var now = JSON.stringify(state.transcript);
        if (now === savedText && chatId !== "")
            return; // (nothing new since it was kept, or opened)
        var id = StudioTools.saveChat(chatProject, {
            id: chatId, provider: provider, model: usingClaude ? claude.model : agent.model,
            transcript: state.transcript, context: state.context
        });
        if (id !== "") {
            chatId = id;
            savedText = now;
        }
    }
    property string savedText: ""
    // a new chat: this one kept (History has it)
    function newChat() {
        if (engine.busy)
            return;
        saveChat();
        engine.clear();
        chatId = "";
        chatProject = studio.projectPath;
        focusInput();
    }
    function openChat(id) {
        if (engine.busy || studio.projectPath === "")
            return;
        saveChat();
        var chat = StudioTools.loadChat(studio.projectPath, id);
        if (!chat.id)
            return;
        // (who it was with: Claude's conversations with Claude, Ollama's with Ollama)
        var wasOllama = chat.provider === "ollama";
        if (wasOllama !== !usingClaude)
            setProvider(wasOllama ? "ollama" : (chat.provider || "subscription"));
        if (wasOllama && chat.model)
            agent.model = chat.model;
        engine.clear();
        engine.restore(studio.projectPath, chat.transcript || [], chat.context || {});
        savedText = JSON.stringify(engine.saveState().transcript);
        chatId = id;
        chatProject = studio.projectPath;
    }
    function historyMenu(item) {
        if (!popupMenu)
            return;
        var list = studio.projectPath !== "" ? StudioTools.chats(studio.projectPath) : [];
        var items = [{ text: "&New Chat", enabled: !engine.busy, action: newChat }, { separator: true }];
        if (!list.length)
            items.push({ text: studio.projectPath === "" ? "(save the project first)" : "(no chats kept yet)", enabled: false });
        list.slice(0, 25).forEach(function (c) {
            var when = String(c.updated).replace("T", " ").slice(0, 16);
            items.push({ text: (c.id === chatId ? "• " : "") + c.title.replace(/&/g, "&&") + "    " + when,
                         enabled: !engine.busy, action: function () { pane.openChat(c.id); } });
        });
        if (list.length > 25)
            items.push({ text: "(" + (list.length - 25) + " older in the chats folder)", enabled: false });
        items.push({ separator: true });
        items.push({ text: "&Delete This Chat", enabled: chatId !== "" && !engine.busy, action: function () {
            StudioTools.removeChat(studio.projectPath, pane.chatId);
            pane.engine.clear();
            pane.chatId = "";
        } });
        items.push({ text: "Open the Chats &Folder", enabled: list.length > 0, action: function () {
            Qt.openUrlExternally("file://" + StudioTools.chatsFolder(studio.projectPath));
        } });
        var p = item.mapToItem(popupMenu, 0, item.height);
        popupMenu.popup(p.x, p.y, items);
    }
    // kept as it goes: a moment after each change, and when an answer ends
    Timer { id: saveTimer; interval: 1500; onTriggered: pane.saveChat() }
    Connections {
        target: pane.engine
        function onTranscriptChanged() { if (pane.chatProject !== "") saveTimer.restart(); }
        function onBusyChanged() { if (!pane.engine.busy) pane.saveChat(); }
    }
    // another project opened: its own chats (this one kept with the last)
    Connections {
        target: pane.studio
        function onProjectPathChanged() {
            if (pane.chatProject === "" || pane.chatProject === pane.studio.projectPath || pane.engine.busy)
                return;
            pane.saveChat();
            pane.engine.clear();
            pane.chatId = "";
            pane.chatProject = pane.studio.projectPath;
        }
    }

    // the title bar
    Rectangle {
        id: titleBar
        width: parent.width
        height: 18
        color: Theme.titleActiveStart
        Label95 { x: 4; height: parent.height; text: "Assistant"; color: Theme.titleActiveText; font.bold: true }
        Row {
            anchors.right: parent.right
            anchors.rightMargin: 6
            height: parent.height
            spacing: 10
            Label95 {
                id: historyLabel
                height: parent.height
                color: Theme.titleActiveText
                text: "History"
                MouseArea { anchors.fill: parent; anchors.margins: -3; onClicked: pane.historyMenu(historyLabel) }
            }
            Label95 {
                height: parent.height
                color: pane.engine.busy ? Theme.titleInactiveText : Theme.titleActiveText
                text: "New"
                MouseArea { anchors.fill: parent; anchors.margins: -3; enabled: !pane.engine.busy; onClicked: pane.newChat() }
            }
            Label95 {
                height: parent.height
                color: Theme.titleActiveText
                text: "✕"
                MouseArea { anchors.fill: parent; anchors.margins: -3; onClicked: pane.closeRequested() }
            }
        }
    }

    // who answers, and the options
    readonly property var providers: [
        { value: "subscription", label: "Claude (your subscription)" },
        { value: "apikey", label: "Claude (API key)" },
        { value: "ollama", label: "Ollama (this computer)" }
    ]
    Item {
        id: useRow
        y: 21
        width: parent.width
        height: 22
        Label95 { id: useLabel; width: 40; height: parent.height; text: "Use:" }
        ComboBox95 {
            x: useLabel.width + 4
            width: parent.width - x - options.width - 4
            height: parent.height
            popupMenu: pane.popupMenu
            enabled: !pane.engine.busy
            model: pane.providers.map(function (p) { return p.label; })
            currentIndex: Math.max(0, pane.providers.findIndex(function (p) { return p.value === pane.provider; }))
            onActivated: (index) => pane.setProvider(pane.providers[index].value)
        }
        ToolButton95 {
            id: options
            anchors.right: parent.right
            height: parent.height
            text: "Options"
            checked: pane.showOptions
            onClicked: pane.showOptions = !pane.showOptions
        }
    }

    // Claude's model
    readonly property var claudeModels: [
        { value: "", label: "Claude Code's choice" },
        { value: "opus", label: "Opus (the most capable)" },
        { value: "sonnet", label: "Sonnet" },
        { value: "haiku", label: "Haiku (the fastest)" },
        { value: "fable", label: "Fable" }
    ]
    Item {
        id: claudeModelRow
        visible: pane.usingClaude
        y: useRow.y + useRow.height + 3
        width: parent.width
        height: 22
        Label95 { id: claudeModelLabel; width: 40; height: parent.height; text: "Model:" }
        ComboBox95 {
            x: claudeModelLabel.width + 4
            width: parent.width - x
            height: parent.height
            popupMenu: pane.popupMenu
            model: {
                var list = pane.claudeModels.map(function (m) { return m.label; });
                if (pane.claudeModels.findIndex(function (m) { return m.value === claude.model; }) < 0)
                    list.push(claude.model);
                return list;
            }
            currentIndex: {
                var i = pane.claudeModels.findIndex(function (m) { return m.value === claude.model; });
                return i >= 0 ? i : model.length - 1;
            }
            onActivated: (index) => { claude.model = index < pane.claudeModels.length ? pane.claudeModels[index].value : claude.model; }
        }
    }

    // Ollama's model
    Item {
        id: modelRow
        visible: !pane.usingClaude
        y: useRow.y + useRow.height + 3
        width: parent.width
        height: 22
        Label95 { id: modelLabel; width: 40; height: parent.height; text: "Model:" }
        ComboBox95 {
            id: modelCombo
            x: modelLabel.width + 4
            width: parent.width - x - refresh.width - 2
            height: parent.height
            popupMenu: pane.popupMenu
            model: {
                var list = agent.models.slice();
                if (agent.model !== "" && list.indexOf(agent.model) < 0)
                    list.unshift(agent.model);
                return list;
            }
            currentIndex: Math.max(0, model.indexOf(agent.model))
            onActivated: (index) => { agent.model = model[index]; }
        }
        ToolButton95 {
            id: refresh
            anchors.right: parent.right
            width: 22
            height: parent.height
            glyph: "↻"; icon: "refresh"
            onClicked: agent.refreshModels()
        }
    }

    // Claude: is Claude Code here, and signed in (or is there a key)?
    Item {
        id: loginRow
        visible: pane.usingClaude
        y: claudeModelRow.y + claudeModelRow.height + 3
        width: parent.width
        height: visible ? Math.max(loginText.implicitHeight, 22) : 0
        readonly property bool good: claude.loginState === "ok"
        readonly property bool canSignIn: pane.provider === "subscription" && claude.program !== ""
                                          && (claude.loginState === "signedOut" || claude.loginState === "unknown")
        Label95 {
            id: loginText
            width: parent.width - loginButtons.width - 4
            wrapMode: Text.Wrap
            verticalAlignment: Text.AlignTop
            color: loginRow.good || claude.loginState === "checking" ? Theme.shadow : Theme.onWindow("#a00000")
            text: (loginRow.good ? "✓ " : "") + claude.loginText
        }
        Row {
            id: loginButtons
            anchors.right: parent.right
            spacing: 2
            ToolButton95 {
                visible: loginRow.canSignIn
                height: 22
                text: "Sign In"
                onClicked: claude.openSignIn()
            }
            ToolButton95 {
                width: 22
                height: 22
                glyph: "↻"; icon: "refresh"
                onClicked: claude.checkLogin()
            }
        }
    }
    // (no model chosen yet: the first that takes tools)
    Connections {
        target: agent
        function onModelsChanged() {
            if (agent.model === "" && agent.models.length > 0)
                agent.model = agent.models[0];
        }
    }

    // Claude's options
    Column {
        id: claudeOptions
        y: loginRow.y + loginRow.height + 4
        width: parent.width
        spacing: 3
        visible: pane.showOptions && pane.usingClaude
        height: visible ? implicitHeight : 0
        Row {
            spacing: 4
            Label95 { width: 76; height: 21; text: "Claude Code:" }
            TextField95 {
                width: claudeOptions.width - 80
                text: claude.programPath
                onAccepted: claude.programPath = text
                input.onActiveFocusChanged: if (!input.activeFocus && text !== claude.programPath) claude.programPath = text
                Label95 {
                    x: 4
                    height: parent.height
                    width: parent.width - 8
                    elide: Text.ElideMiddle
                    visible: parent.text === ""
                    color: Theme.shadow
                    text: claude.program !== "" ? claude.program : "claude (not found)"
                }
            }
        }
        Row {
            visible: pane.provider === "apikey"
            spacing: 4
            Label95 { width: 76; height: 21; text: "API key:" }
            TextField95 {
                width: claudeOptions.width - 80
                text: claude.apiKey
                input.echoMode: text.indexOf("${") === 0 ? TextInput.Normal : TextInput.Password
                onAccepted: claude.apiKey = text
                input.onActiveFocusChanged: if (!input.activeFocus && text !== claude.apiKey) claude.apiKey = text
                Label95 {
                    x: 4
                    height: parent.height
                    visible: parent.text === ""
                    color: Theme.shadow
                    text: "blank: ANTHROPIC_API_KEY"
                }
            }
        }
        CheckBox95 {
            text: "Let Claude change the project without asking"
            checked: claude.allowChanges
            onToggled: (on) => { claude.allowChanges = on; }
        }
    }

    // Ollama's options
    Column {
        id: optionsBox
        y: modelRow.y + modelRow.height + 4
        width: parent.width
        spacing: 3
        visible: pane.showOptions && !pane.usingClaude
        height: visible ? implicitHeight : 0
        Row {
            spacing: 4
            Label95 { width: 92; height: 21; text: "Ollama address:" }
            TextField95 {
                id: urlField
                width: optionsBox.width - 96
                text: agent.ollamaUrl
                onAccepted: { agent.ollamaUrl = text; agent.refreshModels(); }
                input.onActiveFocusChanged: if (!input.activeFocus && text !== agent.ollamaUrl) { agent.ollamaUrl = text; agent.refreshModels(); }
            }
        }
        Row {
            spacing: 4
            Label95 { width: 92; height: 21; text: "Context (tokens):" }
            TextField95 {
                width: 70
                text: agent.contextLength
                onAccepted: agent.contextLength = parseInt(text) || agent.contextLength
                input.onActiveFocusChanged: if (!input.activeFocus) agent.contextLength = parseInt(text) || agent.contextLength
            }
            Label95 { width: 44; height: 21; text: "  Steps:" }
            TextField95 {
                width: 40
                text: agent.maxSteps
                onAccepted: agent.maxSteps = parseInt(text) || agent.maxSteps
                input.onActiveFocusChanged: if (!input.activeFocus) agent.maxSteps = parseInt(text) || agent.maxSteps
            }
        }
        CheckBox95 {
            text: "Let the model think before it acts (slower)"
            checked: agent.think
            onToggled: (on) => { agent.think = on; }
        }
    }

    Label95 {
        id: modelsError
        y: optionsBox.y + optionsBox.height + (optionsBox.visible ? 4 : 0)
        width: parent.width
        height: visible ? implicitHeight + 4 : 0
        visible: !pane.usingClaude && agent.modelsError !== ""
        wrapMode: Text.Wrap
        verticalAlignment: Text.AlignTop
        color: Theme.onWindow("#a00000")
        text: agent.modelsError
    }

    // the conversation
    Item {
        id: talk
        y: pane.usingClaude ? claudeOptions.y + claudeOptions.height + 2 : modelsError.y + modelsError.height + 2
        width: parent.width
        height: (permissionBox.visible ? permissionBox.y : statusLine.y) - y - 2

        Bevel { anchors.fill: parent; style: "sunken"; face: Theme.window }
        Label95 {
            visible: pane.engine.entries.count === 0
            x: 8
            y: 8
            width: parent.width - 16
            wrapMode: Text.Wrap
            verticalAlignment: Text.AlignTop
            color: Theme.shadow
            text: "Ask for what you want, and the Assistant builds it in this project with the Studio's tools: "
                  + "\"Add a table of books with a title, an author and a rating\", \"Put a Save button on Form1\".\n\n"
                  + (pane.usingClaude
                     ? "Claude works through Claude Code, with only the Studio's tools: it asks before it changes the project "
                       + "(Options lets it go ahead). Undo takes back its changes one at a time."
                     : "It runs on this computer, in Ollama: nothing leaves it. Undo takes back its changes one at a time.")
        }
        Flickable {
            id: talkView
            x: 4
            y: 4
            width: parent.width - 8 - (talkBar.needed ? talkBar.width : 0)
            height: parent.height - 8
            clip: true
            contentWidth: width
            contentHeight: talkColumn.height
            boundsBehavior: Flickable.StopAtBounds
            // at the end (or near it): the end is followed as the answer
            // comes and pictures load; scrolled up, it's left where it is
            property bool pinned: true
            property bool following: false
            // (worked out each time: in a change handler, a binding on
            // contentHeight may not have caught up yet)
            readonly property real endY: Math.max(0, contentHeight - height)
            function lastY() { return Math.max(0, contentHeight - height); }
            function toEnd() {
                following = true;
                contentY = lastY();
                following = false;
            }
            function scrollBy(dy) {
                contentY = Math.max(0, Math.min(lastY(), contentY + dy));
            }
            onContentYChanged: {
                if (!following)
                    pinned = contentY >= lastY() - 24;
                if (attachments.debug)
                    viewSettled.restart();
            }
            onContentHeightChanged: {
                if (pinned)
                    toEnd();
                if (attachments.debug)
                    viewSettled.restart();
            }
            onHeightChanged: if (pinned) toEnd()
            // (the tests: where it is once it's still)
            Timer {
                id: viewSettled
                interval: 400
                onTriggered: pane.debug("view y " + Math.round(talkView.contentY) + " end " + Math.round(talkView.endY)
                                        + " pinned " + talkView.pinned + " entries " + pane.engine.entries.count
                                        + " made " + pane.entriesMade)
            }

            Connections {
                target: pane
                function onEngineChanged() { talkView.pinned = true; talkView.toEnd(); }
            }

            Column {
                id: talkColumn
                width: talkView.width
                spacing: 6
                Repeater {
                    model: pane.engine.entries
                    delegate: entryDelegate
                }
            }
        }
        ScrollBar95 { id: talkBar; flickable: talkView; anchors.right: parent.right; anchors.rightMargin: 2; y: 2; height: parent.height - 4 }

        // a file dragged here: attached
        DropArea {
            id: drop
            anchors.fill: parent
            enabled: !pane.engine.busy
            onEntered: (drag) => { drag.accepted = drag.hasUrls; }
            onDropped: (drag) => {
                if (!drag.hasUrls)
                    return;
                pane.attachFiles(drag.urls);
                drag.acceptProposedAction();
            }
            Rectangle {
                anchors.fill: parent
                anchors.margins: 2
                visible: drop.containsDrag
                color: "transparent"
                border.color: Theme.selection
                border.width: 2
                Label95 {
                    anchors.centerIn: parent
                    text: "Drop to attach"
                    color: Theme.selection
                    font.bold: true
                }
            }
        }
    }

    // one entry of the conversation
    Component {
        id: entryDelegate
        Item {
            id: entry
            required property var message
            readonly property string kind: message.kind
            readonly property var attached: message.attachments || []
            Component.onCompleted: pane.entriesMade++
            width: talkColumn.width
            height: entry.kind === "image" ? picture.height
                                           : body.y + body.height + (attachedFlow.visible ? attachedFlow.height + 4 : 0)

            Label95 {
                id: who
                visible: entry.kind === "user" || entry.kind === "assistant"
                height: visible ? 14 : 0
                font.bold: true
                text: entry.kind === "user" ? "You" : (pane.usingClaude ? "Claude" : "Assistant")
            }
            // selectable (drag, Ctrl+A in it) and copyable (Ctrl+C, or
            // right-click: Copy, Copy Message, Select All)
            TextEdit {
                id: body
                visible: entry.kind !== "image" && (text !== "" || entry.attached.length === 0)
                y: who.height
                width: parent.width
                height: visible ? implicitHeight : 0
                readOnly: true
                selectByMouse: true
                selectByKeyboard: true
                persistentSelection: true // through its right-click menu
                wrapMode: TextEdit.Wrap
                textFormat: entry.kind === "assistant" ? TextEdit.MarkdownText : TextEdit.PlainText
                color: entry.kind === "error" ? Theme.onWindow("#a00000")
                     : entry.kind === "note" ? Theme.shadow
                     : entry.kind === "tool" ? (entry.message.ok ? Theme.shadow : Theme.onWindow("#a00000"))
                     : Theme.text
                selectionColor: Theme.selection
                selectedTextColor: Theme.selectionText
                font.family: entry.kind === "tool" ? Theme.monoFamily : Theme.fontFamily
                font.pixelSize: entry.kind === "tool" ? Theme.fontSize - 1 : Theme.fontSize
                font.italic: entry.kind === "note"
                text: entry.kind === "tool"
                      ? (entry.message.running ? "… " : entry.message.ok ? "✓ " : "✗ ") + entry.message.tool
                        + (entry.message.text ? "\n    " + entry.message.text.replace(/\n/g, "\n    ") : "")
                      : entry.message.text || (entry.kind === "assistant" ? "..." : "")
                onLinkActivated: (link) => Qt.openUrlExternally(link)
                Keys.onPressed: (event) => { if (pane.scrollKey(event)) event.accepted = true; }

                HoverHandler { cursorShape: body.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.IBeamCursor }
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.RightButton
                    onClicked: (mouse) => pane.messageMenu(body, entry.kind === "tool" ? body.text : entry.message.text || "",
                                                           mouse.x, mouse.y)
                }
            }
            // what was sent with it: pictures small, files by name (a click opens one)
            Flow {
                id: attachedFlow
                visible: entry.attached.length > 0
                y: body.y + body.height + (body.visible ? 4 : 0)
                width: parent.width
                spacing: 4
                Repeater {
                    model: entry.attached
                    delegate: AttachmentChip {
                        required property var modelData
                        attachment: modelData
                        thumbHeight: 96
                        onOpened: Qt.openUrlExternally(pane.fileUrl(modelData.file))
                    }
                }
            }
            Image {
                id: picture
                visible: entry.kind === "image"
                width: Math.min(parent.width, implicitWidth)
                height: visible ? (implicitWidth > 0 ? implicitHeight * width / implicitWidth : 0) : 0
                fillMode: Image.PreserveAspectFit
                smooth: true
                source: entry.kind === "image" ? entry.message.image : ""
            }
        }
    }

    function fileUrl(file) {
        return "file://" + String(file).split("/").map(encodeURIComponent).join("/");
    }

    // a picture (small) or a file (its name), attached
    component AttachmentChip: Item {
        id: chip
        property var attachment: ({})
        property int thumbHeight: 40
        property bool removable: false
        signal opened()
        signal removed()
        readonly property bool isImage: attachment.image === true && thumb.status !== Image.Error
        width: Math.min(talkColumn.width, (isImage ? Math.max(thumb.paintedWidth, 24) + 6 : nameText.implicitWidth + 12)
                                          + (removable ? 16 : 0))
        height: isImage ? thumb.height + 6 : 20
        Bevel { anchors.fill: parent; style: "raised"; face: Theme.face }
        Image {
            id: thumb
            visible: chip.isImage
            x: 3
            y: 3
            // (a small picture as it is; a big one made small)
            height: Math.min(chip.thumbHeight, Math.max(16, implicitHeight))
            width: Math.min(height * 2, talkColumn.width - 6 - (chip.removable ? 16 : 0))
            fillMode: Image.PreserveAspectFit
            horizontalAlignment: Image.AlignLeft
            asynchronous: true
            sourceSize.height: chip.thumbHeight * 2
            source: chip.attachment.image ? pane.fileUrl(chip.attachment.file) : ""
        }
        Label95 {
            id: nameText
            visible: !chip.isImage
            x: 6
            width: chip.width - 12 - (chip.removable ? 16 : 0)
            height: chip.height
            elide: Text.ElideMiddle
            text: "📎 " + (chip.attachment.name || chip.attachment.path || "")
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: chip.opened()
        }
        Label95 {
            visible: chip.removable
            anchors.right: parent.right
            anchors.rightMargin: 3
            y: 2
            width: 12
            height: 14
            horizontalAlignment: Text.AlignHCenter
            text: "✕"
            MouseArea { anchors.fill: parent; anchors.margins: -2; onClicked: chip.removed() }
        }
    }

    // Claude asks before it changes the project
    Item {
        id: permissionBox
        visible: pane.usingClaude && claude.permission.tool !== undefined
        y: statusLine.y - height - 2
        width: parent.width
        height: visible ? permissionText.y + permissionText.height + 8 + permissionButtons.height + 6 : 0
        Bevel { anchors.fill: parent; style: "raised"; face: Theme.face }
        Label95 {
            id: permissionTitle
            x: 6
            y: 5
            width: parent.width - 12
            wrapMode: Text.Wrap
            font.bold: true
            text: "Claude wants to change the project: " + (claude.permission.summary || "")
        }
        Item {
            id: permissionText
            x: 6
            y: permissionTitle.y + permissionTitle.height + 4
            width: parent.width - 12
            height: Math.min(detail.contentHeight + 8, 110)
            Bevel { anchors.fill: parent; style: "sunken"; face: Theme.window }
            Flickable {
                id: detailView
                x: 3
                y: 3
                width: parent.width - 6 - (detailBar.needed ? detailBar.width : 0)
                height: parent.height - 6
                clip: true
                contentHeight: detail.contentHeight
                boundsBehavior: Flickable.StopAtBounds
                Text {
                    id: detail
                    width: detailView.width
                    wrapMode: Text.WrapAnywhere
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontSize - 2
                    color: Theme.text
                    text: claude.permission.detail || ""
                }
            }
            ScrollBar95 { id: detailBar; flickable: detailView; anchors.right: parent.right; anchors.rightMargin: 2; y: 2; height: parent.height - 4 }
        }
        Row {
            id: permissionButtons
            anchors.right: parent.right
            anchors.rightMargin: 6
            y: permissionText.y + permissionText.height + 6
            spacing: 4
            Button95 { width: 60; height: 23; text: "Allow"; onClicked: claude.answer(true, false) }
            Button95 { width: 92; height: 23; text: "Always Allow"; onClicked: claude.answer(true, true) }
            Button95 { width: 60; height: 23; text: "Don't"; onClicked: claude.answer(false, false) }
        }
    }

    Label95 {
        id: statusLine
        y: attachRow.y - height - 2
        width: parent.width
        height: 16
        elide: Text.ElideRight
        color: Theme.shadow
        text: pane.engine.busy ? pane.engine.status : ""
    }

    // what goes with the next request (✕ takes one off)
    Flow {
        id: attachRow
        visible: pane.pending.length > 0
        y: inputRow.y - (visible ? height + 3 : 0)
        width: parent.width
        spacing: 3
        Repeater {
            model: pane.pending
            delegate: AttachmentChip {
                required property var modelData
                required property int index
                attachment: modelData
                thumbHeight: 40
                removable: true
                onOpened: Qt.openUrlExternally(pane.fileUrl(modelData.file))
                onRemoved: pane.removePending(index)
            }
        }
    }

    // what to ask: Enter sends, Shift+Enter a new line
    Item {
        id: inputRow
        y: parent.height - height
        width: parent.width
        height: input.height
        // Attach...: files picked (a paperclip)
        Item {
            id: attachButton
            width: 23
            height: 23
            anchors.bottom: parent.bottom
            readonly property bool down: attachMouse.pressed && attachMouse.containsMouse
            opacity: pane.engine.busy ? 0.5 : 1
            Bevel { anchors.fill: parent; style: attachButton.down ? "sunken" : "raised"; face: Theme.face }
            Canvas {
                id: clip
                anchors.centerIn: parent
                anchors.horizontalCenterOffset: attachButton.down ? 1 : 0
                anchors.verticalCenterOffset: attachButton.down ? 1 : 0
                width: 10
                height: 15
                readonly property string skinArt: Theme.icon(["attach"], 15)
                onSkinArtChanged: requestPaint()
                SkinIcon { anchors.fill: parent; source: parent.skinArt }
                property color ink: Theme.text
                onInkChanged: requestPaint()
                onPaint: {
                    var c = getContext("2d");
                    c.reset();
                    if (skinArt !== "") {
                        c.clearRect(0, 0, width, height);
                        return;
                    }
                    c.strokeStyle = ink;
                    c.lineWidth = 1.2;
                    c.beginPath();
                    // the outer loop, the inner one, and the end
                    c.moveTo(7, 4);
                    c.lineTo(7, 11.5);
                    c.arc(4.5, 11.5, 2.5, 0, Math.PI, false);
                    c.lineTo(2, 3);
                    c.arc(5, 3, 3, Math.PI, 0, false);
                    c.lineTo(8, 11);
                    c.stroke();
                    c.beginPath();
                    c.moveTo(4.5, 5);
                    c.lineTo(4.5, 11);
                    c.stroke();
                }
            }
            MouseArea {
                id: attachMouse
                anchors.fill: parent
                enabled: !pane.engine.busy
                onClicked: pane.pickAttachments()
            }
            HoverHandler { id: attachHover }
            Rectangle {
                visible: attachHover.hovered && !attachMouse.pressed
                x: 0
                y: -height - 2
                width: tipText.implicitWidth + 8
                height: tipText.implicitHeight + 4
                color: Theme.tint("#ffffe1")
                border.color: Theme.text
                z: 10
                Label95 { id: tipText; x: 4; y: 2; text: "Attach files (or paste a picture, or drop files here)" }
            }
        }
        ChatInput {
            id: input
            x: attachButton.width + 3
            width: parent.width - x - sendButton.width - 4
            height: implicitHeight
            enabled: !pane.engine.busy
            placeholder: "Ask... (Shift+Enter: a new line)"
            keyHook: function (event) {
                if (event.matches(StandardKey.Paste))
                    return pane.pasteAttachments();
                return pane.scrollKey(event);
            }
            onSubmitted: pane.sendText()
            onHeightChanged: pane.debug("input height " + height)
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.RightButton
                onClicked: (mouse) => pane.inputMenu(mouse.x, mouse.y)
            }
        }
        Button95 {
            id: sendButton
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            width: 56
            height: 23
            text: pane.engine.busy ? "Stop" : "Send"
            onClicked: pane.engine.busy ? pane.engine.stop() : pane.sendText()
        }
    }

    // PageUp, PageDown, Ctrl+Home, Ctrl+End (in what to ask, or in a message):
    // the conversation scrolls
    function scrollKey(event) {
        var page = Math.max(20, talkView.height - 30);
        var ctrl = (event.modifiers & Qt.ControlModifier) !== 0;
        if (event.key === Qt.Key_PageUp) {
            talkView.scrollBy(-page);
        } else if (event.key === Qt.Key_PageDown) {
            talkView.scrollBy(page);
        } else if (ctrl && event.key === Qt.Key_End) {
            talkView.toEnd();
            talkView.pinned = true;
        } else if (ctrl && event.key === Qt.Key_Home) {
            talkView.contentY = 0;
        } else {
            return false;
        }
        return true;
    }

    function focusInput() { input.edit.forceActiveFocus(); }
    // something to ask started in the box (the Files list: "About PLAN.md: "),
    // unless something's being written there already
    function prompt(text) {
        if (input.text.trim() === "")
            input.text = text;
        input.edit.cursorPosition = input.text.length;
        focusInput();
    }

    // puts text on the clipboard
    TextEdit {
        color: Theme.ink
        id: clipboardHelper
        visible: false
        function put(t) {
            text = t;
            selectAll();
            copy();
            text = "";
        }
    }

    // right-click on a message: what's selected in it, or all of it (as
    // written: Claude's Markdown, code blocks and all)
    function messageMenu(edit, whole, mx, my) {
        if (!popupMenu)
            return;
        edit.forceActiveFocus();
        var p = edit.mapToItem(popupMenu, mx, my);
        popupMenu.popup(p.x, p.y, [
            { text: "&Copy", shortcut: "Ctrl+C", enabled: edit.selectedText !== "", action: function () { edit.copy(); } },
            { text: "Copy &Message", enabled: whole !== "", action: function () { clipboardHelper.put(whole); } },
            { separator: true },
            { text: "Select &All", shortcut: "Ctrl+A", action: function () { edit.forceActiveFocus(); edit.selectAll(); } },
        ]);
    }

    // right-click in what to ask
    function inputMenu(mx, my) {
        if (!popupMenu || !input.enabled)
            return;
        var field = input.edit;
        field.forceActiveFocus();
        var p = input.mapToItem(popupMenu, mx, my);
        var has = field.selectedText !== "";
        popupMenu.popup(p.x, p.y, [
            { text: "Cu&t", shortcut: "Ctrl+X", enabled: has, action: function () { field.cut(); field.forceActiveFocus(); } },
            { text: "&Copy", shortcut: "Ctrl+C", enabled: has, action: function () { field.copy(); field.forceActiveFocus(); } },
            { text: "&Paste", shortcut: "Ctrl+V", enabled: field.canPaste || attachments.clipboardHasAttachment(),
              action: function () { if (!pane.pasteAttachments()) field.paste(); field.forceActiveFocus(); } },
            { text: "Attac&h Files...", enabled: !pane.engine.busy, action: function () { pane.pickAttachments(); } },
            { separator: true },
            { text: "Select &All", shortcut: "Ctrl+A", enabled: field.text !== "",
              action: function () { field.forceActiveFocus(); field.selectAll(); } },
        ]);
    }
}
