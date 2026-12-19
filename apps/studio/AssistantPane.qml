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
        if (text === "" || engine.busy)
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
            if (e.send(studio.projectPath, text))
                input.text = "";
        });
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
            glyph: "↻"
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
            color: loginRow.good || claude.loginState === "checking" ? Theme.shadow : "#a00000"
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
                glyph: "↻"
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
        color: "#a00000"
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
            visible: pane.engine.transcript.length === 0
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
        ListView {
            id: talkView
            x: 4
            y: 4
            width: parent.width - 8 - (talkBar.needed ? talkBar.width : 0)
            height: parent.height - 8
            clip: true
            spacing: 6
            boundsBehavior: Flickable.StopAtBounds
            model: pane.engine.transcript
            // (the list is made again as each piece comes: back to the end)
            Connections {
                target: pane.engine
                function onTranscriptChanged() { Qt.callLater(talkView.positionViewAtEnd); }
            }
            delegate: Item {
                id: entry
                required property var modelData
                readonly property string kind: modelData.kind
                width: talkView.width
                height: entry.kind === "image" ? picture.height : body.y + body.height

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
                    visible: entry.kind !== "image"
                    y: who.height
                    width: parent.width
                    readOnly: true
                    selectByMouse: true
                    selectByKeyboard: true
                    persistentSelection: true // through its right-click menu
                    wrapMode: TextEdit.Wrap
                    textFormat: entry.kind === "assistant" ? TextEdit.MarkdownText : TextEdit.PlainText
                    color: entry.kind === "error" ? "#a00000"
                         : entry.kind === "note" ? Theme.shadow
                         : entry.kind === "tool" ? (entry.modelData.ok ? Theme.shadow : "#a00000")
                         : Theme.text
                    selectionColor: Theme.selection
                    selectedTextColor: Theme.selectionText
                    font.family: entry.kind === "tool" ? Theme.monoFamily : Theme.fontFamily
                    font.pixelSize: entry.kind === "tool" ? Theme.fontSize - 1 : Theme.fontSize
                    font.italic: entry.kind === "note"
                    text: entry.kind === "tool"
                          ? (entry.modelData.running ? "… " : entry.modelData.ok ? "✓ " : "✗ ") + entry.modelData.tool
                            + (entry.modelData.text ? "\n    " + entry.modelData.text.replace(/\n/g, "\n    ") : "")
                          : entry.modelData.text || (entry.kind === "assistant" ? "..." : "")
                    onLinkActivated: (link) => Qt.openUrlExternally(link)

                    HoverHandler { cursorShape: body.hoveredLink !== "" ? Qt.PointingHandCursor : Qt.IBeamCursor }
                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.RightButton
                        onClicked: (mouse) => pane.messageMenu(body, entry.kind === "tool" ? body.text : entry.modelData.text || "",
                                                               mouse.x, mouse.y)
                    }
                }
                Image {
                    id: picture
                    visible: entry.kind === "image"
                    width: Math.min(parent.width, implicitWidth)
                    height: visible ? (implicitWidth > 0 ? implicitHeight * width / implicitWidth : 0) : 0
                    fillMode: Image.PreserveAspectFit
                    smooth: true
                    source: entry.kind === "image" ? entry.modelData.image : ""
                }
            }
        }
        ScrollBar95 { id: talkBar; flickable: talkView; anchors.right: parent.right; anchors.rightMargin: 2; y: 2; height: parent.height - 4 }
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
        y: inputRow.y - height - 2
        width: parent.width
        height: 16
        elide: Text.ElideRight
        color: Theme.shadow
        text: pane.engine.busy ? pane.engine.status : ""
    }

    // what to ask
    Item {
        id: inputRow
        y: parent.height - height
        width: parent.width
        height: 23
        TextField95 {
            id: input
            width: parent.width - sendButton.width - 4
            height: parent.height
            enabled: !pane.engine.busy
            input.persistentSelection: true // through its right-click menu
            onAccepted: pane.sendText()
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.RightButton
                onClicked: (mouse) => pane.inputMenu(mouse.x, mouse.y)
            }
        }
        Button95 {
            id: sendButton
            anchors.right: parent.right
            width: 56
            height: parent.height
            text: pane.engine.busy ? "Stop" : "Send"
            onClicked: pane.engine.busy ? pane.engine.stop() : pane.sendText()
        }
    }

    function focusInput() { input.input.forceActiveFocus(); }

    // puts text on the clipboard
    TextEdit {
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
        var field = input.input;
        field.forceActiveFocus();
        var p = input.mapToItem(popupMenu, mx, my);
        var has = field.selectedText !== "";
        popupMenu.popup(p.x, p.y, [
            { text: "Cu&t", shortcut: "Ctrl+X", enabled: has, action: function () { field.cut(); field.forceActiveFocus(); } },
            { text: "&Copy", shortcut: "Ctrl+C", enabled: has, action: function () { field.copy(); field.forceActiveFocus(); } },
            { text: "&Paste", shortcut: "Ctrl+V", enabled: field.canPaste,
              action: function () { field.paste(); field.forceActiveFocus(); } },
            { separator: true },
            { text: "Select &All", shortcut: "Ctrl+A", enabled: field.text !== "",
              action: function () { field.forceActiveFocus(); field.selectAll(); } },
        ]);
    }
}
