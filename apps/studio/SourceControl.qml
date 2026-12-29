import QtQuick
import QtQuick.Window
import Win95Ui

// File > Source Control (Ctrl+Shift+G): the project's folder as a git repository, through
// Repositories (Repos: org.wayland95.Repositories, apps/common/repoactions.h).
// What's changed (each file's changes), Commit; Pull, Push, Fetch; the branch,
// a new one, another merged in; History; a pull request; and, for a folder that
// isn't one yet, Start a Repository and Publish to GitHub.
Window {
    id: sc
    title: "Source Control - " + (status.repo ? Win95Fs.fileName(status.root) : Win95Fs.fileName(folder))
    width: 780
    height: 560
    minimumWidth: 600
    minimumHeight: 420
    color: Theme.face
    visible: false

    property string folder: ""        // the project's folder
    property var saveFirst: null      // function(then): the project saved first (before a commit, or the files change)
    property var ignoreFiles: null    // function(): what a new repository leaves out (.gitignore)
    property var status: ({ repo: false, files: [], branch: "", ahead: 0, behind: 0 })
    property bool loaded: false
    property var branches: []
    property var remoteBranches: []
    property var checked: ({})        // path -> false when left out
    property string selectedFile: ""
    property string fileDiff: ""
    property var commits: []
    property string commitText: ""
    property int commitRow: -1
    property string message: ""
    property bool working: Repos.busy > 0
    property string prUrl: ""

    function open(path) {
        folder = path;
        show();
        raise();
        requestActivate();
        refresh();
    }
    function say(text) { message = text; }
    function plural(n, one, many) { return n + " " + (n === 1 ? one : many); }
    function fail(title, r) {
        say(title + " didn't work.");
        msgBox.show(title, r.error || "It didn't work.", "error", r.needsSignIn ? ["Use My GitHub Sign-in", "Cancel"] : ["OK"], function (i) {
            if (r.needsSignIn && i === 0)
                Repos.call("setupGit", {}, function (s) {
                    if (s.ok)
                        say("git now signs in to GitHub with your gh sign-in: try again.");
                    else
                        fail("Sign In", s);
                });
        });
    }
    function act(action, args, title, done) {
        args.folder = folder;
        Repos.call(action, args, function (r) {
            if (!r.ok)
                fail(title, r);
            else if (done)
                done(r);
            refresh();
        });
    }

    function refresh() {
        if (folder === "")
            return;
        Repos.call("status", { folder: folder }, function (s) {
            loaded = true;
            if (!s.ok) {
                say(s.error);
                return;
            }
            status = s;
            if (selectedFile && !s.files.some(function (f) { return f.path === selectedFile; })) {
                selectedFile = "";
                fileDiff = "";
            }
            if (!s.repo)
                return;
            Repos.call("branches", { folder: folder }, function (b) {
                if (b.ok) {
                    branches = b.branches.length ? b.branches : [b.current];
                    remoteBranches = b.remote;
                }
            });
            Repos.call("history", { folder: folder, count: 200 }, function (h) {
                if (h.ok)
                    commits = h.commits;
            });
        });
    }
    function commitPaths() {
        return status.files.filter(function (f) { return checked[f.path] !== false; }).map(function (f) { return f.path; });
    }
    function showDiff(path) {
        selectedFile = path;
        Repos.call("diff", { folder: folder, file: path }, function (r) {
            if (selectedFile === path)
                fileDiff = r.ok ? (r.text || "(no changes to show)") : r.error;
        });
    }
    function commit() {
        var paths = commitPaths(), summary = summaryField.text.trim(), more = descriptionField.text.trim();
        if (!summary || !paths.length)
            return;
        var go = function () {
            say("Committing " + plural(paths.length, "file", "files") + "...");
            // (every file: all of them, so a deleted one goes too)
            act("commit", { message: summary + (more ? "\n\n" + more : ""), files: paths.length === status.files.length ? [] : paths },
                "Commit", function (r) {
                summaryField.text = "";
                descriptionField.text = "";
                checked = {};
                say("Committed " + r.commit + " to " + r.branch + ".");
            });
        };
        saved(go);
    }
    // the project as the Studio has it, saved, then `then`
    function saved(then) {
        if (saveFirst)
            saveFirst(then);
        else
            then();
    }
    function push() {
        say("Pushing...");
        act("push", {}, "Push", function (r) { say(r.upToDate ? "GitHub has everything already." : "Pushed " + status.branch + "."); });
    }
    function pull() {
        saved(function () {
            say("Pulling...");
            act("pull", {}, "Pull", function (r) { say(r.upToDate ? "Up to date." : "Pulled."); });
        });
    }
    function fetchNow() {
        say("Fetching...");
        act("fetch", {}, "Fetch", function () { say("Fetched."); });
    }
    function switchTo(name) {
        if (name === status.branch)
            return;
        saved(function () {
            act("switchBranch", { name: name }, "Switch Branch", function () { say("Switched to " + name + "."); });
        });
    }
    function newBranch(name) {
        name = name.trim();
        if (!name)
            return;
        act("switchBranch", { name: name, create: true }, "New Branch", function () {
            newBranchField.text = "";
            say("Made " + name + ", and switched to it.");
        });
    }
    function mergeIn(name) {
        if (!name)
            return;
        saved(function () { mergeNow(name); });
    }
    function mergeNow(name) {
        say("Merging " + name + " into " + status.branch + "...");
        Repos.call("merge", { folder: folder, branch: name }, function (r) {
            refresh();
            if (r.ok) {
                say(r.upToDate ? status.branch + " has everything in " + name + " already." : "Merged " + name + " into " + status.branch + ".");
                return;
            }
            if (r.conflicts && r.conflicts.length) {
                say("Merging stopped: " + plural(r.conflicts.length, "file needs", "files need") + " fixing.");
                tabs.currentIndex = 0;
                msgBox.show("Merge", r.error, "warning", ["OK"], null);
                return;
            }
            fail("Merge", r);
        });
    }

    Shortcut { sequence: "Escape"; onActivated: if (!msgBox.visible) sc.close() }
    Shortcut { sequence: "F5"; onActivated: sc.refresh() }

    // ------------------------------------------------------------ not a repository
    Column {
        visible: sc.loaded && !sc.status.repo
        x: 24; y: 24
        width: sc.width - 48
        spacing: 12
        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSize + 3
            color: Theme.text
            text: "This project's folder isn't in a git repository yet."
        }
        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSize
            color: Theme.text
            text: "A repository keeps each version of the project you commit, so you can see what changed and when, "
                  + "go back, and share it on GitHub. It's made in " + sc.folder + "."
        }
        Button95 {
            width: 160
            text: "Start a Repository"
            isDefault: true
            onClicked: sc.act("init", {}, "Start a Repository", function () {
                // (what's made from the project, not the project: left out)
                if (sc.ignoreFiles)
                    StudioTools.ensureGitignore(sc.folder, sc.ignoreFiles());
                sc.say("A repository now: commit the project to keep this version.");
            })
        }
    }

    // ------------------------------------------------------------ the tool bar
    Row {
        id: toolbar
        visible: !!sc.status.repo
        x: 6; y: 4; spacing: 4; height: 26
        Label95 { height: 24; text: "Branch:" }
        ComboBox95 {
            width: 170
            popupMenu: popup
            model: sc.branches
            currentIndex: Math.max(0, sc.branches.indexOf(sc.status.branch))
            onActivated: (i) => sc.switchTo(sc.branches[i])
        }
        ToolButton95 { height: 24; text: "Fetch"; enabled: !!sc.status.remoteUrl && !sc.working; onClicked: sc.fetchNow() }
        ToolButton95 {
            height: 24
            text: "Pull" + (sc.status.behind ? " (" + sc.status.behind + ")" : "")
            enabled: !!sc.status.remoteUrl && !sc.working
            onClicked: sc.pull()
        }
        ToolButton95 {
            height: 24
            text: "Push" + (sc.status.ahead ? " (" + sc.status.ahead + ")" : "")
            enabled: !!sc.status.remoteUrl && !sc.status.noCommits && !sc.working
            onClicked: sc.push()
        }
        ToolButton95 { height: 24; text: "Refresh"; onClicked: sc.refresh() }
        ToolButton95 { height: 24; text: "Open in Repositories"; onClicked: Repos.show(sc.folder) }
    }
    // not on GitHub yet: published from here
    Row {
        id: publishRow
        visible: !!sc.status.repo && !sc.status.remoteUrl
        x: 8; y: 34; spacing: 6; height: visible ? 24 : 0
        Label95 { height: 22; text: "Not on GitHub yet. Name:" }
        TextField95 { id: publishName; width: 160; height: 22; text: Win95Fs.fileName(sc.status.root || "") }
        CheckBox95 { id: publishPrivate; anchors.verticalCenter: parent.verticalCenter; text: "Private"; checked: true }
        Button95 {
            width: 140; height: 22
            text: "Publish to GitHub"
            enabled: !sc.status.noCommits && publishName.text.trim() !== "" && !sc.working
            onClicked: {
                sc.say("Publishing to GitHub...");
                sc.act("publish", { name: publishName.text.trim(), "private": publishPrivate.checked }, "Publish to GitHub", function (r) {
                    sc.say("On GitHub: " + r.url);
                });
            }
        }
        Label95 { height: 22; visible: !!sc.status.noCommits; color: Theme.shadow; text: "(commit first)" }
    }
    Text {
        id: upstreamNote
        visible: !!sc.status.repo && !!sc.status.remoteUrl
        x: 10; y: 34; height: visible ? 20 : 0
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSize
        color: Theme.shadow
        text: (sc.status.slug ? "github.com/" + sc.status.slug : sc.status.remoteUrl || "")
              + (sc.status.upstream ? "   " + sc.status.branch + " follows " + sc.status.upstream
                 + (sc.status.ahead || sc.status.behind ? " (" + sc.status.ahead + " to push, " + sc.status.behind + " to pull)" : " (the same)")
                 : sc.status.noCommits ? "" : "   " + sc.status.branch + " isn't on GitHub yet: Push sends it")
    }

    TabWidget95 {
        id: tabs
        visible: !!sc.status.repo
        x: 6; y: 60
        width: sc.width - 12
        height: sc.height - y - 26
        titles: [sc.status.files.length ? "Changes (" + sc.status.files.length + ")" : "Changes", "History", "Branches", "Pull Request"]

        // -------------------------------------------------------- Changes
        Item {
            Rectangle {
                id: mergeBar
                visible: !!sc.status.merging
                width: parent.width; height: visible ? 28 : 0
                color: Theme.tint("#fff4c0")
                border.color: Theme.shadow
                Label95 {
                    x: 6; height: parent.height; width: parent.width - 140
                    elide: Text.ElideRight
                    text: "Merging: fix the files marked conflict, then commit."
                }
                Button95 { x: parent.width - 128; y: 3; width: 122; height: 22; text: "Abort Merge"; onClicked: sc.act("abortMerge", {}, "Abort Merge", function () { sc.say("The merge was taken back."); }) }
            }
            Item {
                id: filesPane
                y: mergeBar.height + (mergeBar.visible ? 4 : 0)
                width: 250
                height: parent.height - y - commitBox.height - 6
                CheckBox95 {
                    text: sc.plural(sc.status.files.length, "changed file", "changed files")
                    checked: sc.status.files.length > 0 && sc.commitPaths().length === sc.status.files.length
                    onToggled: (on) => {
                        var c = {};
                        sc.status.files.forEach(function (f) { c[f.path] = on; });
                        sc.checked = c;
                    }
                }
                Bevel {
                    y: 22; width: parent.width; height: parent.height - y
                    style: "sunken"; face: Theme.window
                    ListView {
                        id: fileList
                        x: 2; y: 2
                        width: parent.width - 4 - (fileScroll.visible ? fileScroll.width : 0)
                        height: parent.height - 4
                        clip: true
                        model: sc.status.files
                        boundsBehavior: Flickable.StopAtBounds
                        delegate: Item {
                            id: fileRow
                            required property var modelData
                            width: fileList.width
                            height: 20
                            readonly property bool chosen: sc.selectedFile === modelData.path
                            Rectangle { anchors.fill: parent; color: fileRow.chosen ? Theme.selection : "transparent" }
                            CheckBox95 {
                                x: 3
                                anchors.verticalCenter: parent.verticalCenter
                                checked: sc.checked[fileRow.modelData.path] !== false
                                onToggled: (on) => {
                                    var c = Object.assign({}, sc.checked);
                                    c[fileRow.modelData.path] = on;
                                    sc.checked = c;
                                }
                            }
                            Text {
                                x: 24; width: parent.width - x - 64
                                anchors.verticalCenter: parent.verticalCenter
                                text: fileRow.modelData.path
                                elide: Text.ElideLeft
                                color: fileRow.chosen ? Theme.selectionText : Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSize
                            }
                            Text {
                                x: parent.width - 62; width: 60
                                anchors.verticalCenter: parent.verticalCenter
                                horizontalAlignment: Text.AlignRight
                                text: fileRow.modelData.kind
                                color: fileRow.chosen ? Theme.selectionText : fileRow.modelData.kind === "conflict" ? Theme.onWindow("#b00000") : Theme.shadow
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontSize - 1
                            }
                            MouseArea { x: 22; width: parent.width - 22; height: parent.height; onClicked: sc.showDiff(fileRow.modelData.path) }
                        }
                    }
                    ScrollBar95 { id: fileScroll; flickable: fileList; anchors.right: parent.right; anchors.rightMargin: 2; y: 2; height: parent.height - 4; visible: needed }
                }
            }
            DiffView {
                x: filesPane.width + 6; y: filesPane.y
                width: parent.width - x
                height: filesPane.height
                diff: true
                text: sc.fileDiff
                placeholder: sc.status.files.length ? "Choose a file to see what changed in it." : "Nothing has changed since the last commit."
            }
            Column {
                id: commitBox
                y: parent.height - height
                width: parent.width
                spacing: 4
                TextField95 { id: summaryField; width: parent.width; height: 22; onAccepted: sc.commit() }
                TextField95 { id: descriptionField; width: parent.width; height: 22 }
                Row {
                    spacing: 8
                    Button95 {
                        width: 180; height: 23
                        text: "Commit to " + (sc.status.branch || "the branch")
                        isDefault: true
                        enabled: summaryField.text.trim() !== "" && sc.commitPaths().length > 0 && !sc.working
                        onClicked: sc.commit()
                    }
                    Label95 {
                        height: 23
                        color: Theme.shadow
                        text: summaryField.text === "" ? "Above: what changed, in a line (and more, if need be, below it)." : ""
                    }
                }
            }
        }

        // -------------------------------------------------------- History
        Item {
            Bevel {
                id: historyFrame
                width: parent.width; height: Math.round(parent.height * 0.45)
                style: "sunken"; face: Theme.window
                ListView {
                    id: historyList
                    x: 2; y: 2
                    width: parent.width - 4 - (historyScroll.visible ? historyScroll.width : 0)
                    height: parent.height - 4
                    clip: true
                    model: sc.commits
                    boundsBehavior: Flickable.StopAtBounds
                    delegate: Rectangle {
                        id: commitRow
                        required property var modelData
                        required property int index
                        width: historyList.width
                        height: 18
                        color: sc.commitRow === index ? Theme.selection : "transparent"
                        Row {
                            height: parent.height
                            Repeater {
                                model: [{ t: commitRow.modelData.short, w: 70 }, { t: commitRow.modelData.subject, w: historyList.width - 300 },
                                        { t: commitRow.modelData.author, w: 110 }, { t: commitRow.modelData.when, w: 120 }]
                                delegate: Text {
                                    required property var modelData
                                    width: modelData.w; height: 18; leftPadding: 4
                                    verticalAlignment: Text.AlignVCenter
                                    elide: Text.ElideRight
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSize
                                    color: sc.commitRow === commitRow.index ? Theme.selectionText : Theme.text
                                    text: modelData.t
                                }
                            }
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                sc.commitRow = commitRow.index;
                                var hash = commitRow.modelData.hash;
                                Repos.call("showCommit", { folder: sc.folder, hash: hash }, function (r) { sc.commitText = r.ok ? r.text : r.error; });
                            }
                        }
                    }
                }
                ScrollBar95 { id: historyScroll; flickable: historyList; anchors.right: parent.right; anchors.rightMargin: 2; y: 2; height: parent.height - 4; visible: needed }
                Text {
                    visible: sc.commits.length === 0
                    anchors.centerIn: parent
                    text: "No commits yet."
                    color: Theme.shadow
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSize
                }
            }
            DiffView {
                y: historyFrame.height + 6
                width: parent.width; height: parent.height - y
                diff: true
                text: sc.commitText
                placeholder: "Choose a commit to see what it changed."
            }
        }

        // -------------------------------------------------------- Branches
        Item {
            Column {
                width: parent.width
                spacing: 10
                Label95 { text: "On " + sc.status.branch + ". The branches here (click one to switch to it):" }
                Flow {
                    width: parent.width
                    spacing: 6
                    Repeater {
                        model: sc.branches
                        delegate: Button95 {
                            required property string modelData
                            width: Math.max(90, implicitWidth); height: 23
                            text: modelData === sc.status.branch ? modelData + " (now)" : modelData
                            enabled: modelData !== sc.status.branch && !sc.working
                            onClicked: sc.switchTo(modelData)
                        }
                    }
                }
                Row {
                    spacing: 6
                    Label95 { height: 22; text: "New branch:" }
                    TextField95 { id: newBranchField; width: 200; height: 22; onAccepted: sc.newBranch(text) }
                    Button95 { width: 120; height: 22; text: "Make It"; enabled: newBranchField.text.trim() !== "" && !sc.working; onClicked: sc.newBranch(newBranchField.text) }
                }
                Label95 { text: "(Your changes that aren't committed yet come along to it.)"; color: Theme.shadow }
                Item { width: 1; height: 8 }
                Row {
                    spacing: 6
                    Label95 { height: 22; text: "Merge" }
                    ComboBox95 {
                        id: mergeFrom
                        width: 200
                        popupMenu: popup
                        model: sc.branches.filter(function (b) { return b !== sc.status.branch; }).concat(sc.remoteBranches)
                    }
                    Label95 { height: 22; text: "into " + sc.status.branch }
                    Button95 {
                        width: 90; height: 22; text: "Merge"
                        enabled: mergeFrom.currentText !== "" && !sc.working && !sc.status.merging
                        onClicked: sc.mergeIn(mergeFrom.currentText)
                    }
                }
                Label95 {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    color: Theme.shadow
                    text: "What's in the other branch comes into this one. If both changed the same lines, the files to fix are shown on Changes."
                }
            }
        }

        // -------------------------------------------------------- Pull Request
        Item {
            Column {
                width: parent.width
                spacing: 6
                Label95 {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: !sc.status.slug ? "The repository has to be on GitHub for a pull request (publish it first)."
                          : "Asks for " + sc.status.branch + " to be merged into another branch on GitHub, where it can be looked over first. "
                            + "The branch is pushed first."
                }
                Row {
                    spacing: 6
                    Label95 { width: 60; height: 22; text: "Title:" }
                    TextField95 { id: prTitle; width: sc.width - 110; height: 22 }
                }
                Row {
                    spacing: 6
                    Label95 { width: 60; height: 22; text: "Into:" }
                    TextField95 { id: prBase; width: 160; height: 22 }
                    Label95 { height: 22; color: Theme.shadow; text: "(empty: the repository's main branch)" }
                }
                Label95 { text: "What it does, and why:" }
                Bevel {
                    width: parent.width; height: 150
                    style: "sunken"; face: Theme.window
                    TextEdit {
                        id: prBody
                        x: 4; y: 3; width: parent.width - 8; height: parent.height - 6
                        wrapMode: TextEdit.Wrap
                        textFormat: TextEdit.PlainText
                        selectByMouse: true
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSize
                        color: Theme.text
                    }
                }
                Row {
                    spacing: 8
                    Button95 {
                        width: 170; height: 23
                        text: "Create Pull Request"
                        enabled: !!sc.status.slug && prTitle.text.trim() !== "" && !sc.working && !sc.status.noCommits
                        onClicked: {
                            sc.say("Creating the pull request...");
                            sc.act("createPullRequest", { title: prTitle.text, body: prBody.text, base: prBase.text }, "Pull Request", function (r) {
                                sc.prUrl = r.url;
                                prTitle.text = "";
                                prBody.text = "";
                                sc.say("Pull request: " + r.url);
                            });
                        }
                    }
                    Button95 { visible: sc.prUrl !== ""; width: 150; height: 23; text: "Open It"; onClicked: Qt.openUrlExternally(sc.prUrl) }
                }
            }
        }
    }

    // the status bar
    Bevel {
        x: 2; y: sc.height - 22; width: sc.width - 4; height: 20
        style: "sunken"
        Label95 {
            x: 4; height: parent.height; width: parent.width - 8
            elide: Text.ElideRight
            text: sc.working ? (sc.message || "Working...") : sc.message !== "" ? sc.message : sc.folder
        }
    }

    Menu95 { id: popup }
    MessageBox95 { id: msgBox }

    // Repositories (or another program through it) changed this one: shown again
    Connections {
        target: Repos
        function onChanged(root) {
            if (sc.visible && root === sc.status.root && !sc.working)
                sc.refresh();
        }
    }
}
