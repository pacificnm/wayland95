import QtQuick
import QtQuick.Window
import Win95Ui
import Win95App
import Win95Studio
import "qrc:/qt/qml/Win95App/anchors.js" as Anchors

// Wayland Studio: make Wayland 95 apps.
//
// A project (a .w95proj file) is the app's tables (the Data Designer), its
// forms (the form designer: elements on a grid, their properties, and code
// for their events) and where its data is kept (SQLite, MySQL or
// PostgreSQL). Run > Start runs it; File > Make Program writes it out as a
// program of its own.
//
// The project is one JavaScript object (`project`), changed only through
// change(), which keeps the undo history and bumps `revision`: everything
// that shows a piece of the project reads `revision` so it's redrawn.
Window {
    id: studio

    // (to fit a 1024x768 screen with the taskbar showing)
    width: 1000
    height: 680
    minimumWidth: 820
    minimumHeight: 540
    visible: true
    color: Theme.face
    title: (projectPath !== "" ? Win95Fs.fileName(projectPath) : "Project1") + (modified ? " *" : "") + " - Wayland Studio"

    property var project: JSON.parse(JSON.stringify(StudioTools.newProject()))
    property string projectPath: ""
    readonly property string projectDir: projectPath !== "" ? Win95Fs.parentDir(projectPath) : ""
    property bool modified: false
    property int revision: 0
    property var undoStack: []
    property var redoStack: []
    readonly property var registry: JSON.parse(JSON.stringify(StudioTools.registry()))

    // what's open in the middle: a form (as the "object" or its "code") or
    // a table (its "design" or its "data")
    property string viewKind: "form"
    property string viewName: "Form1"
    property string viewMode: "object"
    // the selected elements' names (none: the form itself); the last is
    // the one the Properties window shows
    property var selection: []
    // the Toolbox's element being placed ("": the pointer)
    property string tool: ""
    property string codeObject: ""
    property string codeEvent: "general"
    property var clipboard: []
    property int gridSize: 8
    property bool showGrid: true
    property bool showOutput: false
    property bool showAssistant: false
    property var outputLines: []
    property bool dataReady: false
    property bool quitting: false
    property var afterSave: null
    property string filePurpose: ""
    property var pictureCallback: null
    property var attachCallback: null
    // files to send to the Assistant (any kind, several): callback(paths)
    function pickAttachments(callback) {
        studio.attachCallback = callback;
        studio.filePurpose = "attach";
        fileDialog.mode = "open";
        fileDialog.filters = [
            { label: "All Files (*.*)", patterns: ["*"] },
            { label: "Pictures (*.png *.jpg *.gif *.webp)", patterns: ["*.png", "*.jpg", "*.jpeg", "*.gif", "*.webp", "*.bmp"] },
        ];
        fileDialog.filterIndex = 0;
        fileDialog.defaultSuffix = "";
        fileDialog.openAt(Win95Fs.homePath(), "");
    }

    property alias popupMenu: popup
    property alias msgBox: msgBox
    property alias dialogs: dialogs
    property alias dialogLayer: dialogLayer
    property alias db: db

    readonly property bool modalOpen: fileDialog.visible || msgBox.visible || popup.visible || dialogs.open
    readonly property bool showingShared: viewKind === "form" && viewMode === "code" && codeObject === sharedCode
    readonly property bool designing: viewKind === "form" && viewMode === "object"

    Component.onCompleted: {
        if (initialProject)
            openProject(initialProject);
    }
    onClosing: (close) => {
        if (modified && !quitting) {
            close.accepted = false;
            confirmDiscard(function () {
                studio.quitting = true;
                studio.close();
            });
            return;
        }
        StudioTools.stop();
    }

    AppDatabase { id: db }

    // ---------------------------------------------------------------- lookups

    function formNamed(name) {
        for (var i = 0; i < project.forms.length; ++i) {
            if (project.forms[i].name === name)
                return project.forms[i];
        }
        return null;
    }
    function tableNamed(name) {
        for (var i = 0; i < project.tables.length; ++i) {
            if (project.tables[i].name === name)
                return project.tables[i];
        }
        return null;
    }
    function currentForm() { return viewKind === "form" ? formNamed(viewName) : null; }
    function currentTable() { return viewKind === "table" ? tableNamed(viewName) : null; }
    function controlOf(form, name) {
        for (var i = 0; form && i < form.controls.length; ++i) {
            if (form.controls[i].name === name)
                return form.controls[i];
        }
        return null;
    }
    function elementInfo(type) {
        for (var i = 0; i < registry.elements.length; ++i) {
            if (registry.elements[i].type === type)
                return registry.elements[i];
        }
        return {};
    }
    property var propsCache: ({})
    function propsOf(type) {
        if (!propsCache[type])
            propsCache[type] = JSON.parse(JSON.stringify(StudioTools.elementProps(type)));
        return propsCache[type];
    }
    function uniqueName(prefix, taken) {
        for (var n = 1; ; ++n) {
            if (taken.indexOf(prefix + n) < 0)
                return prefix + n;
        }
    }
    // a DataGrid's headings on the canvas
    function gridColumns(control) {
        var form = currentForm();
        var name = (control.props && control.props.table) || (form && form.props.table) || "";
        var table = tableNamed(name);
        if (!table)
            return [name === "" ? "(no DataTable)" : name + "?"];
        var chosen = control.props && control.props.columns && control.props.columns.length ? control.props.columns : null;
        var out = [];
        if (!chosen) {
            for (var i = 0; i < table.fields.length; ++i)
                out.push({ name: table.fields[i].name, label: table.fields[i].label || table.fields[i].name, width: 0 });
        } else {
            // in Columns' order, each with its width ("Title:180", "Balance:96:money";
            // "=Balance" a calculated column)
            chosen.forEach(function (c) {
                var parts = String(c).split(":");
                var name = parts[0].trim(), calculated = name.charAt(0) === "=", width = 0;
                if (calculated)
                    name = name.slice(1).trim();
                for (var p = 1; p < parts.length; ++p) {
                    if (/^\s*\d+\s*$/.test(parts[p]))
                        width = parseInt(parts[p], 10);
                }
                var f = null;
                for (var j = 0; j < table.fields.length; ++j)
                    if (table.fields[j].name === name && !calculated)
                        f = table.fields[j];
                if (f || calculated || name === "id" || name === "created_on" || name === "modified_on")
                    out.push({ name: name, label: f ? (f.label || f.name) : name, width: width });
            });
        }
        return out.length ? out : ["(no fields)"];
    }

    // ------------------------------------------------------------- the project

    // every change to the project goes through here
    function change(fn) {
        var before = JSON.stringify(project);
        fn();
        project.forms.forEach(redock);
        project.forms.forEach(reseat);
        if (JSON.stringify(project) === before)
            return;
        var stack = undoStack;
        stack.push(before);
        if (stack.length > 100)
            stack.shift();
        undoStack = stack;
        redoStack = [];
        modified = true;
        revision++;
    }
    // A Menu and ToolBars sit across the top of the form, a Menu first,
    // in the order they were added: x, y and width are kept so here.
    // A StatusBar is along the bottom the same way.
    function isDocked(c) { return elementInfo(c.type).dock === true; }
    function atBottom(c) { return elementInfo(c.type).edge === "bottom"; }
    function redock(form) {
        var bottom = form.height;
        form.controls.filter(atBottom).reverse().forEach(function (c) {
            bottom -= c.height;
            c.x = 0;
            c.y = bottom;
            c.width = form.width;
        });
        var docked = form.controls.filter(function (c) { return isDocked(c) && !atBottom(c); });
        docked.sort(function (a, b) {
            var ma = a.type === "Menu" ? 0 : 1, mb = b.type === "Menu" ? 0 : 1;
            return ma !== mb ? ma - mb : form.controls.indexOf(a) - form.controls.indexOf(b);
        });
        var y = 0;
        docked.forEach(function (c) {
            c.x = 0;
            c.y = y;
            c.width = form.width;
            y += c.height;
        });
    }
    function dockedHeight(form) {
        return form.controls.filter(isDocked).reduce(function (h, c) { return h + c.height; }, 0);
    }
    // --- TabControls: an element on a page has its TabControl's Name and the
    // page's number (props.tabControl, props.tabPage); its x and y are the
    // form's all the same

    // the page each TabControl shows here ("Form1/tabControl1": 1), when it
    // isn't the one the program opens with
    property var shownPages: ({})
    function shownPage(form, tabs) {
        var n = shownPages[form.name + "/" + tabs.name];
        if (n === undefined)
            n = (tabs.props && tabs.props.currentPage) || 0;
        return Math.max(0, Math.min(n, ((tabs.props && tabs.props.pages) || []).length - 1));
    }
    function showPage(tabs, page) {
        var form = currentForm(), s = Object.assign({}, shownPages);
        s[form.name + "/" + tabs.name] = page;
        shownPages = s;
        selection = selection.filter(function (n) { return isShown(form, controlOf(form, n)); });
    }
    // the TabControl an element is on, or null
    function homeOf(form, c) {
        var t = c && c.props && c.props.tabControl ? controlOf(form, c.props.tabControl) : null;
        return t && t.type === "TabControl" && t !== c && !isDocked(c) ? t : null;
    }
    function isOn(form, c, tabs) {
        for (var t = homeOf(form, c), n = 0; t && n < 20; t = homeOf(form, t), ++n) {
            if (t === tabs)
                return true;
        }
        return false;
    }
    // whether the pages it's on are the ones showing
    function isShown(form, c) {
        for (var t = homeOf(form, c), n = 0; t && n < 20; c = t, t = homeOf(form, t), ++n) {
            if (((c.props && c.props.tabPage) || 0) !== shownPage(form, t))
                return false;
        }
        return c !== null;
    }
    // (chosen in the Properties window's list, or by a mistake's double-click)
    onSelectionChanged: {
        var form = currentForm(), c = form && selection.length ? controlOf(form, selection[selection.length - 1]) : null;
        if (!c || isShown(form, c))
            return;
        var s = Object.assign({}, shownPages);
        for (var t = homeOf(form, c), n = 0; t && n < 20; c = t, t = homeOf(form, t), ++n)
            s[form.name + "/" + t.name] = (c.props && c.props.tabPage) || 0;
        shownPages = s;
    }
    // these elements, and what's on the pages of the TabControls among them
    function family(form, list) {
        var tabs = list.filter(function (c) { return c.type === "TabControl"; });
        return form.controls.filter(function (c) {
            return list.indexOf(c) >= 0 || tabs.some(function (t) { return isOn(form, c, t); });
        });
    }
    function setHome(c, tabs, page) {
        if (!c.props)
            c.props = {};
        delete c.props.tabControl;
        delete c.props.tabPage;
        if (tabs) {
            c.props.tabControl = tabs.name;
            if (page > 0)
                c.props.tabPage = page;
        }
    }
    // elements put somewhere: on the page showing there, if there's a TabControl
    function rehome(form, list) {
        list.forEach(function (c) {
            if (isDocked(c) || list.some(function (o) { return o !== c && isOn(form, c, o); }))
                return;
            var x = c.x + c.width / 2, y = c.y + c.height / 2, over = null;
            form.controls.forEach(function (t) {
                if (t.type === "TabControl" && t !== c && !isOn(form, t, c) && isShown(form, t)
                    && x >= t.x && x < t.x + t.width && y >= t.y + 20 && y < t.y + t.height)
                    over = t;
            });
            if (over && homeOf(form, c) === over)
                return;
            setHome(c, over, over ? shownPage(form, over) : 0);
            reseat(form);
        });
    }
    // drawn after (over) the TabControl it's on; one that's on none that's there is on the form
    function reseat(form) {
        var out = [], put = {}, waiting = {};
        function place(c) {
            out.push(c);
            put[c.name] = true;
            (waiting[c.name] || []).forEach(place);
            delete waiting[c.name];
        }
        form.controls.forEach(function (c) {
            var t = homeOf(form, c);
            if (!t && c.props && (c.props.tabControl !== undefined || c.props.tabPage !== undefined))
                setHome(c, null);
            if (!t || put[t.name])
                place(c);
            else
                waiting[t.name] = (waiting[t.name] || []).concat([c]);
        });
        // (one on another that's on the first)
        Object.keys(waiting).forEach(function (k) {
            (waiting[k] || []).forEach(function (c) {
                setHome(c, null);
                if (!put[c.name])
                    place(c);
            });
        });
        if (out.some(function (c, i) { return c !== form.controls[i]; }))
            form.controls = out;
    }
    // an element moved and sized, with what's on its pages
    function place(form, c, r) {
        r = { x: Math.round(r.x), y: Math.round(r.y), width: Math.max(1, Math.round(r.width)), height: Math.max(1, Math.round(r.height)) };
        var with_ = c.type === "TabControl" ? placesOn(form, c, r) : {};
        form.controls.forEach(function (o) {
            if (with_[o.name])
                Object.assign(o, with_[o.name]);
        });
        Object.assign(c, r);
    }
    function placesOn(form, tabs, r) {
        return Anchors.places(form.controls, tabs, tabs || { x: 0, y: 0, width: form.width, height: form.height }, r,
                              function (c) { return homeOf(form, c); }, isDocked);
    }

    // the form's other elements down (or up) by `dy`, and the form taller
    // (or shorter) with them
    function shiftUndocked(form, dy) {
        form.controls.forEach(function (c) {
            if (!isDocked(c))
                c.y = Math.max(0, c.y + dy);
        });
        form.height = Math.max(24, form.height + dy);
    }

    function undo() {
        flush();
        if (undoStack.length === 0)
            return;
        var u = undoStack, r = redoStack;
        r.push(JSON.stringify(project));
        project = JSON.parse(u.pop());
        undoStack = u;
        redoStack = r;
        modified = true;
        fixView();
        revision++;
    }
    function redo() {
        flush();
        if (redoStack.length === 0)
            return;
        var u = undoStack, r = redoStack;
        u.push(JSON.stringify(project));
        project = JSON.parse(r.pop());
        undoStack = u;
        redoStack = r;
        modified = true;
        fixView();
        revision++;
    }
    // what's showing still has to be in the project
    function fixView() {
        if ((viewKind === "form" && !formNamed(viewName)) || (viewKind === "table" && !tableNamed(viewName)))
            viewKind = "";
        if (viewKind === "") {
            if (project.forms.length) {
                viewKind = "form";
                viewName = project.forms[0].name;
                viewMode = "object";
            } else if (project.tables.length) {
                viewKind = "table";
                viewName = project.tables[0].name;
                viewMode = "design";
            }
        }
        var form = currentForm();
        selection = form ? selection.filter(function (n) { return controlOf(form, n) !== null; }) : [];
        if (codeObject !== "" && codeObject !== sharedCode && (!form || !controlOf(form, codeObject))) {
            codeObject = "";
            codeEvent = "general";
        }
    }
    // the code window's text into the project
    function flush() { codeWindow.flush(); }

    function setProject(p, path) {
        closeData();
        project = JSON.parse(JSON.stringify(p));
        if (path !== projectPath || path === "")
            breakpoints = {};
        projectPath = path;
        StudioTools.watchProject(path);
        modified = false;
        undoStack = [];
        redoStack = [];
        selection = [];
        tool = "";
        codeObject = "";
        codeEvent = "general";
        viewKind = "";
        fixView();
        revision++;
    }
    function confirmDiscard(then) {
        flush();
        if (!modified) {
            then();
            return;
        }
        msgBox.show("Wayland Studio", "Save the changes to " + (projectPath !== "" ? Win95Fs.fileName(projectPath) : "this project") + "?",
                    "warning", ["Yes", "No", "Cancel"], function (i) {
            if (i === 0)
                ensureSaved(then);
            else if (i === 1)
                then();
        });
    }
    function newProject() {
        confirmDiscard(function () { setProject(StudioTools.newProject(), ""); });
    }
    function openProject(path) {
        var r = StudioTools.loadProject(path);
        if (!r.ok) {
            msgBox.show("Wayland Studio", r.error, "error", ["OK"], null);
            return;
        }
        setProject(r.project, path);
    }
    function showOpen() {
        confirmDiscard(function () {
            filePurpose = "open";
            fileDialog.mode = "open";
            fileDialog.filters = projectFilters;
            fileDialog.filterIndex = 0;
            fileDialog.defaultSuffix = "w95proj";
            fileDialog.openAt(projectDir !== "" ? projectDir : Win95Fs.homePath(), "");
        });
    }
    readonly property var projectFilters: [
        { label: "Wayland Studio Projects (*.w95proj)", patterns: ["*.w95proj"] },
        { label: "All Files (*.*)", patterns: ["*"] },
    ]
    function saveTo(path) {
        flush();
        var error = StudioTools.saveProject(path, project);
        if (error !== "") {
            msgBox.show("Wayland Studio", error, "error", ["OK"], null);
            return false;
        }
        projectPath = path;
        StudioTools.watchProject(path);
        modified = false;
        return true;
    }
    function saveAs(then) {
        flush();
        afterSave = then || null;
        filePurpose = "save";
        fileDialog.mode = "save";
        fileDialog.filters = projectFilters;
        fileDialog.filterIndex = 0;
        fileDialog.defaultSuffix = "w95proj";
        fileDialog.openAt(projectDir !== "" ? projectDir : Win95Fs.homePath(),
                          projectPath !== "" ? Win95Fs.fileName(projectPath) : project.app.name + ".w95proj");
    }
    function save() {
        if (projectPath === "")
            saveAs(null);
        else
            saveTo(projectPath);
    }
    // saved (asking where, the first time), then `then`
    function ensureSaved(then) {
        flush();
        if (projectPath === "") {
            saveAs(then);
            return;
        }
        if (modified && !saveTo(projectPath))
            return;
        then();
    }

    // ------------------------------------------------------------ what's open

    function openForm(name, mode) {
        flush();
        closeData();
        viewKind = "form";
        viewName = name;
        viewMode = mode || "object";
        selection = [];
        tool = "";
        codeObject = "";
        codeEvent = "general";
    }
    function openTable(name) {
        flush();
        closeData();
        viewKind = "table";
        viewName = name;
        viewMode = "design";
        selection = [];
        tool = "";
    }
    function setMode(mode) {
        flush();
        if (mode === viewMode)
            return;
        if (mode === "data") {
            connectData(function (ok) {
                if (ok)
                    studio.viewMode = "data";
            });
            return;
        }
        closeData();
        if (mode === "code" && codeEvent === "")
            codeEvent = "general";
        viewMode = mode;
        if (mode === "object")
            formDesigner.forceActiveFocus();
    }
    // an element's (or, "", the form's) code: its first event with code,
    // else its first event
    function viewCode(name) {
        flush();
        var form = currentForm();
        if (!form)
            return;
        var events, have;
        if (name === sharedCode) {
            events = [{ name: "general" }];
            have = {};
        } else if (name === "") {
            events = registry.form.events;
            have = form.code || {};
        } else {
            var c = controlOf(form, name);
            if (!c)
                return;
            events = elementInfo(c.type).events || [];
            have = c.events || {};
        }
        var pick = events.length ? events[0].name : "";
        for (var i = events.length - 1; i >= 0; --i) {
            if (have[events[i].name] && have[events[i].name].trim() !== "")
                pick = events[i].name;
        }
        codeObject = name;
        codeEvent = pick;
        viewMode = "code";
        codeWindow.focusEditor();
    }
    // the code window's Object for the project's Shared Code (no element can have that name)
    readonly property string sharedCode: "(Shared Code)"
    function openSharedCode() {
        if (!currentForm() && project.forms.length)
            openForm(project.forms[0].name, "code");
        viewCode(sharedCode);
    }
    function setCode(target, eventName, text) {
        var form = currentForm();
        if (!form)
            return;
        change(function () {
            if (target === sharedCode) {
                project.shared = text;
            } else if (target === "") {
                if (!form.code)
                    form.code = {};
                form.code[eventName] = text;
            } else {
                var c = controlOf(form, target);
                if (!c)
                    return;
                if (!c.events)
                    c.events = {};
                c.events[eventName] = text;
            }
        });
    }

    // the Data view's database: the project's, brought up to its tables
    function closeData() {
        if (dataReady || db.isOpen)
            db.close();
        dataReady = false;
    }
    function connectData(then) {
        ensureSaved(function () {
            closeData();
            db.setProxy(project.app.proxy || "", project.app.noProxy || "");
            db.setApis(project.apis || []);
            db.setSchema(project.tables);
            if (!db.open(project.database, projectDir)) {
                msgBox.show("Data", "The database didn't open.\n\n" + db.lastError + "\n\n(Project > Database says where it is.)",
                            "error", ["OK"], null);
                then(false);
                return;
            }
            var plan = db.schemaPlan();
            if (!plan.ok) {
                msgBox.show("Data", plan.error, "error", ["OK"], null);
                closeData();
                then(false);
                return;
            }
            if (plan.actions.length === 0) {
                dataReady = true;
                then(true);
                return;
            }
            msgBox.show("Data", "The database isn't up to the project yet. To do:\n\n" + plan.actions.join("\n")
                        + "\n\nMake these changes?", "question", ["Yes", "No"], function (i) {
                if (i !== 0) {
                    studio.closeData();
                    then(false);
                    return;
                }
                var r = db.syncSchema();
                if (!r.ok) {
                    msgBox.show("Data", r.error, "error", ["OK"], null);
                    studio.closeData();
                    then(false);
                    return;
                }
                studio.dataReady = true;
                then(true);
            });
        });
    }

    // ------------------------------------------------------------------ forms

    function addForm() {
        flush();
        var name = uniqueName("Form", project.forms.map(function (f) { return f.name; }));
        change(function () {
            project.forms.push({ name: name, width: 400, height: 296, props: { title: name }, code: {}, controls: [] });
            if (!project.app.startForm)
                project.app.startForm = name;
        });
        openForm(name, "object");
    }
    // a form to keep a table's records with: a label and an element for
    // each field (by its type), the records in a grid, and New, Save, Delete
    // the tables the project's database has that the project doesn't, into it
    // (`quiet`: say nothing if there are none: after Project > Database)
    function importTables(quiet) {
        var go = function () {
            closeData();
            db.setProxy(project.app.proxy || "", project.app.noProxy || "");
            db.setApis(project.apis || []);
            db.setSchema(project.tables);
            if (!db.open(project.database, projectDir)) {
                if (!quiet)
                    msgBox.show("Import Tables", "The database didn't open.\n\n" + db.lastError
                                + "\n\n(Project > Database says where it is.)", "error", ["OK"], null);
                closeData();
                return;
            }
            var r = db.readSchema();
            closeData();
            if (!r.ok) {
                msgBox.show("Import Tables", r.error, "error", ["OK"], null);
                return;
            }
            // (one the project has already, by either name: not again)
            var have = {};
            project.tables.forEach(function (t) { have[(t.dbName || t.name).toLowerCase()] = true; have[t.name.toLowerCase()] = true; });
            var fresh = r.tables.filter(function (t) { return !have[(t.dbName || t.name).toLowerCase()]; });
            if (fresh.length === 0) {
                if (!quiet)
                    msgBox.show("Import Tables", "Every table in the database is in the project already.", "info", ["OK"], null);
                return;
            }
            var where = project.database.driver === "sqlite" ? (project.database.file || "data.db")
                      : (project.database.name || "The database");
            var choose = function () {
                dialogs.chooseImport(where, fresh, r.notes.filter(function (n) {
                    return fresh.some(function (t) { return n.indexOf((t.dbName || t.name) + " ") === 0 || n.indexOf((t.dbName || t.name) + ".") === 0; });
                }), function (chosen, makeForms) { studio.addImported(chosen, makeForms); });
            };
            if (quiet)
                msgBox.show("Database", where + " has " + fresh.length + (fresh.length === 1 ? " table" : " tables")
                            + " the project doesn't. Bring them into the project, to build forms around them?",
                            "question", ["Yes", "No"], function (i) { if (i === 0) choose(); });
            else
                choose();
        };
        // (after Project > Database, a project that isn't saved yet isn't made to be: a
        // server doesn't need its folder, and a SQLite file beside it isn't there yet)
        if (quiet && projectPath === "") {
            var file = project.database.file || "data.db";
            if (project.database.driver === "sqlite" && !/^(\/|~\/)/.test(file))
                return;
            go();
        } else {
            ensureSaved(go);
        }
    }
    function addImported(chosen, makeForms) {
        flush();
        change(function () {
            chosen.forEach(function (t) {
                var table = JSON.parse(JSON.stringify(t));
                delete table.records;
                project.tables.push(table);
            });
        });
        if (makeForms)
            chosen.forEach(function (t) { studio.addFormForTable(t.name); });
        say("Imported " + chosen.map(function (t) { return t.name; }).join(", ") + ".");
        if (!makeForms && chosen.length)
            openTable(chosen[0].name);
    }

    // an OpenAPI / Swagger description (a file, or a web address typed as its name):
    // its API, its keys as secrets, and the tables it has to choose from
    function importApiDescription(pathOrUrl) {
        var apiNames = (project.apis || []).map(function (a) { return a.name; });
        var r = db.readApiDescription(pathOrUrl, "");
        if (r.ok && apiNames.indexOf(r.api.name) >= 0)
            r = db.readApiDescription(pathOrUrl, uniqueName(r.api.name, apiNames));
        if (!r.ok) {
            msgBox.show("Import API Description", r.error, "error", ["OK"], null);
            return;
        }
        var have = project.tables.map(function (t) { return t.name; });
        var tables = r.tables.map(function (t) {
            var copy = JSON.parse(JSON.stringify(t));
            if (have.some(function (h) { return h.toLowerCase() === copy.name.toLowerCase(); }))
                copy.name = uniqueName(r.api.name.charAt(0).toUpperCase() + r.api.name.substring(1) + copy.name, have);
            have.push(copy.name);
            return copy;
        });
        var title = (r.title || r.api.name) + (r.version ? " " + r.version : "");
        var bringIn = function (chosen, makeForms) {
            flush();
            change(function () {
                project.apis = (project.apis || []).concat([r.api]);
                if (r.secrets.length) {
                    var secrets = (project.secrets || []).slice();
                    r.secrets.forEach(function (s) {
                        if (!secrets.some(function (x) { return x.name === s.name; }))
                            secrets.push(s);
                    });
                    project.secrets = secrets;
                }
                chosen.forEach(function (t) {
                    var table = JSON.parse(JSON.stringify(t));
                    delete table.detail;
                    project.tables.push(table);
                });
            });
            if (makeForms)
                chosen.forEach(function (t) { studio.addFormForTable(t.name); });
            say("Added the API " + r.api.name + " (" + (r.api.baseUrl || "no address yet") + ")"
                + (chosen.length ? " and " + chosen.map(function (t) { return t.name; }).join(", ") : "") + ".");
            r.notes.forEach(function (n) { say("    " + n); });
            if (r.secrets.length)
                say("    Its key is asked for when the program first runs, or now in Project > Secrets...: "
                    + r.secrets.map(function (s) { return s.name; }).join(", "));
            if (r.other.length) {
                say(r.graphql ? "    It does these too, with Db.graphql(\"" + r.api.name + "\", query, variables):"
                              : "    It does these too, with Db.callApi(\"" + r.api.name + "\", ...) or Db.callApiAsync:");
                r.other.slice(0, 40).forEach(function (o) { say("        " + o); });
                if (r.other.length > 40)
                    say("        (and " + (r.other.length - 40) + " more)");
            }
            if (!makeForms && chosen.length)
                openTable(chosen[0].name);
        };
        var choose = function () {
            if (tables.length === 0) {
                msgBox.show("Import API Description", title + " has no lists to make tables of. Add its API to the project anyway?",
                            "question", ["Yes", "No"], function (i) { if (i === 0) bringIn([], false); });
                return;
            }
            dialogs.chooseImport(title, tables, r.notes, bringIn,
                                 title + " is added as the API " + r.api.name + ", and these lists it has can be tables. Ticked ones come in;"
                                 + " what else it does is listed in the Output window, for " + (r.graphql ? "Db.graphql." : "Db.callApi."));
        };
        // more than one server (production, a sandbox...): which one the app uses (Project > APIs... changes it later)
        var servers = (r.servers || []).slice(0, 4);
        if (servers.length > 1) {
            msgBox.show("Import API Description", title + " is at more than one address:\n\n"
                        + servers.map(function (s, i) { return (i + 1) + ". " + s.url + (s.description ? "  (" + s.description + ")" : ""); }).join("\n")
                        + "\n\nWhich one should the program use? (Project > APIs... can change it later.)",
                        "question", servers.map(function (s, i) { return "Server " + (i + 1); }), function (i) {
                if (i >= 0 && i < servers.length)
                    r.api.baseUrl = servers[i].url;
                choose();
            });
            return;
        }
        choose();
    }

    // an API's endpoint, as a table (Project > Add API Table)
    function addApiTable() {
        if (!(project.apis || []).length) {
            msgBox.show("Add API Table", "The project has no APIs yet: Project > APIs... adds one (its address, and how to sign in).",
                        "info", ["OK"], null);
            return;
        }
        flush();
        dialogs.addApiTable(project.apis, project.tables.map(function (t) { return t.name.toLowerCase(); }), function (table, makeForm) {
            studio.change(function () {
                project.tables.push(table);
                // JSON:API: its own media type, both ways
                if (table.jsonApi) {
                    project.apis.forEach(function (a) {
                        if (a.name !== table.api)
                            return;
                        var h = a.headers || [];
                        if (!h.some(function (x) { return /^\s*content-type\s*:/i.test(x); }))
                            a.headers = h.concat(["Accept: application/vnd.api+json", "Content-Type: application/vnd.api+json"]);
                    });
                }
            });
            studio.say("Added " + table.name + " (" + table.api + " " + table.endpoint + ").");
            if (makeForm)
                studio.addFormForTable(table.name);
            else
                studio.openTable(table.name);
        });
    }

    function addFormForTable(tableName) {
        var table = typeof tableName === "string" ? tableNamed(tableName) : currentTable();
        if (!table)
            return;
        flush();
        var formName = table.name + "Form";
        if (StudioTools.formNameProblem(formName) !== "" || formNamed(formName))
            formName = uniqueName(table.name + "Form", project.forms.map(function (f) { return f.name; }));
        var controls = [], taken = [], y = 12, first = "";
        function named(base, suffix) {
            var n = base.charAt(0).toLowerCase() + base.substring(1) + suffix;
            if (StudioTools.elementNameProblem(n) !== "" || taken.indexOf(n) >= 0)
                n = uniqueName(n.replace(/[^A-Za-z0-9_]/g, "") || "element", taken);
            taken.push(n);
            return n;
        }
        table.fields.forEach(function (f) {
            var caption = f.label || f.name, t = f.type, h = t === "memo" ? 60 : 21;
            var datey = t === "date" || t === "time" || t === "datetime";
            var kind = t === "boolean" ? "CheckBox" : t === "choice" || t === "lookup" ? "ComboBox" : datey ? "DateTimePicker" : "TextBox";
            var name = named(f.name, kind === "CheckBox" ? "Check" : kind === "ComboBox" ? "Combo" : kind === "DateTimePicker" ? "Picker" : "Box");
            if (kind !== "CheckBox")
                controls.push({ type: "Label", name: named(f.name, "Label"), x: 12, y: y + 2, width: 92, height: 17,
                                props: { text: caption + ":" }, events: {} });
            var props = { field: f.name };
            if (kind === "CheckBox")
                props.text = caption;
            if (t === "memo")
                props.multiLine = true;
            if (datey) {
                props.mode = t === "date" ? "Date" : t === "time" ? "Time" : "Date and Time";
                // (one the database sets by itself is shown, not picked)
                if (f.auto)
                    props.enabled = false;
            }
            controls.push({ type: kind, name: name, x: 108, y: y, width: 180, height: kind === "CheckBox" ? 17 : h, props: props, events: {} });
            if (first === "" && kind === "TextBox")
                first = name;
            y += h + 7;
        });
        var buttonsY = y + 5, gridHeight = Math.max(160, buttonsY + 24 - 12);
        var buttons = [
            ["newButton", "New", "form.newRecord();" + (first !== "" ? "\n" + first + ".forceActiveFocus();" : "")],
            ["saveButton", "Save", "form.save();"],
            ["deleteButton", "Delete", "if (form.isNew)\n    return;\n"
                + "form.msgBox(\"Delete this record?\", \"Delete\", \"question\", [\"Yes\", \"No\"], function (answer) {\n"
                + "    if (answer === 0)\n        form.deleteRecord();\n});"],
        ];
        buttons.forEach(function (b, i) {
            var props = { text: b[1] };
            if (b[0] === "saveButton")
                props.isDefault = true;
            controls.push({ type: "Button", name: named(b[0], ""), x: 12 + i * 92, y: buttonsY, width: 84, height: 24,
                            props: props, events: { clicked: b[2] } });
        });
        controls.push({ type: "DataGrid", name: named("grid", ""), x: 304, y: 12, width: 328, height: gridHeight, props: {}, events: {} });
        change(function () {
            project.forms.push({ name: formName, width: 644, height: 12 + gridHeight + 12,
                                 props: { title: table.label || table.name, table: table.name }, code: {}, controls: controls });
            if (!project.app.startForm)
                project.app.startForm = formName;
        });
        openForm(formName, "object");
    }
    function addControl(type, x, y, w, h) {
        var form = currentForm(), info = elementInfo(type);
        if (!form || !info.type)
            return;
        var name = uniqueName(info.prefix, form.controls.map(function (c) { return c.name; }));
        var props = {};
        for (var i = 0; i < info.props.length; ++i) {
            if (info.props[i].usesName)
                props[info.props[i].name] = name.charAt(0).toUpperCase() + name.substring(1);
            if (info.props[i].initial !== undefined)
                props[info.props[i].name] = JSON.parse(JSON.stringify(info.props[i].initial));
        }
        var control = { type: type, name: name, x: Math.max(0, x), y: Math.max(0, y),
                        width: w > 0 ? w : info.size[0], height: h > 0 ? h : info.size[1], props: props, events: {} };
        if (info.dock) {
            // across the top (a Menu has one height, whatever was dragged out);
            // what's on the form moves down to make room
            if (type === "Menu" && form.controls.some(function (c) { return c.type === "Menu"; })) {
                msgBox.show("Menu", "This form has a Menu already: its Menus property (…) edits it.", "info", ["OK"], null);
                return;
            }
            control.height = type === "Menu" ? info.size[1] : (h >= 20 ? h : info.size[1]);
            change(function () {
                // (a StatusBar: the form's taller, and nothing moves)
                if (atBottom(control))
                    form.height += control.height;
                else
                    shiftUndocked(form, control.height);
                form.controls.push(control);
            });
            selection = [name];
            formDesigner.forceActiveFocus();
            return;
        }
        change(function () {
            // (a Frame or a Shape goes behind what's there: things are put on top of it)
            if (info.behind)
                form.controls.unshift(control);
            else
                form.controls.push(control);
            rehome(form, [control]);
            // (a TabControl drawn around what's there already: that goes on its first page)
            if (type === "TabControl")
                form.controls.forEach(function (c) {
                    if (c !== control && !isDocked(c) && homeOf(form, c) === homeOf(form, control) && isShown(form, c)
                        && c.x >= control.x && c.x + c.width <= control.x + control.width
                        && c.y >= control.y + 20 && c.y + c.height <= control.y + control.height)
                        setHome(c, control, 0);
                });
        });
        selection = [name];
        formDesigner.forceActiveFocus();
        // (a Graph: its editor at once, to say what it shows)
        if (info.editor === "graph")
            Qt.callLater(function () {
                dialogs.editGraph(control.props.graph || {}, function (settings) { studio.setProperty("graph", settings); });
            });
    }
    // the Toolbox, double-clicked: one in the middle of the form
    function addControlCentered(type) {
        var form = currentForm(), info = elementInfo(type);
        if (!form || !info.type)
            return;
        var snap = function (v) { return Math.round(v / gridSize) * gridSize; };
        var x = snap((form.width - info.size[0]) / 2), y = snap((form.height - info.size[1]) / 2);
        // not exactly on top of the last one put there
        while (form.controls.some(function (c) { return c.x === x && c.y === y; })) {
            x += gridSize;
            y += gridSize;
        }
        addControl(type, x, y, 0, 0);
        tool = "";
    }
    function selected() {
        var form = currentForm(), out = [];
        for (var i = 0; form && i < selection.length; ++i) {
            var c = controlOf(form, selection[i]);
            if (c)
                out.push(c);
        }
        return out;
    }
    function moveSelected(dx, dy) {
        var list = selected(), form = currentForm();
        change(function () {
            family(form, list).forEach(function (c) {
                c.x += dx;
                c.y += dy;
            });
            rehome(form, list);
        });
    }
    function resizeSelected(dw, dh) {
        var list = selected(), form = currentForm();
        change(function () {
            list.forEach(function (c) { place(form, c, { x: c.x, y: c.y, width: c.width + dw, height: c.height + dh }); });
        });
    }
    function setGeometry(name, x, y, w, h) {
        var form = currentForm(), c = controlOf(form, name);
        if (!c)
            return;
        change(function () { place(form, c, { x: x, y: y, width: w, height: h }); });
    }
    // where the anchored elements go when the form is made w x h: { name: { x, y, width, height } }
    function anchoredPlaces(form, w, h) {
        return placesOn(form, null, { x: 0, y: 0, width: w, height: h });
    }
    function setFormSize(w, h) {
        var form = currentForm();
        if (!form)
            return;
        w = Math.max(48, Math.round(w));
        h = Math.max(24, Math.round(h));
        change(function () {
            var places = anchoredPlaces(form, w, h);
            form.controls.forEach(function (c) {
                if (places[c.name])
                    Object.assign(c, places[c.name]);
            });
            form.width = w;
            form.height = h;
        });
    }
    function deleteSelected() {
        var form = currentForm();
        if (!form || selection.length === 0)
            return;
        var names = family(form, selected()).map(function (c) { return c.name; });
        change(function () {
            var going = form.controls.filter(function (c) { return names.indexOf(c.name) >= 0 && isDocked(c); });
            var tall = function (list) { return list.reduce(function (h, c) { return h + c.height; }, 0); };
            var freed = tall(going.filter(function (c) { return !atBottom(c); }));
            form.height = Math.max(24, form.height - tall(going.filter(atBottom)));
            form.controls = form.controls.filter(function (c) { return names.indexOf(c.name) < 0; });
            if (freed > 0)
                shiftUndocked(form, -freed);
        });
        selection = [];
    }
    function copy() {
        var form = currentForm();
        if (!form)
            return;
        clipboard = family(form, selected()).map(function (c) { return JSON.parse(JSON.stringify(c)); });
    }
    function cut() {
        copy();
        deleteSelected();
    }
    function paste() {
        var form = currentForm();
        if (!form || clipboard.length === 0 || !designing)
            return;
        var taken = form.controls.map(function (c) { return c.name; }), names = [], renamed = {};
        var copies = clipboard.map(function (c) {
            var n = JSON.parse(JSON.stringify(c));
            n.name = taken.indexOf(c.name) < 0 ? c.name : uniqueName(elementInfo(c.type).prefix, taken);
            taken.push(n.name);
            names.push(n.name);
            renamed[c.name] = n.name;
            n.x += gridSize * 2;
            n.y += gridSize * 2;
            return n;
        });
        // (what's on the pages of a TabControl that's pasted too goes on the new one's)
        var tops = copies.filter(function (n) {
            var home = n.props ? renamed[n.props.tabControl] : undefined;
            if (home !== undefined)
                n.props.tabControl = home;
            return home === undefined;
        });
        change(function () {
            tops.forEach(function (c) { setHome(c, null); });
            copies.forEach(function (c) { form.controls.push(c); });
            rehome(form, tops);
        });
        names = tops.map(function (c) { return c.name; });
        // (pasting again steps on from these)
        clipboard = copies.map(function (c) { return JSON.parse(JSON.stringify(c)); });
        selection = names;
    }
    function selectAll() {
        var form = currentForm();
        if (form && designing)
            selection = form.controls.filter(function (c) { return isShown(form, c); }).map(function (c) { return c.name; });
    }
    function restack(front) {
        var form = currentForm();
        if (!form || selection.length === 0)
            return;
        var names = family(form, selected()).map(function (c) { return c.name; });
        change(function () {
            var picked = form.controls.filter(function (c) { return names.indexOf(c.name) >= 0; });
            var rest = form.controls.filter(function (c) { return names.indexOf(c.name) < 0; });
            form.controls = front ? rest.concat(picked) : picked.concat(rest);
        });
    }
    // line the selection up with its last-chosen element, or make it that one's size
    function align(how) {
        var list = selected(), form = currentForm();
        if (list.length === 0)
            return;
        var lead = list[list.length - 1];
        // (what's on a TabControl that's selected too goes with it)
        list = list.filter(function (c) { return !list.some(function (o) { return isOn(form, c, o); }); });
        change(function () {
            if (how === "centerH" || how === "centerV") {
                var x1 = 1e9, y1 = 1e9, x2 = -1e9, y2 = -1e9;
                list.forEach(function (c) {
                    x1 = Math.min(x1, c.x); y1 = Math.min(y1, c.y);
                    x2 = Math.max(x2, c.x + c.width); y2 = Math.max(y2, c.y + c.height);
                });
                var dx = how === "centerH" ? Math.round((form.width - (x2 - x1)) / 2) - x1 : 0;
                var dy = how === "centerV" ? Math.round((form.height - (y2 - y1)) / 2) - y1 : 0;
                family(form, list).forEach(function (c) { c.x += dx; c.y += dy; });
                return;
            }
            list.forEach(function (c) {
                var r = { x: c.x, y: c.y, width: c.width, height: c.height };
                if (how === "left") r.x = lead.x;
                else if (how === "right") r.x = lead.x + lead.width - c.width;
                else if (how === "top") r.y = lead.y;
                else if (how === "bottom") r.y = lead.y + lead.height - c.height;
                else if (how === "width") r.width = lead.width;
                else if (how === "height") r.height = lead.height;
                place(form, c, r);
            });
        });
    }

    // the Properties window's rows for what's selected
    readonly property var propertyRows: {
        revision;
        var form = currentForm();
        if (!form || viewKind !== "form")
            return [];
        var rows = [], i, p, fieldChoices = [{ value: "", label: "(none)" }], tableChoices = [];
        var table = tableNamed(form.props.table || "");
        for (i = 0; table && i < table.fields.length; ++i)
            fieldChoices.push({ value: table.fields[i].name, label: table.fields[i].name });
        for (i = 0; i < project.tables.length; ++i)
            tableChoices.push({ value: project.tables[i].name, label: project.tables[i].name });
        function row(p, value, isForm) {
            var r = { name: p.name, label: p.label || p.name, type: p.type, value: value, hint: hintFor(p, isForm) };
            if (p.type === "enum")
                r.values = p.values;
            if (p.type === "enum" && p.examples) {
                // a format: each one with now in it
                r.type = "choice";
                r.values = p.values.map(function (v) {
                    return { value: v, label: v === "Custom" ? "Custom (the pattern under it)"
                                                             : v + "    " + AppDates.example(v, p.examples === "time") };
                });
            }
            if (p.type === "timezone") {
                r.type = "choice";
                r.values = [{ value: "", label: "(this computer's)" }].concat(
                    AppDates.timeZones().map(function (z) { return { value: z, label: z.replace(/_/g, " ") }; }));
            }
            if (p.type === "color" || p.type === "font")
                r.placeholder = "(the desktop's)";
            if (p.type === "icon")
                r.placeholder = "(none)";
            if (p.type === "element") {
                r.type = "choice";
                r.values = [{ value: "", label: "(none)" }].concat(form.controls.filter(function (o) {
                    return (!p.of || p.of.split("|").indexOf(o.type) >= 0) && (p.name !== "tabControl" || (o !== c && !isOn(form, o, c)));
                })
                                                                       .map(function (o) { return { value: o.name, label: o.name }; }));
            }
            if (p.type === "field") {
                r.type = "choice";
                r.values = fieldChoices;
            } else if (p.type === "table") {
                r.type = "choice";
                r.values = [{ value: "", label: isForm || (c && c.type === "TreeView") ? "(none)" : "(the form's)" }].concat(tableChoices);
            }
            return r;
        }
        var c = selection.length ? controlOf(form, selection[selection.length - 1]) : null;
        if (!c) {
            rows.push({ name: "(name)", label: "(Name)", type: "string", value: form.name,
                        hint: "The form's name: App.openForm(\"" + form.name + "\")." });
            for (i = 0; i < registry.form.props.length; ++i) {
                p = registry.form.props[i];
                rows.push(row(p, form.props[p.name] !== undefined ? form.props[p.name] : p["default"], true));
            }
            rows.push({ name: "width", label: "Width", type: "int", value: form.width, hint: "The form's width inside its frame, in pixels." });
            rows.push({ name: "height", label: "Height", type: "int", value: form.height, hint: "The form's height inside its frame, in pixels." });
            return rows;
        }
        rows.push({ name: "(name)", label: "(Name)", type: "string", value: c.name,
                    hint: "What code calls this " + c.type + ": " + c.name + ".visible = false" });
        var props = propsOf(c.type);
        for (i = 0; i < props.length; ++i) {
            p = props[i];
            if (isDocked(c) && (p.name === "anchorAcross" || p.name === "anchorDown"))
                continue;
            // (a page to be on, when there's a TabControl)
            if (p.name === "tabControl" && (isDocked(c) || !form.controls.some(function (o) { return o.type === "TabControl" && o !== c; })))
                continue;
            if (p.name === "tabPage" && !homeOf(form, c))
                continue;
            var r = row(p, c.props && c.props[p.name] !== undefined ? c.props[p.name] : p["default"], false);
            if (p.name === "value" && c.type === "Slider")
                r.hint = "Where it starts, from Min to Max (with a DataField: the field's number instead).";
            if (c.type === "ProgressBar")
                r.hint = ({ min: "The value it's empty at.", max: "The value it's full at: 100, or how many there are to do.",
                            value: "How far along it starts, from Min to Max (with a DataField: the field's number instead).",
                            foreColor: "The bar's color. Blank: the desktop's, which follows the skin." })[p.name] || r.hint;
            if (p.name === "tabPage" || (p.name === "currentPage" && c.type === "TabControl")) {
                // (a page's number, by its title)
                r.type = "choice";
                r.values = (((p.name === "tabPage" ? homeOf(form, c) : c).props || {}).pages || []).map(function (t, n) { return { value: n, label: t }; });
            }
            if (c.type === "NumberBox")
                r.hint = ({ value: "What it starts with (with a DataField: the field's number instead).", min: "The least it can be.",
                            max: "The most it can be: raise it for an amount or a year." })[p.name] || r.hint;
            if (c.type === "TreeView")
                r.hint = ({ items: "What's in it, one on each line; two spaces in for what's inside the line above. Or give it a DataTable, or code: treeView1.nodes = [{ text: \"Queen\", children: [...] }]",
                            table: "Fill it from this table's records, inside a node for each value of GroupBy's fields.",
                            orderBy: "The field its records are in order of (Track, say). Blank: the LabelField." })[p.name] || r.hint;
            if (p.name === "enabled" && c.type === "Timer")
                r.hint = "Whether it's running. Code starts and stops it: timer1.enabled = true, or timer1.start().";
            if (p.name === "field" && c.type === "Label")
                r.hint = "A Label with a DataField shows the field's value, not its Caption. For a caption beside a box, "
                       + "leave this blank and set the box's DataField.";
            rows.push(r);
        }
        rows.push({ name: "x", label: "Left", type: "int", value: c.x, hint: "How far from the form's left edge, in pixels." });
        rows.push({ name: "y", label: "Top", type: "int", value: c.y, hint: "How far from the form's top edge, in pixels." });
        rows.push({ name: "width", label: "Width", type: "int", value: c.width, hint: "Its width in pixels." });
        rows.push({ name: "height", label: "Height", type: "int", value: c.height, hint: "Its height in pixels." });
        return rows;
    }
    function hintFor(p, isForm) {
        var hints = {
            visible: "Whether it's shown. Code can change it: name.visible = true",
            enabled: "Whether it can be used (it's drawn gray when it can't).",
            toolTip: "What to say when the pointer rests on it.",
            foreColor: "The color of its text. Blank: the desktop's.",
            backColor: isForm ? "The form's color. Blank: the desktop's." : "The color behind it. Blank: the desktop's.",
            plotColor: "The color behind the bars, lines and candles (BackColor is around them). Blank: the desktop's.",
            icon: "One of Wayland 95's icons, left of its Caption (or alone, with no Caption): the … button opens the Icon chooser.",
            fontFamily: "The font of its text. Blank: the desktop's.",
            fontSize: "The size of its text in pixels. 0: the desktop's.",
            fontBold: "Bold text.", fontItalic: "Italic text.", fontUnderline: "Underlined text.",
            field: "The field of the form's DataTable this shows and edits. What validation refuses is marked on it.",
            title: "The text in the form's title bar.",
            picture: "A picture file" + (isForm ? ", tiled behind the form's elements." : ".") + " It is put inside the program when it's made.",
            table: isForm ? "The table whose records this form shows, one at a time (form.record), in the elements with a DataField."
                          : "The table whose records it lists. Blank: the form's DataTable.",
            anchorAcross: "When the form gets wider: stay (Left), move with the right edge (Right), get wider (Stretch), stay in the middle (Center), or share the room with what's beside it (Proportional).",
            anchorDown: "When the form gets taller: stay (Top), move with the bottom edge (Bottom), get taller (Stretch), stay in the middle (Center), or share the room with what's above and below (Proportional).",
            tabControl: "The TabControl it's on a page of. Dragging it onto a page sets it, and dragging it off clears it.",
            tabPage: "The page it's on.",
            step: "How far an arrow moves it (Page Up and Page Down: ten times that).",
            decimals: "How many figures after the point: 2 for money.",
            thousands: "Commas in big numbers: 12,500.",
            suffix: "A word after the number: kbps, ms, %.",
            groupBy: "The fields to group by, outermost first, one on each line: Artist, then Album.",
            labelField: "The field a record is shown by. Blank: the table's first.",
            levelIcons: "An icon for each level, outermost first, one on each line: people, book, music (the names the Icon chooser has).",
            openLevels: "How many levels are open to start with. 0: none.",
            panels: "Its panels, one on each line, with what each says as the form opens. A width after a colon (0 songs:120); the others share what's left. Code: statusBar1.setText(1, \"12 songs\").",
            showGrip: "The corner to drag to size the window (when the form is Resizable).",
            pages: "The pages, one on each line, as their tabs say. Click a tab on the form to work on its page.",
            currentPage: "The page it opens with.",
            minWidth: "The narrowest the window can be made. 0: 120.",
            minHeight: "The shortest the window can be made. 0: 60.",
            resizable: "Whether the window's size can be changed.",
            showErrors: "Show a message box listing what validation refused when Save fails (the elements are marked either way).",
            text: "The text it shows.",
            columns: "The fields to show, in order, one on each line. Blank: all of them. A width in pixels after a colon (Title:180); the others share what's left.",
            search: "Only records with this text in one of their text fields.",
            orderBy: "The field to sort by. Blank: the order they were added.",
            followForm: "Choosing a row shows that record in the form, when this lists the form's own DataTable.",
            items: "The items to list. Ignored when a DataField supplies them (a Choice or Lookup field).",
            currentIndex: "The item chosen to start with (0 is the first, -1 none).",
            isDefault: "The button Enter presses.",
            group: "Option buttons with the same Group clear each other.",
            optionValue: "What the DataField gets when this option is chosen. Blank: the Caption.",
            multiLine: "Several lines, with a scroll bar.",
            readOnly: "It can be read and copied but not changed.",
            password: "Show dots instead of what's typed.",
            maxLength: "The most characters that can be typed. 0: no limit.",
            source: "The sound or video: a file (MP3, WAV, FLAC, OGG, M4A; MP4, WebM, MKV, AVI, MOV...), or a web address.",
            embed: "Put the file inside the program when it's made (a big video makes a big program). False: the program plays it from where it is.",
            autoPlay: "Start playing when the form opens.",
            loop: "Start again at the end, for ever.",
            volume: "How loud, from 0 to 100.",
            muted: "No sound (the speaker button changes it).",
            equalizer: "Ten bands, 31 Hz to 16 kHz, -12 to +12 dB each (an Equalizer element shows them, or code: player1.eqGains). Played through the equalizer, the sound is about a tenth of a second behind the picture.",
            eqPreset: "The equalizer's bands to start with: Flat, Rock, Pop, Jazz... (code: player1.applyEqPreset(\"Rock\")).",
            eqPreamp: "The equalizer's preamp, in dB (-12 to +12): turn it down if raised bands make it too loud.",
            showPresets: "The preset list and the Flat button across its top.",
            showPreamp: "The preamp's slider, left of the bands.",
            mediaKeys: "The keyboard's play, pause, next and previous keys, and the sound menu by the clock, control it, and show what it's playing (its title, artist and cover). Next and previous are its nextTrack and previousTrack events.",
            showControls: "Win95's ▶ ❚❚ ■, a position bar, the time and a speaker under it. False: only the picture (or nothing, for a sound).",
            fillMode: "How a video fits: Fit (all of it, bars at the sides), Stretch (to the shape), Crop (filled, the edges cut off).",
            player: "The MediaPlayer on this form whose sound it shows.",
            style: "Spectrum: a bar for each band of notes, low to high. Oscilloscope: the wave itself. Meter: how loud, across.",
            bars: "How many bars Spectrum has (1 to 64).",
            showPeaks: "A line over each bar where it last reached, falling slowly.",
            peakColor: "The peaks' color. Blank: grey.",
            min: "The value at the left (or the bottom).",
            max: "The value at the right (or the top).",
            smallChange: "How far an arrow key moves it, and the steps it stops at.",
            largeChange: "How far Page Up and Page Down move it.",
            busy: "How far along isn't known: blocks sweep across until code sets progress1.busy = false.",
            showPercent: "Write the percentage at its right.",
            tickCount: "How many tick marks under it (or beside it), from end to end. 0: none.",
            orientation: "Across (Horizontal) or up and down (Vertical).",
            interval: "How often its timer event runs, in milliseconds: 1000 is once a second. The program doesn't show a Timer; Enabled False stops it.",
            menus: "The menus and their items, in the Menu Editor (…): each item's Caption, Shortcut and Action (open a form, save...).",
            buttons: "The buttons, in the Menu Editor (…): each one's Caption, icon (or symbol, or picture), ToolTip and Action (open a form, save...).",
            showCaptions: "Show each button's Caption beside its icon (a button with no icon, symbol or picture always shows it).",
            mode: "A date (with a calendar), a date and a time, or a time (with ▲▼).",
            value: "What it starts with: 2030-01-01, 14:30, or from now: today, today+7, now+2h. Blank: nothing (or its DataField's).",
            dateFormat: "How the date shows: the computer's Short or Long way, a pattern, or Custom.",
            timeFormat: "How the time shows: the computer's Short or Long way, 12-hour (AP) or 24-hour, or Custom.",
            customDateFormat: "With DateFormat Custom: d dd ddd dddd (day), M MM MMM MMMM (month), yy yyyy (year): dddd d MMMM yyyy",
            customTimeFormat: "With TimeFormat Custom: h hh (12-hour with AP) or H HH (24-hour), mm, ss, AP: h:mm AP",
            earliestDate: "The first day that can be picked: 2024-01-01, today, today-30. Blank: no limit (or its DataField's Earliest).",
            latestDate: "The last day that can be picked: 2030-12-31, today, today+90. Blank: no limit (or its DataField's Latest).",
            earliestTime: "The earliest time of day that can be picked: 09:00. Blank: no limit.",
            latestTime: "The latest time of day that can be picked: 17:30. Blank: no limit.",
            minuteStep: "How far ▲▼ and Ctrl+Up/Down move a time, in minutes: 15 is :00, :15, :30, :45.",
            timeZone: "Show and pick the time in another zone (the value stays this computer's time). Blank: this computer's.",
            firstDayOfWeek: "The day each week of the calendar starts on.",
            allowBlank: "Whether it can be left empty (Delete what's typed, or None under the calendar).",
            graph: "What it draws (… or F4: the Graph Editor): its type, how it looks, and the data it shows (a table's records, grouped and summed up, or what code gives it).",
            model: "Which Claude answers: Opus 5.5 (the most capable), Sonnet 5.5, Haiku 5.5 (the fastest and cheapest), Fable 5.2.",
            instructions: "What Claude should know and do, added to what it's told about the app: \"You help the shop's staff with orders. Answer in French.\"",
            greeting: "What the chat says first (it isn't sent to Claude). Blank: nothing.",
            effort: "How hard Claude thinks before it answers: Low is quicker and cheaper, Max the most thorough. Default: the model's own (Medium for Opus 5.5).",
            maxTokens: "The longest an answer can be, in tokens (about ¾ of a word each).",
            maxSteps: "The most tool calls Claude can make for one message before it stops and asks to go on.",
            dataAccess: "What Claude can do with the app's tables: nothing, read records, or also add, change and delete them (through the tables' validation).",
            formAccess: "Claude can read and fill in the app's open forms, click their buttons, save, move between records and open forms.",
            apiAccess: "Claude can make requests of the project's APIs (Project > APIs).",
            confirmChanges: "Ask the person before each change Claude makes: a record added, changed or deleted, a form saved, an API called with anything but GET.",
            showToolCalls: "Show a line in the chat for each tool Claude uses (⚙ Looked in Customers).",
        };
        return hints[p.name] || "";
    }
    function setProperty(name, value) {
        var form = currentForm();
        if (!form)
            return;
        var list = selected();
        if (list.length === 0) {
            if (name === "(name)")
                renameForm(form, String(value).trim());
            else if (name === "width" || name === "height")
                setFormSize(name === "width" ? value : form.width, name === "height" ? value : form.height);
            else
                change(function () { form.props[name] = value; });
            return;
        }
        var lead = list[list.length - 1];
        if (name === "(name)") {
            renameControl(form, lead, String(value).trim());
        } else if (name === "x" || name === "y" || name === "width" || name === "height") {
            var r = { x: lead.x, y: lead.y, width: lead.width, height: lead.height };
            r[name] = value;
            change(function () {
                place(form, lead, r);
                rehome(form, [lead]);
            });
        } else if (name === "pages" && lead.type === "TabControl") {
            setPages(form, lead, value);
        } else {
            // every selected element that has this property
            change(function () {
                list.forEach(function (c) {
                    if (propsOf(c.type).some(function (p) { return p.name === name; })) {
                        if (!c.props)
                            c.props = {};
                        c.props[name] = value;
                        if (name === "tabControl") {
                            var t = homeOf(form, c);
                            setHome(c, t, t ? shownPage(form, t) : 0);
                        }
                    }
                });
            });
            if (name === "currentPage" && lead.type === "TabControl")
                showPage(lead, value);
            else if (name === "tabPage" && homeOf(form, lead))
                showPage(homeOf(form, lead), value);
        }
    }
    // a TabControl's pages: what's on one stays with it when they're put in
    // another order; what was on one that's gone is on the last
    function setPages(form, tabs, pages) {
        var was = (tabs.props && tabs.props.pages) || [];
        var alike = function (list) { return list.some(function (t, i) { return list.indexOf(t) !== i; }); };
        var to = was.map(function (title, i) {
            var at = alike(was) || alike(pages) ? -1 : pages.indexOf(title);
            return at >= 0 ? at : Math.max(0, Math.min(i, pages.length - 1));
        });
        change(function () {
            if (!tabs.props)
                tabs.props = {};
            tabs.props.pages = pages;
            if (tabs.props.currentPage >= pages.length)
                tabs.props.currentPage = Math.max(0, pages.length - 1);
            form.controls.forEach(function (c) {
                if (homeOf(form, c) === tabs) {
                    var n = c.props.tabPage || 0;
                    setHome(c, tabs, to[n] === undefined ? 0 : to[n]);
                }
            });
        });
    }
    function renameControl(form, control, name) {
        if (name === control.name)
            return;
        var problem = StudioTools.elementNameProblem(name);
        if (problem === "" && controlOf(form, name))
            problem = "Another element on this form is named " + name + ".";
        if (problem !== "") {
            msgBox.show("Properties", problem, "warning", ["OK"], null);
            return;
        }
        var old = control.name;
        change(function () {
            control.name = name;
            // (a Visualizer's Player...: what names it follows it)
            form.controls.forEach(function (o) {
                propsOf(o.type).forEach(function (p) {
                    if (p.type === "element" && o.props && o.props[p.name] === old)
                        o.props[p.name] = name;
                });
            });
        });
        selection = selection.map(function (n) { return n === old ? name : n; });
        if (codeObject === old)
            codeObject = name;
        moveBreaks(form.name + "/" + old + ".", form.name + "/" + name + ".");
    }
    function renameForm(form, name) {
        if (name === form.name)
            return;
        var problem = StudioTools.formNameProblem(name);
        if (problem === "" && formNamed(name))
            problem = "Another form is named " + name + ".";
        if (problem !== "") {
            msgBox.show("Properties", problem, "warning", ["OK"], null);
            return;
        }
        var old = form.name;
        moveBreaks(old + "/", name + "/");
        change(function () {
            form.name = name;
            if (project.app.startForm === old)
                project.app.startForm = name;
            // the menu items and tool buttons that open it
            project.forms.forEach(function (f) {
                f.controls.forEach(function (c) {
                    var lists = [];
                    if (c.props && c.props.menus)
                        c.props.menus.forEach(function (m) { lists.push([m]); lists.push(m.items || []); });
                    if (c.props && c.props.buttons)
                        lists.push(c.props.buttons);
                    lists.forEach(function (items) {
                        items.forEach(function (it) {
                            if (it.action === "openForm" && it.form === old)
                                it.form = name;
                        });
                    });
                });
            });
        });
        viewName = name;
    }

    // ----------------------------------------------------------------- tables

    function addTable() {
        flush();
        var name = uniqueName("Table", project.tables.map(function (t) { return t.name; }));
        change(function () {
            project.tables.push({ name: name, label: "", fields: [{ name: "Name", type: "text", required: true }] });
        });
        openTable(name);
    }
    function addField() {
        var table = currentTable();
        if (!table)
            return -1;
        var name = uniqueName("Field", table.fields.map(function (f) { return f.name; }));
        change(function () { table.fields.push({ name: name, type: "text" }); });
        return table.fields.length - 1;
    }
    function removeField(index) {
        var table = currentTable();
        if (!table || index < 0 || index >= table.fields.length)
            return;
        change(function () { table.fields.splice(index, 1); });
    }
    function moveField(index, by) {
        var table = currentTable(), to = index + by;
        if (!table || to < 0 || to >= table.fields.length)
            return index;
        change(function () {
            var f = table.fields.splice(index, 1)[0];
            table.fields.splice(to, 0, f);
        });
        return to;
    }
    function setFieldProp(index, name, value) {
        var table = currentTable();
        if (!table || !table.fields[index])
            return;
        var field = table.fields[index];
        if (name === "name") {
            value = String(value).trim();
            if (value === field.name)
                return;
            var problem = db.nameProblem(value);
            if (problem === "" && table.fields.some(function (f) { return f.name.toLowerCase() === value.toLowerCase(); }))
                problem = table.name + " already has a field named " + value + ".";
            if (problem !== "") {
                msgBox.show("Data Designer", problem, "warning", ["OK"], null);
                return;
            }
            var old = field.name;
            change(function () {
                // (a field of an imported table keeps its column: only code's name changes)
                if (table.imported && !field.column)
                    field.column = old;
                field.name = value;
                // the table's rules about another field follow it
                table.fields.forEach(function (f) {
                    if (f.validatorArg === old && db.validators(f.type).some(function (v) { return v.id === f.validator && v.arg === "field"; }))
                        f.validatorArg = value;
                });
                // the forms that show this field follow it
                project.forms.forEach(function (form) {
                    form.controls.forEach(function (c) {
                        var source = (c.props && c.props.table) || form.props.table || "";
                        if (form.props.table === table.name && c.props && c.props.field === old)
                            c.props.field = value;
                        if (c.type === "TreeView" && source === table.name) {
                            ["labelField", "orderBy"].forEach(function (k) { if (c.props[k] === old) c.props[k] = value; });
                            if (c.props.groupBy)
                                c.props.groupBy = c.props.groupBy.map(function (n) { return n === old ? value : n; });
                        }
                        if (source === table.name && c.props && c.props.columns)
                            c.props.columns = c.props.columns.map(function (n) {
                                var m = /^\s*([^:]+?)\s*(:.*)?$/.exec(String(n));
                                return m && m[1] === old ? value + (m[2] || "") : n;
                            });
                    });
                });
            });
            return;
        }
        // a date's or time's Default Value, from its list: "" (none), "now"
        // or "today", "auto:created" / "auto:modified" (the database sets
        // it), "other" (typed in the Default row under it)
        if (name === "defaultKind") {
            var t = field.type;
            change(function () {
                delete field.auto;
                if (value === "auto:created" || value === "auto:modified") {
                    field.auto = value.substring(5);
                    delete field["default"];
                } else if (value === "other") {
                    // something to start from, to change
                    field["default"] = t === "date" ? "today+7" : t === "time" ? "09:00" : "now+1d";
                } else if (value === "") {
                    delete field["default"];
                } else {
                    field["default"] = value;
                }
            });
            return;
        }
        // the rule's own message, as it's in grey, is no message of the field's
        if (name === "message" && String(value).trim() === db.ruleMessage(table, field))
            value = "";
        change(function () {
            if (value === "" || value === null || ((name === "choices" || name === "validatorArg") && Array.isArray(value) && value.length === 0)
                || ((name === "required" || name === "unique" || name === "readOnly") && value === false))
                delete field[name];
            else
                field[name] = value;
            if (name === "validator") {
                // a new rule starts without the old one's value
                delete field.validatorArg;
                if (value !== "expression")
                    delete field.rule;
            }
            if (name === "type") {
                // what the new type has no use for
                if (value !== "choice")
                    delete field.choices;
                if (value !== "lookup")
                    delete field.lookupTable;
                delete field["default"];
                delete field.min;
                delete field.max;
                if (value !== "date" && value !== "time" && value !== "datetime")
                    delete field.auto;
                // a Validation Rule the new type doesn't have
                if (field.validator && !db.validators(value).some(function (v) { return v.id === field.validator; })) {
                    delete field.validator;
                    delete field.validatorArg;
                }
            }
        });
    }
    function setTableProp(name, value) {
        var table = currentTable();
        if (!table)
            return;
        if (name !== "name") {
            change(function () { table[name] = value; });
            return;
        }
        value = String(value).trim();
        if (value === table.name)
            return;
        var problem = db.nameProblem(value);
        if (problem === "" && project.tables.some(function (t) { return t.name.toLowerCase() === value.toLowerCase(); }))
            problem = "The project already has a table named " + value + ".";
        if (problem !== "") {
            msgBox.show("Data Designer", problem, "warning", ["OK"], null);
            return;
        }
        var old = table.name;
        change(function () {
            // (an imported table keeps its name in the database: only code's changes)
            if (table.imported && !table.dbName)
                table.dbName = table.name;
            table.name = value;
            project.tables.forEach(function (t) {
                t.fields.forEach(function (f) {
                    if (f.lookupTable === old)
                        f.lookupTable = value;
                });
            });
            project.forms.forEach(function (form) {
                if (form.props.table === old)
                    form.props.table = value;
                form.controls.forEach(function (c) {
                    if (c.props && c.props.table === old)
                        c.props.table = value;
                });
            });
        });
        viewName = value;
    }
    // ------------------------------------------------ the app's help
    // pages of Markdown beside the project (money.help/), written in the
    // Markdown Editor (or by the Assistant), shown by the app with F1
    property var helpList: []
    function refreshHelp() {
        var now = projectPath !== "" ? StudioTools.helpPages(projectPath) : [];
        if (JSON.stringify(now) !== JSON.stringify(helpList))
            helpList = now;
    }
    onProjectPathChanged: {
        refreshHelp();
        openFolders = {};
        selectedFile = "";
        refreshFiles();
    }
    // (the Markdown Editor and the Assistant write them: looked at again now and then)
    Timer {
        interval: 2000
        repeat: true
        running: studio.active && studio.projectPath !== ""
        onTriggered: {
            studio.refreshHelp();
            studio.refreshFiles();
        }
    }
    function helpTitle() { return (project.app.title || project.app.name || "App") + " Help"; }
    function openHelpPage(file, reader) {
        var problem = StudioTools.openMarkdown(StudioTools.helpFolder(projectPath) + "/" + file, !!reader, reader ? helpTitle() : "");
        if (problem !== "")
            msgBox.show("Help", problem, "warning", ["OK"], null);
    }
    function addHelpPage() {
        ensureSaved(function () {
            var have = StudioTools.helpPages(projectPath);
            var title = project.app.title || project.app.name || "the app";
            if (!have.length) {
                // the first: index.md, what F1 shows
                StudioTools.writeHelpPage(projectPath, "index.md", "# " + helpTitle() + "\n\nWhat " + title
                                          + " is for, and how to use it.\n\n## Contents\n\n");
                refreshHelp();
                openHelpPage("index.md", false);
                return;
            }
            dialogs.askText("Add Help Page", "The page's title:", "", function (pageTitle) {
                var file = StudioTools.helpFileName(pageTitle);
                if (file === "")
                    return;
                if (have.some(function (h) { return h.file === file; })) {
                    openHelpPage(file, false);
                    return;
                }
                StudioTools.writeHelpPage(projectPath, file, "# " + pageTitle + "\n\n");
                // (a link to it on the first page, under Contents)
                var index = StudioTools.readHelpPage(projectPath, "index.md");
                if (index !== "" && index.indexOf("(" + file + ")") < 0)
                    StudioTools.writeHelpPage(projectPath, "index.md", index.replace(/\s*$/, "\n") + "- [" + pageTitle + "](" + file + ")\n");
                refreshHelp();
                openHelpPage(file, false);
            });
        });
    }
    function removeHelpPage(file) {
        msgBox.show("Wayland Studio", "Remove the help page " + file + "? Its file is deleted.", "question", ["Yes", "No"], function (i) {
            if (i !== 0)
                return;
            StudioTools.removeHelpPage(studio.projectPath, file);
            studio.refreshHelp();
        });
    }

    // ------------------------------------------------ the project's files
    // what's in the project's folder (plans, specs, notes, sample data), in
    // the Project window's Files list. Markdown files open in the Markdown
    // Editor, which reads them again when the Assistant writes them
    // (project_files); other files in their own program.
    property var openFolders: ({})  // folders shown open (relative path -> true)
    property var fileList: []       // the list's rows: [{ name, file, folder, depth }]
    property string selectedFile: ""
    function refreshFiles() {
        var out = [];
        if (projectPath !== "") {
            var walk = function (dir, depth) {
                StudioTools.projectFiles(projectPath, dir).forEach(function (f) {
                    out.push({ name: f.name, file: f.file, folder: f.folder, depth: depth });
                    if (f.folder && openFolders[f.file] && depth < 8)
                        walk(f.file, depth + 1);
                });
            };
            walk("", 0);
        }
        if (JSON.stringify(out) !== JSON.stringify(fileList))
            fileList = out;
    }
    function toggleFolder(file) {
        var o = Object.assign({}, openFolders);
        if (o[file])
            delete o[file];
        else
            o[file] = true;
        openFolders = o;
        refreshFiles();
    }
    function showFolder(file) {
        if (file === "" || openFolders[file])
            return;
        var o = Object.assign({}, openFolders);
        // (and the folders it's in)
        var parts = file.split("/");
        for (var i = 1; i <= parts.length; ++i)
            o[parts.slice(0, i).join("/")] = true;
        openFolders = o;
    }
    function isMarkdown(file) { return /\.(md|markdown)$/i.test(file); }
    // the project needs a folder first (a new one: saved)
    function withFolder(then) {
        if (projectPath !== "")
            then();
        else
            saveAs(then);
    }
    // a Markdown file in the Markdown Editor (read: its Reading View), anything else in its own program
    function openProjectFile(file, read) {
        var path = StudioTools.projectFilePath(projectPath, file);
        if (path === "" || !Win95Fs.exists(path))
            return;
        selectedFile = file;
        if (isMarkdown(file)) {
            var problem = read ? StudioTools.readMarkdown(path) : StudioTools.openMarkdown(path, false, "");
            if (problem !== "")
                msgBox.show("Wayland Studio", problem, "warning", ["OK"], null);
        } else {
            Qt.openUrlExternally(Win95Fs.toUrl(path));
        }
    }
    // File > New Plan, New Spec, New Markdown File: in `dir` ("" the project's folder),
    // named after its title, opened in the Markdown Editor
    function newProjectFile(kind, dir) {
        withFolder(function () {
            var what = kind === "plan" ? "Plan" : kind === "spec" ? "Spec" : "Markdown File";
            var app = project.app.title || project.app.name || "";
            var guess = kind === "plan" ? (app + " Plan").trim() : kind === "spec" ? (app + " Spec").trim() : "";
            dialogs.askText("New " + what, "Its title (the file is named after it):", guess, function (title) {
                if (title.trim() === "")
                    return;
                var made = StudioTools.newMarkdownFile(studio.projectPath, dir || "", title, kind);
                if (!made.ok) {
                    msgBox.show("New " + what, made.error, "warning", ["OK"], null);
                    return;
                }
                studio.showFolder(dir || "");
                studio.refreshFiles();
                studio.openProjectFile(made.file, false);
                // (the Assistant open: ready to write it)
                if (studio.showAssistant && kind !== "")
                    assistant.prompt("Write the " + kind + " in " + made.file + ": ");
            });
        });
    }
    function newProjectFolder(dir) {
        withFolder(function () {
            dialogs.askText("New Folder", "The folder's name:", "", function (name) {
                if (name.trim() === "")
                    return;
                var file = (dir ? dir + "/" : "") + name.trim();
                var problem = StudioTools.newProjectFolder(studio.projectPath, file);
                if (problem !== "") {
                    msgBox.show("New Folder", problem, "warning", ["OK"], null);
                    return;
                }
                studio.showFolder(dir || "");
                studio.selectedFile = file;
                studio.refreshFiles();
            });
        });
    }
    function renameProjectFile(file) {
        var name = file.split("/").pop();
        dialogs.askText("Rename", "The new name for " + name + ":", name, function (newName) {
            if (newName.trim() === "" || newName.trim() === name)
                return;
            var done = StudioTools.renameProjectFile(studio.projectPath, file, newName);
            if (!done.ok) {
                msgBox.show("Rename", done.error, "warning", ["OK"], null);
                return;
            }
            if (studio.openFolders[file]) {
                var o = Object.assign({}, studio.openFolders);
                delete o[file];
                o[done.file] = true;
                studio.openFolders = o;
            }
            studio.selectedFile = done.file;
            studio.refreshFiles();
        });
    }
    function removeProjectFile(file, folder) {
        msgBox.show("Wayland Studio", "Move " + file + (folder ? " and everything in it" : "") + " to the Trash?",
                    "question", ["Yes", "No"], function (i) {
            if (i !== 0)
                return;
            var problem = StudioTools.removeProjectFile(studio.projectPath, file);
            if (problem !== "")
                msgBox.show("Wayland Studio", problem, "warning", ["OK"], null);
            if (studio.selectedFile === file)
                studio.selectedFile = "";
            studio.refreshFiles();
        });
    }
    // the Assistant opened, asked about a file
    function askAssistantAbout(file) {
        if (!showAssistant)
            toggleAssistant();
        assistant.prompt("About " + file + ": ");
    }
    // the Files heading's menu, and a folder's (dir: what it makes things in)
    function newFileItems(dir) {
        return [
            { text: "New &Plan...", action: function () { studio.newProjectFile("plan", dir); } },
            { text: "New &Spec...", action: function () { studio.newProjectFile("spec", dir); } },
            { text: "New &Markdown File...", action: function () { studio.newProjectFile("", dir); } },
            { text: "New &Folder...", action: function () { studio.newProjectFolder(dir); } },
        ];
    }
    function filesMenu() {
        return newFileItems("").concat([
            { separator: true },
            { text: "Open the Project's Fol&der", enabled: projectPath !== "", action: function () {
                Qt.openUrlExternally(Win95Fs.toUrl(studio.projectDir));
            } },
            { text: "Re&fresh", enabled: projectPath !== "", action: studio.refreshFiles },
        ]);
    }
    function projectFileMenu(f) {
        var file = f.file;
        var rest = [
            { separator: true },
            { text: "&Rename...", action: function () { studio.renameProjectFile(file); } },
            { text: "De&lete", action: function () { studio.removeProjectFile(file, f.folder); } },
        ];
        if (f.folder)
            return [{ text: openFolders[file] ? "&Close" : "&Open", action: function () { studio.toggleFolder(file); } },
                    { separator: true }].concat(newFileItems(file), [
                    { text: "Open in the File &Manager", action: function () {
                        Qt.openUrlExternally(Win95Fs.toUrl(StudioTools.projectFilePath(studio.projectPath, file)));
                    } }], rest);
        if (isMarkdown(file))
            return [
                { text: "&Edit", action: function () { studio.openProjectFile(file, false); } },
                { text: "&View", action: function () { studio.openProjectFile(file, true); } },
                { text: "Ask the &Assistant About It", action: function () { studio.askAssistantAbout(file); } },
            ].concat(rest);
        return [
            { text: "&Open", action: function () { studio.openProjectFile(file, false); } },
            { text: "Ask the &Assistant About It", action: function () { studio.askAssistantAbout(file); } },
        ].concat(rest);
    }

    function removeCurrent() {
        var kind = viewKind, name = viewName;
        if (kind === "")
            return;
        msgBox.show("Wayland Studio", "Remove the " + kind + " " + name + " from the project?"
                    + (kind === "table" ? "\n\n(The table in the database, and what's in it, stays.)" : ""),
                    "question", ["Yes", "No"], function (i) {
            if (i !== 0)
                return;
            studio.closeData();
            studio.change(function () {
                if (kind === "form") {
                    project.forms = project.forms.filter(function (f) { return f.name !== name; });
                    if (project.app.startForm === name)
                        project.app.startForm = project.forms.length ? project.forms[0].name : "";
                } else {
                    project.tables = project.tables.filter(function (t) { return t.name !== name; });
                }
            });
            studio.fixView();
        });
    }

    // ------------------------------------------------------------ run and make

    function say(line) {
        var lines = outputLines;
        lines.push(line);
        if (lines.length > 500)
            lines.splice(0, lines.length - 500);
        outputLines = lines;
        showOutput = true;
        output.follow();
    }
    // the ${secret:...} the project uses, from the keyring: what the Studio's own Tests sign in with
    function loadSecrets() {
        AppSecrets.setApp(project.app.name || "");
        AppSecrets.check(AppSecrets.usedIn(project));
    }
    // the project through the compiler; what's wrong goes to Output
    function checkProject(quiet) {
        var r = StudioTools.check(projectPath);
        if (!r.ok) {
            say("Problems in " + Win95Fs.fileName(projectPath) + ":");
            r.problems.forEach(function (p) { say("    " + p); });
            msgBox.show("Wayland Studio", r.problems.length === 1 ? r.problems[0]
                        : r.problems.length + " problems have to be fixed first. They're listed in Output.",
                        "warning", ["OK"], null);
        } else if (!quiet) {
            var notes = AppSecrets.warningsFor(project);
            say(notes.length ? "No problems that stop it, but:" : "No problems found.");
            notes.forEach(function (n) { say("    " + n + " Project > Secrets... keeps it in the keyring instead."); });
        }
        return r.ok;
    }
    // --- breakpoints ---------------------------------------------------------
    // The lines Run > Start pauses at, by where they are: { "Main/button1.clicked": [2, 5],
    // "Main/(General)": [...], "Main/form.load": [...], "_shared/": [...] }. The Studio's
    // own, not the project's: they're gone when it closes.
    property var breakpoints: ({})
    property bool pauseOnErrors: false
    readonly property bool hasBreakpoints: Object.keys(breakpoints).length > 0
    function breakKey(form, object, eventName) {
        return object === sharedCode ? "_shared/"
            : form + "/" + (object === "" ? (eventName === "general" ? "(General)" : "form." + eventName) : object + "." + eventName);
    }
    function breakPlaces() {
        var out = [];
        for (var key in breakpoints) {
            var cut = key.indexOf("/");
            breakpoints[key].forEach(function (line) { out.push({ form: key.substring(0, cut), what: key.substring(cut + 1), line: line }); });
        }
        return out;
    }
    function setBreaks(key, lines) {
        var b = Object.assign({}, breakpoints);
        if (lines.length)
            b[key] = lines.slice().sort(function (x, y) { return x - y; });
        else
            delete b[key];
        breakpoints = b;
        AppDebugger.setBreakpoints(breakPlaces());
    }
    // an element's or a form's new name: its breakpoints go with it
    function moveBreaks(from, to) {
        var b = {};
        for (var key in breakpoints)
            b[key.indexOf(from) === 0 ? to + key.substring(from.length) : key] = breakpoints[key];
        breakpoints = b;
    }
    // where the app's paused ({ form, what, line }), in the code window
    readonly property var pausedAt: AppDebugger.paused && debugPane.frame >= 0 ? AppDebugger.frames[debugPane.frame] || null : null
    function showPlace(p) {
        if (!p)
            return;
        if (p.form === "_shared") {
            openSharedCode();
        } else {
            if (!formNamed(p.form))
                return;
            if (viewKind !== "form" || viewName !== p.form)
                openForm(p.form, "code");
            var cut = p.what.lastIndexOf("."), object = cut > 0 ? p.what.substring(0, cut) : "";
            if (object === "form")
                object = "";
            viewCode(object);
            codeEvent = cut > 0 ? p.what.substring(cut + 1) : "general";
        }
        Qt.callLater(function () { codeWindow.showLine(p.line); });
    }
    Connections {
        target: AppDebugger
        function onPausedChanged() {
            if (!AppDebugger.paused)
                return;
            studio.showOutput = true;
            studio.showPlace(AppDebugger.frames[0]);
            StudioTools.takeTurn();
            studio.requestActivate();
        }
    }
    function start() {
        if (AppDebugger.paused) {
            AppDebugger.resume();
            return;
        }
        if (StudioTools.running)
            return;
        ensureSaved(function () {
            studio.closeData();
            if (studio.viewMode === "data")
                studio.viewMode = "design";
            if (!studio.checkProject(true))
                return;
            studio.say("--- " + studio.project.app.name + " started ---");
            networkWindow.clear();
            // (only with something to pause at: Qt's debugger makes code slower)
            StudioTools.run(studio.projectPath, studio.hasBreakpoints || studio.pauseOnErrors
                            ? AppDebugger.listen(studio.project, studio.projectPath, studio.breakPlaces(), studio.pauseOnErrors) : "");
        });
    }
    // Run > Run Tests: every test kept with the project (NAME.tests/), each
    // PASS or FAIL in Output with what failed
    function runTests() {
        if (StudioTools.testing)
            return;
        ensureSaved(function () {
            var tests = StudioTools.tests(studio.projectPath);
            if (tests.length === 0) {
                msgBox.show("Run Tests", "This project has no tests yet. Put them in " + Win95Fs.fileName(studio.projectPath).replace(/\.w95proj$/, "")
                            + ".tests/ beside it (record-side.js...), or ask the Assistant to write some.", "info", ["OK"], null);
                return;
            }
            studio.say("--- Running " + tests.length + (tests.length === 1 ? " test" : " tests") + " ---");
            StudioTools.runTests(studio.projectPath);
        });
    }
    function makeProgram() {
        ensureSaved(function () {
            if (!studio.checkProject(true))
                return;
            studio.filePurpose = "make";
            fileDialog.mode = "save";
            fileDialog.filters = [{ label: "Programs (*)", patterns: ["*"] }];
            fileDialog.filterIndex = 0;
            fileDialog.defaultSuffix = "";
            fileDialog.openAt(studio.projectDir, studio.project.app.name);
        });
    }
    // File > Make Installer: a .deb that installs the program, with its
    // Start menu entry (StudioTools.makeInstaller)
    property var installerOptions: null
    // the Start menu folder a first installer starts with: Multimedia for
    // an app that plays sound or video, else Accessories
    function installerFolderGuess() {
        var media = ["MediaPlayer", "Equalizer", "Visualizer", "Recorder", "Waveform", "TabPlayer", "Tuner"];
        var found = false;
        function walk(v) {
            if (found || v === null || typeof v !== "object")
                return;
            if (Array.isArray(v)) {
                v.forEach(walk);
                return;
            }
            if (media.indexOf(v.type) >= 0) {
                found = true;
                return;
            }
            for (var k in v)
                walk(v[k]);
        }
        walk(project.forms);
        return found ? "Multimedia" : "Accessories";
    }
    function makeInstaller() {
        ensureSaved(function () {
            if (!studio.checkProject(true))
                return;
            dialogs.makeInstaller(project.app, project.installer || { folder: studio.installerFolderGuess() }, function (settings) {
                // kept in the project, for next time
                studio.change(function () { project.installer = settings; });
                var app = project.app;
                studio.installerOptions = { name: app.name, title: app.title || app.name, version: app.version,
                                            folder: settings.folder, description: settings.description,
                                            publisher: settings.publisher, email: settings.email, icon: settings.icon, urlScheme: app.urlScheme || "",
                                            startAtLogin: settings.startAtLogin === true, updateUrl: settings.updateUrl || "" };
                studio.filePurpose = "installer";
                fileDialog.mode = "save";
                fileDialog.filters = [{ label: "Setup packages (*.deb)", patterns: ["*.deb"] }];
                fileDialog.filterIndex = 0;
                fileDialog.defaultSuffix = "deb";
                fileDialog.openAt(studio.projectDir, StudioTools.packageName(app.name) + "_" + app.version + "_"
                                  + StudioTools.installerDefaults().arch + ".deb");
            });
        });
    }
    Connections {
        target: StudioTools
        function onOutput(line) { studio.say(line); }
        function onAppIdle() { AppDebugger.returned(); }
        function onNetwork(entry) { networkWindow.add(entry); }
        // (a crash says so in the line before: StudioTools)
        function onFinished(code) { AppDebugger.close(); studio.say("--- ended" + (code > 0 ? " (exit " + code + ")" : "") + " ---"); }
        function onTestsFinished(passed, failed) {
            studio.say("--- Tests: " + passed + " passed, " + failed + " failed ---");
            if (failed > 0)
                msgBox.show("Run Tests", failed + (failed === 1 ? " test" : " tests") + " failed, " + passed + " passed. What failed is in Output.",
                            "warning", ["OK"], null);
            else if (passed > 0)
                msgBox.show("Run Tests", "All " + passed + (passed === 1 ? " test" : " tests") + " passed.", "info", ["OK"], null);
        }
        function onProjectFileChanged() { reloadTimer.restart(); }
    }

    // ------------------------------------------- the project changed on disk
    // Another program wrote the project (Claude through win95studio-mcp, an
    // editor): with nothing unsaved here it's taken as it is, as one change
    // that Undo takes back; with unsaved changes, the Studio asks first.
    // Not while a dialog or menu is open (it may hold a copy of a piece).
    Timer {
        id: reloadTimer
        interval: 200
        onTriggered: studio.reloadFromDisk()
    }
    property bool reloadAsking: false
    // the same JSON whatever order its keys were made in
    function canonical(v) {
        if (Array.isArray(v))
            return "[" + v.map(canonical).join(",") + "]";
        if (v !== null && typeof v === "object")
            return "{" + Object.keys(v).sort().map(function (k) { return JSON.stringify(k) + ":" + canonical(v[k]); }).join(",") + "}";
        return JSON.stringify(v);
    }
    function reloadFromDisk() {
        if (projectPath === "" || reloadAsking)
            return;
        if (modalOpen) {
            reloadTimer.restart();
            return;
        }
        var r = StudioTools.loadProject(projectPath);
        if (!r.ok)
            return; // (gone, or not all there yet: the next change says)
        flush();
        if (canonical(r.project) === canonical(project))
            return;
        if (!modified) {
            takeFromDisk(r.project);
            return;
        }
        reloadAsking = true;
        msgBox.show("Wayland Studio", Win95Fs.fileName(projectPath) + " was changed by another program.\n\n"
                    + "Load it? The changes you haven't saved here will be lost.", "question", ["Yes", "No"], function (i) {
            reloadAsking = false;
            if (i !== 0)
                return;
            var again = StudioTools.loadProject(projectPath);
            if (again.ok)
                takeFromDisk(again.project);
        });
    }
    function takeFromDisk(p) {
        var stack = undoStack;
        stack.push(JSON.stringify(project));
        if (stack.length > 100)
            stack.shift();
        undoStack = stack;
        redoStack = [];
        if (viewMode === "data") {
            // (the table may have changed under the Data view)
            closeData();
            viewMode = "design";
        }
        project = JSON.parse(JSON.stringify(p));
        modified = false;
        fixView();
        revision++;
    }

    // ------------------------------------------------------------------ menus

    function fileMenu() {
        return [
            { text: "&New Project", shortcut: "Ctrl+N", action: newProject },
            { text: "&Open Project...", shortcut: "Ctrl+O", action: showOpen },
            { text: "&Save Project", shortcut: "Ctrl+S", action: save },
            { text: "Save Project &As...", action: function () { studio.saveAs(null); } },
            { separator: true },
            { text: "Ma&ke Program...", action: makeProgram },
            { text: "Make &Installer...", action: makeInstaller },
            { text: "Source &Control...", shortcut: "Ctrl+Shift+G", enabled: projectPath !== "", action: function () {
                sourceControl.open(projectDir);
            } },
            { separator: true },
            { text: "E&xit", action: function () { studio.close(); } },
        ];
    }
    function editMenu() {
        var has = designing && selection.length > 0;
        return [
            { text: "&Undo", shortcut: "Ctrl+Z", enabled: undoStack.length > 0, action: undo },
            { text: "&Redo", shortcut: "Ctrl+Y", enabled: redoStack.length > 0, action: redo },
            { separator: true },
            { text: "Cu&t", shortcut: "Ctrl+X", enabled: has, action: cut },
            { text: "&Copy", shortcut: "Ctrl+C", enabled: has, action: copy },
            { text: "&Paste", shortcut: "Ctrl+V", enabled: designing && clipboard.length > 0, action: paste },
            { text: "&Delete", shortcut: "Del", enabled: has, action: deleteSelected },
            { separator: true },
            { text: "Select &All", shortcut: "Ctrl+A", enabled: designing, action: selectAll },
        ];
    }
    function viewMenu() {
        var form = viewKind === "form", table = viewKind === "table";
        return [
            { text: "&Object", shortcut: "Shift+F7", enabled: form, checked: form && viewMode === "object", action: function () { studio.setMode("object"); } },
            { text: "&Code", shortcut: "F7", enabled: form, checked: form && viewMode === "code", action: function () { studio.setMode("code"); } },
            { text: "&QML Source", enabled: form, action: showQml },
            { separator: true },
            { text: "&Design", enabled: table, checked: table && viewMode === "design", action: function () { studio.setMode("design"); } },
            { text: "D&ata", enabled: table, checked: table && viewMode === "data", action: function () { studio.setMode("data"); } },
            { separator: true },
            { text: "&Grid Dots", checked: showGrid, action: function () { studio.showGrid = !studio.showGrid; } },
            { text: "Grid of &4", checked: gridSize === 4, action: function () { studio.gridSize = 4; } },
            { text: "Grid of &8", checked: gridSize === 8, action: function () { studio.gridSize = 8; } },
            { text: "Grid of 1&6", checked: gridSize === 16, action: function () { studio.gridSize = 16; } },
            { separator: true },
            { text: "Out&put", checked: showOutput, action: function () { studio.showOutput = !studio.showOutput; } },
            { text: "&Network", checked: networkWindow.visible, action: function () {
                if (networkWindow.visible) {
                    networkWindow.close();
                } else {
                    networkWindow.show();
                    networkWindow.raise();
                }
            } },
            { text: "&Assistant", shortcut: "Ctrl+Shift+A", checked: showAssistant, action: toggleAssistant },
        ];
    }
    function projectMenu() {
        return [
            { text: "Add &Form", action: addForm },
            { text: "Add &Table", action: addTable },
            { text: "&Shared Code", enabled: project.forms.length > 0, action: openSharedCode },
            { text: "Add &Help Page...", action: addHelpPage },
            { text: "New Pla&n...", action: function () { studio.newProjectFile("plan", ""); } },
            { text: "New Spe&c...", action: function () { studio.newProjectFile("spec", ""); } },
            { text: "Add Form for " + (viewKind === "table" ? viewName : "a Table"), enabled: viewKind === "table", action: addFormForTable },
            { text: "&Remove " + (viewKind !== "" ? viewName : ""), enabled: viewKind !== "", action: removeCurrent },
            { separator: true },
            { text: "&Database...", action: function () {
                dialogs.editDatabase(project.database, function (config) {
                    studio.closeData();
                    var changed = JSON.stringify(config) !== JSON.stringify(project.database);
                    studio.change(function () { project.database = config; });
                    // another database: what's in it already can come into the project
                    if (changed)
                        studio.importTables(true);
                });
            } },
            { text: "&Import Tables...", action: function () { studio.importTables(false); } },
            { text: "AP&Is...", action: function () {
                studio.loadSecrets();
                dialogs.editApis(project.apis || [], function (apis) {
                    studio.closeData();
                    studio.change(function () { project.apis = apis; });
                });
            } },
            { text: "Add API Ta&ble...", action: studio.addApiTable },
            { text: "Import API &Description...", action: function () {
                studio.filePurpose = "openapi";
                fileDialog.mode = "open";
                fileDialog.filters = [
                    { label: "API descriptions (*.yaml *.yml *.json *.graphql)", patterns: ["*.yaml", "*.yml", "*.json", "*.graphql", "*.gql", "*.graphqls"] },
                    { label: "All Files (*.*)", patterns: ["*"] },
                ];
                fileDialog.filterIndex = 0;
                fileDialog.defaultSuffix = "";
                fileDialog.openAt(studio.projectDir !== "" ? studio.projectDir : Win95Fs.homePath(), "");
            } },
            { text: "&Secrets...", action: function () {
                dialogs.editSecrets(project.app.name || "", project.secrets || [], AppSecrets.usedIn(project), function (secrets) {
                    studio.change(function () {
                        if (secrets.length)
                            project.secrets = secrets;
                        else
                            delete project.secrets;
                    });
                });
            } },
            { text: "&Properties...", action: function () {
                studio.loadSecrets();
                dialogs.editProject(project.app, project.ai || {}, function (app, ai) {
                    studio.change(function () {
                        project.app = app;
                        if (ai)
                            project.ai = ai;
                        else
                            delete project.ai;
                    });
                });
            } },
        ];
    }
    function formatMenu() {
        var some = designing && selection.length > 0, several = designing && selection.length > 1;
        return [
            { text: "Align &Lefts", enabled: several, action: function () { studio.align("left"); } },
            { text: "Align &Rights", enabled: several, action: function () { studio.align("right"); } },
            { text: "Align &Tops", enabled: several, action: function () { studio.align("top"); } },
            { text: "Align &Bottoms", enabled: several, action: function () { studio.align("bottom"); } },
            { separator: true },
            { text: "Make Same &Width", enabled: several, action: function () { studio.align("width"); } },
            { text: "Make Same &Height", enabled: several, action: function () { studio.align("height"); } },
            { separator: true },
            { text: "&Center in Form Horizontally", enabled: some, action: function () { studio.align("centerH"); } },
            { text: "Center in Form &Vertically", enabled: some, action: function () { studio.align("centerV"); } },
            { separator: true },
            { text: "Bring to &Front", enabled: some, action: function () { studio.restack(true); } },
            { text: "&Send to Back", enabled: some, action: function () { studio.restack(false); } },
        ];
    }
    readonly property bool codeShown: viewKind === "form" && viewMode === "code"
    function runMenu() {
        return [
            { text: AppDebugger.paused ? "&Continue" : "&Start", shortcut: "F5", enabled: !StudioTools.running || AppDebugger.paused, action: start },
            { text: "&End", enabled: StudioTools.running, action: function () { StudioTools.stop(); } },
            { separator: true },
            { text: "&Check for Problems", action: function () {
                studio.ensureSaved(function () { studio.checkProject(false); });
            } },
            { text: "Run &Tests", enabled: !StudioTools.testing, action: runTests },
            { separator: true },
            { text: "Toggle &Breakpoint", shortcut: "F9", enabled: codeShown, action: function () { codeWindow.toggleBreakpoint(); } },
            { text: "C&lear All Breakpoints", enabled: hasBreakpoints, action: function () {
                studio.breakpoints = {};
                AppDebugger.setBreakpoints([]);
            } },
            { text: "Pause on E&rrors", checked: pauseOnErrors, action: function () {
                studio.pauseOnErrors = !studio.pauseOnErrors;
                AppDebugger.setPauseOnErrors(studio.pauseOnErrors);
            } },
            { separator: true },
            { text: "&Pause", enabled: AppDebugger.active && !AppDebugger.paused, action: function () { AppDebugger.pause(); } },
            { text: "Step &Into", shortcut: "F8", enabled: AppDebugger.paused, action: function () { AppDebugger.stepInto(); } },
            { text: "Step &Over", shortcut: "Shift+F8", enabled: AppDebugger.paused, action: function () { AppDebugger.stepOver(); } },
            { text: "Step O&ut", shortcut: "Ctrl+Shift+F8", enabled: AppDebugger.paused, action: function () { AppDebugger.stepOut(); } },
        ];
    }
    // the manual, in the Markdown Editor
    function openManual(page) {
        var problem = StudioTools.openManual(page || "index.md");
        if (problem !== "")
            msgBox.show("Wayland Studio Manual", problem, "warning", ["OK"], null);
    }
    function openSample() {
        confirmDiscard(function () {
            var path = StudioTools.sampleProject();
            if (path === "")
                msgBox.show("Book Club Sample", "The sample isn't installed (it comes with the manual).", "warning", ["OK"], null);
            else
                openProject(path);
        });
    }
    // Help > Build Apps with Claude: Claude Code (or another MCP client)
    // starts win95studio-mcp and builds apps with its tools
    function showClaude() {
        var server = StudioTools.mcpServer();
        if (server === "") {
            msgBox.show("Build Apps with Claude", "Claude's tools for Wayland Studio (win95studio-mcp) aren't installed.",
                        "error", ["OK"], null);
            return;
        }
        var command = "claude mcp add --scope user wayland-studio -- " + server;
        var claude = StudioTools.claudeCodeInstalled();
        msgBox.show("Build Apps with Claude",
                    "Claude can build Wayland Studio apps for you: the tables, the forms, their code. It works on the "
                    + "project files, and a project open here follows each change (Undo takes one back).\n\n"
                    + "To give Claude Code the tools, run:\n\n" + command + "\n\n"
                    + "Then ask Claude for an app, like \"Make a Wayland Studio app in ~/Recipes for my recipes.\"\n\n"
                    + "Another MCP client: its command is " + server + " (stdio). Help > Contents, Building Apps with Claude, says more.",
                    "info", claude ? ["Add to Claude Code", "Copy Command", "Close"] : ["Copy Command", "Close"], function (i) {
            if (claude && i === 0) {
                var error = StudioTools.addToClaudeCode();
                msgBox.show("Build Apps with Claude", error === ""
                            ? "Claude Code has Wayland Studio's tools now. Start a new Claude Code session and ask it for an app."
                            : "It wasn't added:\n\n" + error, error === "" ? "info" : "error", ["OK"], null);
            } else if (i === (claude ? 1 : 0)) {
                StudioTools.copyText(command);
            }
        });
    }
    // View > Assistant: Claude or a model in Ollama, building the open project
    function toggleAssistant() {
        showAssistant = !showAssistant;
        if (showAssistant) {
            if (width < 1180 && visibility !== Window.Maximized && visibility !== Window.FullScreen)
                width = 1180;
            assistant.opened();
            assistant.focusInput();
        }
    }
    function helpMenu() {
        return [
            { text: "&Contents", shortcut: "F1", action: function () { studio.openManual("index.md"); } },
            { text: "&Building Your First App", action: function () { studio.openManual("first-app.md"); } },
            { text: "&Data Designer", action: function () { studio.openManual("data-designer.md"); } },
            { text: "&Forms and Elements", action: function () { studio.openManual("forms.md"); } },
            { text: "&Writing Code", action: function () { studio.openManual("code.md"); } },
            { text: "An &AI Chat in Your App", action: function () { studio.openManual("ai-chat.md"); } },
            { text: "&Plans and Specs", action: function () { studio.openManual("plans.md"); } },
            { text: "&Reference", action: function () { studio.openManual("reference.md"); } },
            { text: "&Testing Your App", action: function () { studio.openManual("testing.md"); } },
            { separator: true },
            { text: "Open the Book Club &Sample", action: studio.openSample },
            { text: "Build Apps with &Claude...", action: studio.showClaude },
            { text: "The &Assistant", action: function () { studio.openManual("assistant.md"); } },
            { separator: true },
            { text: "&About Wayland Studio", action: function () {
                msgBox.show("About Wayland Studio",
                            "Wayland Studio\n\nMake Wayland 95 apps: tables with rules in the Data Designer, forms on a grid, "
                            + "code for their events, and a program at the end.\n\nWayland 95 " + Wayland95Settings.version,
                            "info", ["OK"], null);
            } },
        ];
    }
    function showQml() {
        flush();
        var form = currentForm();
        if (form)
            dialogs.editText("QML Source - " + form.name + " (to read: changes here aren't kept)",
                             StudioTools.formQml(project, form.name, projectDir), function (text) {});
    }

    Shortcut { sequence: "F1"; enabled: !studio.modalOpen; onActivated: studio.openManual("index.md") }
    Shortcut { sequence: "Ctrl+N"; enabled: !studio.modalOpen; onActivated: studio.newProject() }
    Shortcut { sequence: "Ctrl+O"; enabled: !studio.modalOpen; onActivated: studio.showOpen() }
    Shortcut { sequence: "Ctrl+S"; enabled: !studio.modalOpen; onActivated: studio.save() }
    Shortcut { sequence: "Ctrl+Shift+G"; enabled: !studio.modalOpen && studio.projectPath !== ""; onActivated: sourceControl.open(studio.projectDir) }
    Shortcut { sequence: "F5"; enabled: !studio.modalOpen; onActivated: studio.start() }
    Shortcut { sequence: "F9"; enabled: !studio.modalOpen && studio.codeShown; onActivated: codeWindow.toggleBreakpoint() }
    Shortcut { sequence: "F8"; enabled: !studio.modalOpen && AppDebugger.paused; onActivated: AppDebugger.stepInto() }
    Shortcut { sequence: "Shift+F8"; enabled: !studio.modalOpen && AppDebugger.paused; onActivated: AppDebugger.stepOver() }
    Shortcut { sequence: "Ctrl+Shift+F8"; enabled: !studio.modalOpen && AppDebugger.paused; onActivated: AppDebugger.stepOut() }
    Shortcut { sequence: "Ctrl+Shift+A"; enabled: !studio.modalOpen; onActivated: studio.toggleAssistant() }
    Shortcut { sequence: "F7"; enabled: !studio.modalOpen && studio.viewKind === "form"; onActivated: studio.setMode("code") }
    Shortcut { sequence: "Shift+F7"; enabled: !studio.modalOpen && studio.viewKind === "form"; onActivated: studio.setMode("object") }
    // (while the canvas has the keyboard: a text box keeps these for itself)
    Shortcut { sequence: "Ctrl+Z"; enabled: !studio.modalOpen && formDesigner.activeFocus; onActivated: studio.undo() }
    Shortcut { sequence: "Ctrl+Y"; enabled: !studio.modalOpen && formDesigner.activeFocus; onActivated: studio.redo() }
    Shortcut { sequence: "Ctrl+X"; enabled: !studio.modalOpen && formDesigner.activeFocus; onActivated: studio.cut() }
    Shortcut { sequence: "Ctrl+C"; enabled: !studio.modalOpen && formDesigner.activeFocus; onActivated: studio.copy() }
    Shortcut { sequence: "Ctrl+V"; enabled: !studio.modalOpen && formDesigner.activeFocus; onActivated: studio.paste() }
    Shortcut { sequence: "Ctrl+A"; enabled: !studio.modalOpen && formDesigner.activeFocus; onActivated: studio.selectAll() }

    // ----------------------------------------------------------------- layout

    MenuBar95 {
        id: menuBar
        x: 2
        y: 2
        width: parent.width - 4
        height: 20
        popupMenu: popup
        menus: [
            { title: "File", items: studio.fileMenu },
            { title: "Edit", items: studio.editMenu },
            { title: "View", items: studio.viewMenu },
            { title: "Project", items: studio.projectMenu },
            { title: "Format", items: studio.formatMenu },
            { title: "Run", items: studio.runMenu },
            { title: "Help", items: studio.helpMenu },
        ]
    }

    Rectangle { x: 0; y: 23; width: parent.width; height: 1; color: Theme.shadow }
    Rectangle { x: 0; y: 24; width: parent.width; height: 1; color: Theme.highlight }
    Row {
        id: toolbar
        x: 4
        y: 27
        height: 24
        spacing: 2
        ToolButton95 { height: 24; text: "New"; onClicked: studio.newProject() }
        ToolButton95 { height: 24; text: "Open"; onClicked: studio.showOpen() }
        ToolButton95 { height: 24; text: "Save"; onClicked: studio.save() }
        Item { width: 8; height: 1 }
        ToolButton95 { height: 24; text: "Add Form"; onClicked: studio.addForm() }
        ToolButton95 { height: 24; text: "Add Table"; onClicked: studio.addTable() }
        Item { width: 8; height: 1 }
        ToolButton95 { height: 24; text: "Undo"; enabled: studio.undoStack.length > 0; onClicked: studio.undo() }
        ToolButton95 { height: 24; text: "Redo"; enabled: studio.redoStack.length > 0; onClicked: studio.redo() }
        Item { width: 8; height: 1 }
        ToolButton95 { height: 24; glyph: "▶"; icon: "play"; text: "Start"; enabled: !StudioTools.running || AppDebugger.paused; onClicked: studio.start() }
        ToolButton95 { height: 24; glyph: "■"; icon: "stop"; text: "End"; enabled: StudioTools.running; onClicked: StudioTools.stop() }
        ToolButton95 { height: 24; text: "Make Program"; onClicked: studio.makeProgram() }
        Item { width: 8; height: 1 }
        ToolButton95 { height: 24; text: "Assistant"; checked: studio.showAssistant; onClicked: studio.toggleAssistant() }
    }

    readonly property int topEdge: 56
    readonly property int rightWidth: 264
    readonly property int assistantWidth: showAssistant ? 320 : 0
    readonly property int rightEdge: width - (showAssistant ? assistantWidth + 4 : 0)
    // (taller beside the paused app's variables)
    readonly property int outputHeight: showOutput ? (debugPane.visible ? 224 : 124) : 0
    readonly property int bottomEdge: height - 24 - outputHeight

    // the Toolbox
    Item {
        id: toolbox
        visible: studio.designing
        x: 4
        y: studio.topEdge
        width: 104
        height: studio.bottomEdge - y

        Rectangle {
            width: parent.width
            height: 18
            color: Theme.titleActiveStart
            Label95 { x: 4; height: parent.height; text: "Toolbox"; color: Theme.titleActiveText; font.bold: true }
        }
        // (more than fit: the wheel scrolls it; the thin bar at the right says where)
        Flickable {
            id: toolScroll
            y: 20
            width: parent.width
            height: parent.height - 20
            clip: true
            contentHeight: toolColumn.height
            interactive: contentHeight > height
            boundsBehavior: Flickable.StopAtBounds
        Column {
            id: toolColumn
            Repeater {
                model: [{ type: "", glyph: "↖", label: "Pointer" }].concat(studio.registry.elements)
                delegate: Item {
                    id: toolItem
                    required property var modelData
                    readonly property string type: modelData.type
                    readonly property bool chosen: studio.tool === type
                    width: toolbox.width
                    height: 24
                    Bevel {
                        anchors.fill: parent
                        style: toolItem.chosen || toolMouse.pressed ? "pressed" : "raised"
                        face: toolItem.chosen ? Theme.light : Theme.face
                    }
                    SkinIcon {
                        id: toolArt
                        x: 8 + (toolItem.chosen ? 1 : 0)
                        anchors.verticalCenter: parent.verticalCenter
                        width: 16; height: 16
                        source: Theme.icon(["el-" + (toolItem.type || "pointer").toLowerCase(), "el-other"], 16)
                    }
                    Text {
                        visible: !toolArt.visible
                        x: 4 + (toolItem.chosen ? 1 : 0)
                        width: 24
                        height: parent.height
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        text: toolItem.modelData.glyph
                        color: Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.bold: true
                    }
                    Label95 {
                        x: (Theme.shaded ? 28 : 32) + (toolItem.chosen ? 1 : 0) // (a wider font)
                        height: parent.height
                        text: toolItem.modelData.label || toolItem.type
                    }
                    MouseArea {
                        id: toolMouse
                        anchors.fill: parent
                        onClicked: studio.tool = toolItem.type
                        onDoubleClicked: {
                            if (toolItem.type !== "")
                                studio.addControlCentered(toolItem.type);
                        }
                    }
                }
            }
        }
        }
        Rectangle {
            visible: toolScroll.interactive
            x: parent.width - 3
            y: toolScroll.y + toolScroll.visibleArea.yPosition * toolScroll.height
            width: 3
            height: toolScroll.visibleArea.heightRatio * toolScroll.height
            color: Theme.shadow
        }
    }

    // what's open
    Item {
        id: workArea
        x: studio.designing ? toolbox.x + toolbox.width + 4 : 4
        y: studio.topEdge
        width: studio.rightEdge - x - studio.rightWidth - 8
        height: studio.bottomEdge - y

        Rectangle {
            width: parent.width
            height: 18
            color: Theme.titleActiveStart
            Label95 {
                x: 4
                height: parent.height
                color: Theme.titleActiveText
                font.bold: true
                text: studio.viewKind === "" ? "Nothing is open"
                    : studio.showingShared ? "Shared Code" : studio.viewName + (studio.viewKind === "form" ? " (Form)" : " (Table)")
            }
        }
        Row {
            id: modeTabs
            y: 21
            spacing: 2
            visible: studio.viewKind !== ""
            ToolButton95 {
                height: 22
                text: studio.viewKind === "form" ? "Object" : "Design"
                checked: studio.viewMode === "object" || studio.viewMode === "design"
                onClicked: studio.setMode(studio.viewKind === "form" ? "object" : "design")
            }
            ToolButton95 {
                height: 22
                text: studio.viewKind === "form" ? "Code" : "Data"
                checked: studio.viewMode === "code" || studio.viewMode === "data"
                onClicked: studio.setMode(studio.viewKind === "form" ? "code" : "data")
            }
        }
        Label95 {
            anchors.right: parent.right
            y: 21
            height: 22
            color: Theme.shadow
            text: {
                studio.revision;
                if (!studio.designing)
                    return "";
                var list = studio.selected();
                if (list.length === 0) {
                    var f = studio.currentForm();
                    return f ? f.width + " x " + f.height : "";
                }
                var c = list[list.length - 1];
                return (list.length > 1 ? list.length + " selected    " : "") + c.x + ", " + c.y + "    " + c.width + " x " + c.height;
            }
        }

        FormDesigner {
            id: formDesigner
            y: 46
            width: parent.width
            height: parent.height - y
            visible: studio.viewKind === "form" && studio.viewMode === "object"
            studio: studio
        }
        CodeWindow {
            id: codeWindow
            y: 46
            width: parent.width
            height: parent.height - y
            visible: studio.viewKind === "form" && studio.viewMode === "code"
            studio: studio
        }
        TableDesigner {
            id: tableDesigner
            y: 46
            width: parent.width
            height: parent.height - y
            visible: studio.viewKind === "table"
            studio: studio
        }
    }

    // the Project window
    Item {
        id: explorer
        x: studio.rightEdge - studio.rightWidth - 4
        y: studio.topEdge
        width: studio.rightWidth
        // (room for the Files list)
        height: Math.max(190, Math.round((studio.bottomEdge - studio.topEdge) * 0.45))

        readonly property var entries: {
            studio.revision;
            var out = [{ kind: "head", label: "Forms" }];
            studio.project.forms.forEach(function (f) {
                out.push({ kind: "form", name: f.name, note: studio.project.app.startForm === f.name ? "  (startup)" : "" });
            });
            // (Project > Shared Code starts it)
            if ((studio.project.shared || "").trim() !== "" || studio.showingShared)
                out.push({ kind: "shared", name: "Shared Code", note: "" });
            out.push({ kind: "head", label: "Tables" });
            studio.project.tables.forEach(function (t) { out.push({ kind: "table", name: t.name, note: t.source === "api" ? "  (" + t.api + " API)" : "" }); });
            out.push({ kind: "head", label: "Help", help: true });
            studio.helpList.forEach(function (h) { out.push({ kind: "help", name: h.file, note: "", label: h.title }); });
            out.push({ kind: "head", label: "Files", files: true });
            studio.fileList.forEach(function (f) {
                out.push({ kind: "file", name: f.name, note: "", file: f.file, folder: f.folder, depth: f.depth });
            });
            return out;
        }

        Rectangle {
            width: parent.width
            height: 18
            color: Theme.titleActiveStart
            Label95 {
                x: 4
                width: parent.width - 8
                height: parent.height
                elide: Text.ElideRight
                color: Theme.titleActiveText
                font.bold: true
                text: { studio.revision; return "Project - " + (studio.project.app.title || studio.project.app.name); }
            }
        }
        Bevel { y: 20; width: parent.width; height: parent.height - 20; style: "sunken"; face: Theme.window }
        ListView {
            id: explorerList
            x: 2
            y: 22
            width: parent.width - 4 - (explorerBar.needed ? explorerBar.width : 0)
            height: parent.height - 24
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: explorer.entries
            delegate: Rectangle {
                id: entry
                required property var modelData
                readonly property bool head: modelData.kind === "head"
                readonly property bool isFile: modelData.kind === "file"
                readonly property bool current: isFile ? studio.selectedFile === modelData.file
                    : modelData.kind === "shared" ? studio.showingShared
                    : !head && !studio.showingShared && studio.viewKind === modelData.kind && studio.viewName === modelData.name
                // (a file's indent, by how deep it is)
                readonly property int indent: isFile ? 6 + modelData.depth * 14 : 0
                width: explorerList.width
                height: 18
                color: current && !isFile ? Theme.selection : "transparent"
                // a folder's [+] / [-]
                Rectangle {
                    visible: entry.isFile && entry.modelData.folder
                    x: entry.indent
                    y: 4
                    width: 9
                    height: 9
                    color: Theme.window
                    border.color: Theme.shadow
                    Rectangle { x: 2; y: 4; width: 5; height: 1; color: Theme.text }
                    Rectangle {
                        visible: !studio.openFolders[entry.modelData.file]
                        x: 4; y: 2; width: 1; height: 5; color: Theme.text
                    }
                }
                FileIcon95 {
                    visible: entry.isFile
                    x: entry.indent + 12
                    y: 1
                    size: 16
                    kind: entry.isFile ? (entry.modelData.folder ? "folder"
                                          : Win95Fs.iconKind(StudioTools.projectFilePath(studio.projectPath, entry.modelData.file))) : "file"
                }
                Rectangle {
                    visible: entry.isFile && entry.current
                    x: fileLabel.x - 2
                    width: Math.min(fileLabel.implicitWidth + 4, parent.width - x)
                    height: parent.height
                    color: Theme.selection
                }
                Label95 {
                    id: fileLabel
                    x: entry.isFile ? entry.indent + 31 : entry.head ? 4 : 22
                    width: parent.width - x - 4
                    height: parent.height
                    elide: Text.ElideRight
                    font.bold: entry.head
                    color: entry.current ? Theme.selectionText : Theme.text
                    text: entry.head ? entry.modelData.label
                          : entry.isFile ? entry.modelData.name
                          : entry.modelData.kind === "help" ? entry.modelData.label + (entry.modelData.name === "index.md" ? "  (F1)" : "")
                          : entry.modelData.name + entry.modelData.note
                }
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onPressed: (event) => {
                        var p0 = mapToItem(popup, event.x, event.y);
                        if (entry.modelData.help && event.button === Qt.RightButton) {
                            popup.popup(p0.x, p0.y, [
                                { text: "Add &Help Page...", action: studio.addHelpPage },
                                { text: "&Show the Help", enabled: studio.helpList.length > 0, action: function () { studio.openHelpPage(studio.helpList[0].file, true); } },
                                { text: "Open the Help &Folder", enabled: studio.helpList.length > 0, action: function () {
                                    Qt.openUrlExternally("file://" + StudioTools.helpFolder(studio.projectPath));
                                } },
                            ]);
                            return;
                        }
                        if (entry.modelData.files && event.button === Qt.RightButton) {
                            popup.popup(p0.x, p0.y, studio.filesMenu());
                            return;
                        }
                        if (entry.head)
                            return;
                        if (entry.isFile) {
                            studio.selectedFile = entry.modelData.file;
                            if (event.button === Qt.RightButton)
                                popup.popup(p0.x, p0.y, studio.projectFileMenu(entry.modelData));
                            else if (entry.modelData.folder && event.x < entry.indent + 12)
                                studio.toggleFolder(entry.modelData.file);
                            return;
                        }
                        if (entry.modelData.kind === "help") {
                            var file = entry.modelData.file || entry.modelData.name;
                            if (event.button === Qt.RightButton)
                                popup.popup(p0.x, p0.y, [
                                    { text: "&Edit", action: function () { studio.openHelpPage(file, false); } },
                                    { text: "&Show as the App Does", action: function () { studio.openHelpPage(file, true); } },
                                    { separator: true },
                                    { text: "&Remove", action: function () { studio.removeHelpPage(file); } },
                                ]);
                            return;
                        }
                        if (entry.modelData.kind === "shared") {
                            studio.openSharedCode();
                            return;
                        }
                        if (!entry.current) {
                            if (entry.modelData.kind === "form")
                                studio.openForm(entry.modelData.name, "object");
                            else
                                studio.openTable(entry.modelData.name);
                        }
                        if (event.button !== Qt.RightButton)
                            return;
                        var p = mapToItem(popup, event.x, event.y);
                        var isForm = entry.modelData.kind === "form", name = entry.modelData.name;
                        popup.popup(p.x, p.y, isForm ? [
                            { text: "View &Object", action: function () { studio.setMode("object"); } },
                            { text: "View &Code", action: function () { studio.setMode("code"); } },
                            { separator: true },
                            { text: "&Startup Form", checked: studio.project.app.startForm === name, action: function () {
                                studio.change(function () { studio.project.app.startForm = name; });
                            } },
                            { text: "&Remove", action: studio.removeCurrent },
                        ] : [
                            { text: "&Design", action: function () { studio.setMode("design"); } },
                            { text: "D&ata", action: function () { studio.setMode("data"); } },
                            { text: "Add a &Form for It", action: studio.addFormForTable },
                            { separator: true },
                            { text: "&Remove", action: studio.removeCurrent },
                        ]);
                    }
                    onDoubleClicked: (event) => {
                        if (entry.isFile) {
                            if (!entry.modelData.folder)
                                studio.openProjectFile(entry.modelData.file, false);
                            else if (event.x >= entry.indent + 12)
                                studio.toggleFolder(entry.modelData.file);
                            return;
                        }
                        if (entry.modelData.kind === "form")
                            studio.setMode("code");
                        else if (entry.modelData.kind === "help")
                            studio.openHelpPage(entry.modelData.name, false);
                    }
                }
            }
        }
        ScrollBar95 { id: explorerBar; flickable: explorerList; anchors.right: parent.right; anchors.rightMargin: 2; y: 22; height: explorerList.height }
    }

    // the Properties window
    Item {
        id: properties
        x: explorer.x
        y: explorer.y + explorer.height + 6
        width: studio.rightWidth
        height: studio.bottomEdge - y

        readonly property var objects: {
            studio.revision;
            var form = studio.currentForm(), out = [];
            if (!form)
                return out;
            out.push({ name: "", label: form.name + "  Form" });
            form.controls.forEach(function (c) { out.push({ name: c.name, label: c.name + "  " + c.type }); });
            return out;
        }
        readonly property string leadName: studio.selection.length ? studio.selection[studio.selection.length - 1] : ""

        Rectangle {
            width: parent.width
            height: 18
            color: Theme.titleActiveStart
            Label95 {
                x: 4
                width: parent.width - 8
                height: parent.height
                elide: Text.ElideRight
                color: Theme.titleActiveText
                font.bold: true
                text: "Properties" + (studio.selection.length > 1 ? " - " + studio.selection.length + " elements" : "")
            }
        }
        ComboBox95 {
            id: objectCombo
            y: 21
            width: parent.width
            visible: studio.viewKind === "form"
            popupMenu: popup
            model: properties.objects.map(function (o) { return o.label; })
            currentIndex: {
                for (var i = 0; i < properties.objects.length; ++i) {
                    if (properties.objects[i].name === properties.leadName)
                        return i;
                }
                return 0;
            }
            onActivated: (index) => {
                var name = properties.objects[index].name;
                studio.selection = name === "" ? [] : [name];
            }
        }
        PropertyGrid {
            id: propertyGrid
            y: 45
            width: parent.width
            height: parent.height - y
            visible: studio.viewKind === "form"
            popupMenu: popup
            tools: dialogs
            rows: studio.propertyRows
            onEdited: (name, value) => studio.setProperty(name, value)
        }
        Label95 {
            visible: studio.viewKind !== "form"
            x: 4
            y: 26
            width: parent.width - 8
            wrapMode: Text.Wrap
            verticalAlignment: Text.AlignTop
            color: Theme.shadow
            text: studio.viewKind === "table" ? "A table's and its fields' properties are in the Data Designer, under the list of fields."
                                              : "Project > Add Form or Add Table starts one."
        }
    }

    // the Assistant (View > Assistant)
    AssistantPane {
        id: assistant
        visible: studio.showAssistant
        x: studio.rightEdge
        y: studio.topEdge
        width: studio.assistantWidth
        height: studio.bottomEdge - y
        studio: studio
        popupMenu: popup
        onCloseRequested: studio.showAssistant = false
    }

    // Output: what the running app says, and what the compiler finds wrong.
    // Selectable (drag, Ctrl+A) and copyable (Ctrl+C, or right-click: Copy,
    // Copy All, Select All, Clear). What it shows is also kept for the
    // Assistant (StudioTools.savePanes: its studio_output tool).
    Item {
        id: output
        visible: studio.showOutput
        x: 4
        y: studio.bottomEdge + 4
        width: parent.width - 8 - (debugPane.visible ? debugPane.width + 4 : 0)
        height: studio.outputHeight - 4

        readonly property string allText: studio.outputLines.join("\n")
        // at the end, unless it was scrolled up to read something
        property bool following: true
        property bool settingY: false
        function follow() {
            if (following)
                Qt.callLater(function () {
                    output.settingY = true;
                    outputView.contentY = Math.max(0, outputView.contentHeight - outputView.height);
                    output.settingY = false;
                });
        }
        function menu(mx, my) {
            outputText.forceActiveFocus();
            var p = outputText.mapToItem(popup, mx, my);
            popup.popup(p.x, p.y, [
                { text: "&Copy", shortcut: "Ctrl+C", enabled: outputText.selectedText !== "", action: function () { outputText.copy(); } },
                { text: "Copy A&ll", enabled: output.allText !== "", action: function () { StudioTools.copyText(output.allText); } },
                { separator: true },
                { text: "Select &All", shortcut: "Ctrl+A", action: function () { outputText.forceActiveFocus(); outputText.selectAll(); } },
                { text: "Cl&ear", enabled: output.allText !== "", action: function () { studio.outputLines = []; } },
            ]);
        }

        Rectangle {
            width: parent.width
            height: 18
            color: Theme.titleActiveStart
            Label95 { x: 4; height: parent.height; text: "Output"; color: Theme.titleActiveText; font.bold: true }
            Row {
                anchors.right: parent.right
                anchors.rightMargin: 6
                height: parent.height
                spacing: 14
                Label95 {
                    height: parent.height
                    color: Theme.titleActiveText
                    text: "Copy All"
                    MouseArea { anchors.fill: parent; anchors.margins: -3; onClicked: StudioTools.copyText(output.allText) }
                }
                Label95 {
                    height: parent.height
                    color: Theme.titleActiveText
                    text: "Clear"
                    MouseArea { anchors.fill: parent; anchors.margins: -3; onClicked: studio.outputLines = [] }
                }
            }
        }
        Bevel { y: 20; width: parent.width; height: parent.height - 20; style: "sunken"; face: Theme.window }
        Flickable {
            id: outputView
            x: 4
            y: 22
            width: parent.width - 8 - (outputBar.needed ? outputBar.width : 0)
            height: parent.height - 24
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: width
            contentHeight: outputText.height
            onContentYChanged: if (!output.settingY)
                                   output.following = contentY >= contentHeight - height - 4
            TextEdit {
                id: outputText
                width: outputView.width
                readOnly: true
                selectByMouse: true
                selectByKeyboard: true
                persistentSelection: true // through its right-click menu
                wrapMode: TextEdit.WrapAnywhere
                textFormat: TextEdit.PlainText
                color: Theme.text
                selectionColor: Theme.selection
                selectedTextColor: Theme.selectionText
                font.family: Theme.monoFamily
                font.pixelSize: Theme.fontSize
                text: output.allText
                onHeightChanged: output.follow()
                Keys.onPressed: (event) => {
                    if (event.key === Qt.Key_End && (event.modifiers & Qt.ControlModifier)) {
                        output.following = true;
                        output.follow();
                        event.accepted = true;
                    }
                }
                HoverHandler { cursorShape: Qt.IBeamCursor }
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.RightButton
                    onClicked: (mouse) => output.menu(mouse.x, mouse.y)
                }
            }
        }
        ScrollBar95 { id: outputBar; flickable: outputView; anchors.right: parent.right; anchors.rightMargin: 2; y: 22; height: outputView.height }
    }

    // an app running with breakpoints: where it's paused, and its variables
    DebugPane {
        id: debugPane
        visible: studio.showOutput && AppDebugger.active
        studio: studio
        x: parent.width - width - 4
        y: output.y
        width: Math.max(360, Math.round(parent.width * 0.5))
        height: output.height
    }

    // what Output and View > Network show, kept for the Assistant (its
    // studio_output tool) a moment after they change
    Timer {
        id: panesTimer
        interval: 300
        onTriggered: StudioTools.savePanes(studio.projectPath, studio.outputLines, networkWindow.entries)
    }
    onOutputLinesChanged: panesTimer.restart()
    Connections {
        target: networkWindow
        function onEntriesChanged() { panesTimer.restart(); }
    }
    Connections {
        target: StudioTools
        function onRunningChanged() { panesTimer.restart(); }
    }

    // the status bar
    Item {
        x: 2
        y: parent.height - 22
        width: parent.width - 4
        height: 20
        Bevel { width: parent.width - 262; height: parent.height; style: "thinSunken" }
        Label95 {
            x: 5
            width: parent.width - 272
            height: parent.height
            elide: Text.ElideRight
            text: AppDebugger.paused ? "Paused: " + debugPane.placeText(studio.pausedAt) + "   F5 goes on, F8 a line at a time."
                : StudioTools.running ? "Running " + studio.project.app.name + "..."
                : studio.tool !== "" ? "Drag on the form where the " + studio.tool + " goes (or double-click it in the Toolbox)."
                : studio.projectPath !== "" ? studio.projectPath : "Not saved yet"
        }
        Bevel { x: parent.width - 260; width: 260; height: parent.height; style: "thinSunken" }
        Label95 {
            x: parent.width - 255
            width: 250
            height: parent.height
            elide: Text.ElideRight
            text: {
                studio.revision;
                var d = studio.project.database || {};
                return d.driver === "mysql" ? "MySQL: " + (d.name || "?") + (d.host ? " on " + d.host : "")
                     : d.driver === "postgresql" ? "PostgreSQL: " + (d.name || "?") + (d.host ? " on " + d.host : "")
                     : "SQLite: " + (d.file || "data.db");
            }
        }
    }

    // ---------------------------------------------------------------- dialogs

    Item { id: dialogLayer; anchors.fill: parent; z: 1400 }

    StudioDialogs {
        id: dialogs
        popupMenu: popup
        messageBox: msgBox
        projectDir: studio.projectDir
        formNames: { studio.revision; return studio.project.forms.map(function (f) { return f.name; }); }
        projectTables: { studio.revision; return studio.project.tables || []; }
        projectDatabase: { studio.revision; return studio.project.database || {}; }
        projectApis: { studio.revision; return studio.project.apis || []; }
        onPictureWanted: (callback) => {
            studio.pictureCallback = callback;
            studio.filePurpose = "picture";
            fileDialog.mode = "open";
            fileDialog.filters = [
                { label: "Pictures (*.png *.jpg *.gif *.bmp *.svg)", patterns: ["*.png", "*.jpg", "*.jpeg", "*.gif", "*.bmp", "*.svg"] },
                { label: "All Files (*.*)", patterns: ["*"] },
            ];
            fileDialog.filterIndex = 0;
            fileDialog.defaultSuffix = "";
            fileDialog.openAt(studio.projectDir !== "" ? studio.projectDir : Win95Fs.homePath(), "");
        }
        onMediaWanted: (callback) => {
            studio.pictureCallback = callback;
            studio.filePurpose = "picture";
            fileDialog.mode = "open";
            var sound = ["*.mp3", "*.wav", "*.flac", "*.ogg", "*.oga", "*.opus", "*.m4a", "*.aac", "*.wma"];
            var video = ["*.mp4", "*.m4v", "*.webm", "*.mkv", "*.avi", "*.mov", "*.mpg", "*.mpeg", "*.ogv", "*.wmv"];
            fileDialog.filters = [
                { label: "Sound and Video", patterns: sound.concat(video) },
                { label: "Sound (*.mp3 *.wav *.flac *.ogg *.m4a...)", patterns: sound },
                { label: "Video (*.mp4 *.webm *.mkv *.avi *.mov...)", patterns: video },
                { label: "All Files (*.*)", patterns: ["*"] },
            ];
            fileDialog.filterIndex = 0;
            fileDialog.defaultSuffix = "";
            fileDialog.openAt(studio.projectDir !== "" ? studio.projectDir : Win95Fs.homePath(), "");
        }
    }

    FileDialog95 {
        id: fileDialog
        z: 1600
        messageBox: msgBox
        popupMenu: popup
        allowUrls: studio.filePurpose === "openapi"
        multiple: studio.filePurpose === "attach"
        // (attach: every file picked, below)
        onAcceptedPaths: (paths) => {
            if (studio.filePurpose !== "attach")
                return;
            studio.filePurpose = "";
            var cb = studio.attachCallback;
            studio.attachCallback = null;
            if (cb)
                cb(paths);
        }
        onAccepted: (path) => {
            var purpose = studio.filePurpose;
            if (purpose === "attach")
                return;
            studio.filePurpose = "";
            if (purpose === "open") {
                studio.openProject(path);
            } else if (purpose === "save") {
                var then = studio.afterSave;
                studio.afterSave = null;
                if (studio.saveTo(path) && then)
                    then();
            } else if (purpose === "make") {
                var r = StudioTools.build(studio.projectPath, path);
                if (r.ok) {
                    studio.say("Made " + path);
                    msgBox.show("Make Program", path + "\n\nis " + studio.project.app.name + " as a program of its own: it runs on any Wayland 95.",
                                "info", ["OK"], null);
                } else {
                    r.problems.forEach(function (p) { studio.say("    " + p); });
                    msgBox.show("Make Program", r.problems.join("\n"), "error", ["OK"], null);
                }
            } else if (purpose === "installer") {
                var opts = studio.installerOptions;
                var made = StudioTools.makeInstaller(studio.projectPath, opts, path);
                if (made.ok) {
                    studio.say("Made the installer " + path);
                    msgBox.show("Make Installer", path + "\n\nis the installer for " + opts.title + " " + opts.version
                                + ". Open it on any Wayland 95 (in the File Manager, say) to install " + opts.title
                                + ": it goes in Start > Programs > " + opts.folder + ", and Add/Remove Programs can take it off again.",
                                "info", ["OK"], null);
                } else {
                    made.problems.forEach(function (p) { studio.say("    " + p); });
                    msgBox.show("Make Installer", made.problems.join("\n"), "error", ["OK"], null);
                }
            } else if (purpose === "openapi") {
                studio.importApiDescription(path);
            } else if (purpose === "picture") {
                var cb = studio.pictureCallback;
                studio.pictureCallback = null;
                if (cb)
                    cb(StudioTools.projectRelative(studio.projectDir, path));
            }
        }
    }

    // View > Network: the running app's requests
    NetworkWindow { id: networkWindow; appName: studio.project.app.name || "" }
    SourceControl {
        id: sourceControl
        // (the project as it is now, saved, is what's committed)
        saveFirst: function (then) { studio.ensureSaved(then); }
        ignoreFiles: function () { return studio.gitignoreLines(); }
    }
    // a new repository leaves out what's made from the project (the program,
    // its installers) and the app's own data (its SQLite file)
    function gitignoreLines() {
        var out = ["*.deb"];
        var name = project.app && project.app.name;
        if (name)
            out.push("/" + name);
        var db = project.database || {};
        if (!db.driver || db.driver === "sqlite") {
            var file = String(db.file || "data.db").trim();
            if (file !== ":memory:" && file.indexOf("/") !== 0 && file.indexOf("~") !== 0)
                out.push("/" + file, "/" + file + "-journal", "/" + file + "-wal", "/" + file + "-shm");
        }
        return out;
    }

    MessageBox95 { id: msgBox }
    Menu95 { id: popup }
}
