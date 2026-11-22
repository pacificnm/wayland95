import QtQuick
import Win95Ui
import Win95Studio

// The Assistant (View > Assistant): a model in Ollama building the open
// project with the Studio's tools (StudioAgent). What's asked goes with
// the saved project; each tool it uses is a line here, a form's picture
// shows as it's drawn, and the Studio follows each change to the file.
Item {
    id: pane

    required property var studio
    property Menu95 popupMenu
    property alias agent: agent
    property bool showOptions: false

    signal closeRequested()

    // (the models are read when the pane opens: Main.qml's toggleAssistant)
    StudioAgent { id: agent }

    function sendText() {
        var text = input.text.trim();
        if (text === "" || agent.busy)
            return;
        studio.ensureSaved(function () {
            if (agent.send(studio.projectPath, text))
                input.text = "";
        });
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
                height: parent.height
                color: agent.busy ? Theme.titleInactiveText : Theme.titleActiveText
                text: "Clear"
                MouseArea { anchors.fill: parent; anchors.margins: -3; enabled: !agent.busy; onClicked: agent.clear() }
            }
            Label95 {
                height: parent.height
                color: Theme.titleActiveText
                text: "✕"
                MouseArea { anchors.fill: parent; anchors.margins: -3; onClicked: pane.closeRequested() }
            }
        }
    }

    // the model, and the options
    Item {
        id: modelRow
        y: 21
        width: parent.width
        height: 22
        Label95 { id: modelLabel; height: parent.height; text: "Model:" }
        ComboBox95 {
            id: modelCombo
            x: modelLabel.width + 4
            width: parent.width - x - refresh.width - options.width - 4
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
            anchors.right: options.left
            anchors.rightMargin: 2
            width: 22
            height: parent.height
            glyph: "↻"
            onClicked: agent.refreshModels()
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
    // (no model chosen yet: the first that takes tools)
    Connections {
        target: agent
        function onModelsChanged() {
            if (agent.model === "" && agent.models.length > 0)
                agent.model = agent.models[0];
        }
    }

    Column {
        id: optionsBox
        y: modelRow.y + modelRow.height + 4
        width: parent.width
        spacing: 3
        visible: pane.showOptions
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
        visible: agent.modelsError !== ""
        wrapMode: Text.Wrap
        verticalAlignment: Text.AlignTop
        color: "#a00000"
        text: agent.modelsError
    }

    // the conversation
    Item {
        id: talk
        y: modelsError.y + modelsError.height + 2
        width: parent.width
        height: statusLine.y - y - 2

        Bevel { anchors.fill: parent; style: "sunken"; face: Theme.window }
        Label95 {
            visible: agent.transcript.length === 0
            x: 8
            y: 8
            width: parent.width - 16
            wrapMode: Text.Wrap
            verticalAlignment: Text.AlignTop
            color: Theme.shadow
            text: "Ask for what you want, and the Assistant builds it in this project with the Studio's tools: "
                  + "\"Add a table of books with a title, an author and a rating\", \"Put a Save button on Form1\".\n\n"
                  + "It runs on this computer, in Ollama: nothing leaves it. Undo takes back its changes one at a time."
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
            model: agent.transcript
            // (the list is made again as each piece comes: back to the end)
            Connections {
                target: agent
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
                    text: entry.kind === "user" ? "You" : "Assistant"
                }
                Text {
                    id: body
                    visible: entry.kind !== "image"
                    y: who.height
                    width: parent.width
                    wrapMode: Text.Wrap
                    textFormat: entry.kind === "assistant" ? Text.MarkdownText : Text.PlainText
                    color: entry.kind === "error" ? "#a00000"
                         : entry.kind === "note" ? Theme.shadow
                         : entry.kind === "tool" ? (entry.modelData.ok ? Theme.shadow : "#a00000")
                         : Theme.text
                    font.family: entry.kind === "tool" ? Theme.monoFamily : Theme.fontFamily
                    font.pixelSize: entry.kind === "tool" ? Theme.fontSize - 1 : Theme.fontSize
                    font.italic: entry.kind === "note"
                    text: entry.kind === "tool"
                          ? (entry.modelData.ok ? "✓ " : "✗ ") + entry.modelData.tool
                            + (entry.modelData.text ? "\n    " + entry.modelData.text.replace(/\n/g, "\n    ") : "")
                          : entry.modelData.text || (entry.kind === "assistant" ? "..." : "")
                    onLinkActivated: (link) => Qt.openUrlExternally(link)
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

    Label95 {
        id: statusLine
        y: inputRow.y - height - 2
        width: parent.width
        height: 16
        elide: Text.ElideRight
        color: Theme.shadow
        text: agent.busy ? agent.status : ""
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
            enabled: !agent.busy
            onAccepted: pane.sendText()
        }
        Button95 {
            id: sendButton
            anchors.right: parent.right
            width: 56
            height: parent.height
            text: agent.busy ? "Stop" : "Send"
            onClicked: agent.busy ? agent.stop() : pane.sendText()
        }
    }

    function focusInput() { input.input.forceActiveFocus(); }
}
