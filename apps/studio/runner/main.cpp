#include <QAbstractEventDispatcher>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJSEngine>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlContext>
#include <QQmlDebuggingEnabler>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTextStream>
#include <QTimer>
#include <QRegularExpression>
#include <QElapsedTimer>
#include <QQmlComponent>
#include <QProcess>
#include <QTemporaryDir>
#include <functional>
#include <QtQml/qqmlextensionplugin.h>
#include <QtGui/qpa/qplatformwindow_p.h>

#include "aiclient.h"
#include "appcompiler.h"
#include "helppages.h"
#include "appdatabase.h"
#include "appruntime.h"
#include "appsecrets.h"
#include "appdesktop.h"
#include "apprecorder.h"
#include "appsystem.h"
#include "testscripts.h"
#include "testside.h"

Q_IMPORT_QML_PLUGIN(Win95UiPlugin)
Q_IMPORT_QML_PLUGIN(Win95AppPlugin)

// win95apprun - what runs an app made in Wayland Studio.
//
// A program the Studio makes (Make Program) is this file with the compiled
// app on its end; started as that, it runs the app. Otherwise:
//
//   win95apprun PROJECT.w95proj              run a project as it is (the Studio's Start)
//   win95apprun --check PROJECT              compile it; what's wrong, one per line (exit 1 if anything)
//   win95apprun --build PROJECT -o FILE      make the program
//   win95apprun --qml PROJECT [FORM]         the QML a form compiles to
//   win95apprun --shot PROJECT [FORM] -o FILE.png
//                                            a picture of a form as it opens (its load
//                                            code run), off the screen: what's wrong on
//                                            stderr (win95studio-mcp's show_form). --page NAME=PAGE:
//                                            a TabControl's page to show (its title or number)
//   win95apprun --eval SCRIPT.js PROJECT     run a script with the project's database as Db and
//                                            Test.out(text) to print (tests/studio/run.sh)
//   win95apprun --test SCRIPT.js PROJECT [--data DIR] [--timeout SECONDS] [--no-start]
//                                            run the app off the screen, muted, with a test
//                                            script driving it (Test.click, Test.type, Test.check,
//                                            Test.wait...): what happened, on stdout; exit 1 if a
//                                            check failed, the code went wrong or it timed out
//                                            (win95studio-mcp's run_test). --data: where its
//                                            SQLite file is (a copy, say)
//   win95apprun --test-all PROJECT           every test kept with the project (NAME.tests/*.js and
//                                            NAME.test.js), each on a fresh copy of the database,
//                                            no form open first, 60 s at most: a PASS or FAIL line
//                                            each; exit 1 if any failed (the Studio's Run > Run
//                                            Tests, win95studio-mcp's run_tests); --only NAME: one
//   --record-from WAV [--record-speed N]     Recorders record from a prepared WAV, not a device
//                                            (a test's Test.recordFrom(wav, speed); a program's
//                                            W95APP_RECORD_FROM)
//
// A project's SQLite file is kept beside the project; a program's in
// ~/.local/share/<its name> (W95APP_DATA_DIR puts it elsewhere).

namespace {

class TestHelper : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    AppDatabase *db = nullptr;
    Q_INVOKABLE void out(const QString &text) { QTextStream(stdout) << text << '\n'; }
    // SQL as it is, on the project's database ("" or what went wrong):
    // only here, for a test to make a database the Studio didn't
    Q_INVOKABLE QString sql(const QString &statement) { return db ? db->execForTest(statement) : QStringLiteral("no database"); }
    // a script whose answers come later (Promises, App.http): it goes on
    // until Test.done(), or `seconds` (60)
    bool held = false;
    int holdSeconds = 60;
    Q_INVOKABLE void hold(int seconds = 60) { held = true; holdSeconds = seconds; }
    Q_INVOKABLE void done() { QCoreApplication::exit(0); }
};

// Paused at a breakpoint the app can't say anything, and the Studio comes to the
// front then: a program may only hand its own turn on (xdg-activation). So as it's
// clicked and typed at, it tells the Studio a token to come forward with.
// `_w95debug` in the forms' code: paused() is asked by the Studio when it has paused
// the app; back in its event loop after that, the app says so (what was being
// stepped through has ended).
class DebugTurn : public QObject
{
    Q_OBJECT
public:
    explicit DebugTurn(QObject *parent)
        : QObject(parent)
    {
        connect(QAbstractEventDispatcher::instance(), &QAbstractEventDispatcher::aboutToBlock, this, [this] {
            if (m_paused)
                QTextStream(stdout) << "@@w95idle" << Qt::endl;
            m_paused = false;
        });
    }
    Q_INVOKABLE void paused() { m_paused = true; }

protected:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() != QEvent::MouseButtonPress && event->type() != QEvent::KeyPress)
            return false;
        auto *window = qobject_cast<QWindow *>(object);
        auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
        auto *native = window && wayland ? window->nativeInterface<QNativeInterface::Private::QWaylandWindow>() : nullptr;
        if (!native)
            return false;
        connect(native, &QNativeInterface::Private::QWaylandWindow::xdgActivationTokenCreated, this, &DebugTurn::tell, Qt::UniqueConnection);
        native->requestXdgActivationToken(wayland->lastInputSerial());
        return false;
    }

private:
    void tell(const QString &token)
    {
        QTextStream(stdout) << "@@w95turn " << token << Qt::endl;
    }
    bool m_paused = false;
};

void say(const QString &text)
{
    QTextStream(stderr) << text << '\n';
}

// --test: the script's own `Test` is made in JavaScript (testPrelude) on
// this: what it says goes to stdout, in order with what the app says
class TestDriver : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    int passed = 0, failed = 0, errors = 0, pending = 0;
    bool finished = false;
    QElapsedTimer clock;
    std::function<void()> finish;

    static void line(const QString &text) { QTextStream out(stdout); out << text << '\n'; out.flush(); }
    Q_INVOKABLE void log(const QString &text) { line(QStringLiteral("[log] ") + text); }
    Q_INVOKABLE void check(bool ok, const QString &what)
    {
        if (ok)
            ++passed;
        else
            ++failed;
        line((ok ? QStringLiteral("[pass] ") : QStringLiteral("[FAIL] ")) + what);
    }
    Q_INVOKABLE void error(const QString &what) { ++errors; line(QStringLiteral("[error] ") + what); }
    // run `fn` in `ms` milliseconds (the app goes on meanwhile)
    Q_INVOKABLE void wait(int ms, const QJSValue &fn)
    {
        ++pending;
        QJSValue f = fn;
        QTimer::singleShot(qMax(0, ms), this, [this, f]() mutable {
            --pending;
            if (finished)
                return;
            if (f.isCallable()) {
                const QJSValue r = f.call();
                if (r.isError())
                    error(QStringLiteral("test script, line %1: %2").arg(scriptLine(r)).arg(r.toString()));
            }
            settle();
        });
    }
    Q_INVOKABLE void done() { if (!finished && finish) finish(); }
    // the test's own folder (Test.folder): made as it starts, gone when it passes
    QString folder;
    QJSEngine *engine = nullptr;
    Q_PROPERTY(QString folder MEMBER folder CONSTANT)
    // Test.makeSide(name, options): a made-up side of a record, in the test's folder
    Q_INVOKABLE QString makeSide(const QString &name, const QVariantMap &options)
    {
        const QString file = name.trimmed();
        if (file.isEmpty() || file.contains(QLatin1Char('/')) || file.contains(QLatin1Char('\\')) || file == QLatin1String(".")
            || file == QLatin1String("..")) {
            if (engine)
                engine->throwError(QStringLiteral("Test.makeSide: the name is a file's name, like \"side.wav\" (it goes in Test.folder)"));
            return QString();
        }
        const QString path = QDir(folder).filePath(file);
        const QString why = TestSide::make(path, options);
        if (!why.isEmpty()) {
            if (engine)
                engine->throwError(QStringLiteral("Test.makeSide(\"%1\"): %2").arg(file, why));
            return QString();
        }
        return path;
    }
    // Test.makeFile(name, bytes): a file of that size in the test's folder (zeros,
    // and sparse: a 5 GB one takes no room), for copying: its path
    Q_INVOKABLE QString makeFile(const QString &name, double bytes)
    {
        const QString file = QDir::cleanPath(name.trimmed());
        if (file.isEmpty() || file.startsWith(QLatin1Char('/')) || file.startsWith(QLatin1String("..")) || file == QLatin1String(".")) {
            if (engine)
                engine->throwError(QStringLiteral("Test.makeFile: the name is a file's name in Test.folder, like \"a.mp3\" or \"album/01.mp3\""));
            return QString();
        }
        const QString path = QDir(folder).filePath(file);
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || !f.resize(qint64(qMax(0.0, bytes)))) {
            if (engine)
                engine->throwError(QStringLiteral("Test.makeFile(\"%1\"): %2").arg(file, f.errorString()));
            return QString();
        }
        return path;
    }
    // where in the script an error came from: the innermost frame that's
    // the script's own, not the Test helper it went through
    static int scriptLine(const QJSValue &error)
    {
        const QStringList frames = error.property(QStringLiteral("stack")).toString().split(QLatin1Char('\n'));
        static const QRegularExpression at(QStringLiteral("test\\.qml:(\\d+)"));
        for (const QString &f : frames) {
            const QRegularExpressionMatch m = at.match(f);
            if (m.hasMatch() && m.captured(1).toInt() > kPreludeLines)
                return m.captured(1).toInt() - kPreludeLines;
        }
        return error.property(QStringLiteral("lineNumber")).toInt() - kPreludeLines;
    }
    // nothing more to wait for: it's over (once what's queued has run)
    void settle()
    {
        QTimer::singleShot(150, this, [this]() { if (pending == 0 && !finished && finish) finish(); });
    }
    static int kPreludeLines;
};
int TestDriver::kPreludeLines = 0;

// what a test script can use, beside App and Db
const char *testPrelude = R"JS(var Test = (function () {
    var D = TestDriver;
    function form(f) {
        var o = typeof f === "string" ? App.form(f) : f;
        if (!o) throw new Error("the form " + f + " isn't open (Test.open(\"" + f + "\") opens it)");
        return o;
    }
    function element(f, name) {
        var o = form(f), e = o.element(name);
        if (!e) throw new Error(o.formName + " has no element named " + name);
        return e;
    }
    function kind(e) { return String(e).replace(/^App/, "").replace(/(_QMLTYPE)?_\d+.*$/, "").replace(/\(.*$/, ""); }
    function usable(e, what) {
        // (on a TabControl's page that isn't showing: a person would have to choose its tab first)
        for (var at = e, t = e.form.tabsOf(e); t; at = t, t = e.form.tabsOf(t)) {
            if (t.currentPage !== at.tabPage)
                throw new Error(e.form.formName + ", " + e.objectName + ": can't be " + what + " (it's on " + t.objectName + "'s page "
                                + str(t.pages[at.tabPage]) + ", which isn't showing: Test.pick(form, \"" + t.objectName + "\", page))");
        }
        if (!e.enabled || !e.visible)
            throw new Error(e.form.formName + ", " + e.objectName + ": can't be " + what + " (" + (!e.visible ? "not Visible" : "not Enabled") + ")");
    }
    function str(v) { return typeof v === "string" ? v : JSON.stringify(v); }
    return {
        log: function () { D.log(Array.prototype.map.call(arguments, str).join(" ")); },
        check: function (ok, what) { D.check(!!ok, what || "(a check)"); return !!ok; },
        equal: function (got, want, what) {
            var ok = str(got) === str(want);
            D.check(ok, (what || "equal") + (ok ? ": " + str(got) : ": got " + str(got) + ", wanted " + str(want)));
            return ok;
        },
        wait: function (ms, fn) { D.wait(ms, fn); },
        done: function () { D.done(); },
        form: form,
        element: element,
        open: function (name, args) { var f = App.openForm(name, args || {}); if (!f) throw new Error("the form " + name + " didn't open"); return f; },
        // a click as a person would: a Button, CheckBox, OptionButton, Label,
        // Image, Visualizer; a Menu's or ToolBar's item by its Name; a
        // DataGrid's row (from 0), or its heading by the field's name (it sorts);
        // a Waveform at a time (ms); a TabPlayer at a bar (from 1)
        click: function (f, name, item, keys) {
            var e = element(f, name), k = kind(e);
            usable(e, "clicked");
            if (k === "MenuBar" || k === "ToolBar") {
                var it = e.itemNamed(item);
                if (!it) throw new Error(e.objectName + " has no item named " + item);
                if (it.enabled === false) throw new Error(e.objectName + ": " + item + " isn't enabled");
                e.choose(it);
            } else if (k === "StatusBar") {
                if (!(Number(item || 0) < e.count)) throw new Error(e.objectName + " has no panel " + item);
                e.click(Number(item || 0));
            } else if (k === "CheckBox") {
                e.toggle();
            } else if (k === "OptionButton") {
                e.choose();
            } else if (k === "DataGrid" && typeof item === "string") {
                if (e.fieldIndex(item) < 0) throw new Error(e.objectName + " has no column " + item);
                e.clickHeading(item);
            } else if (k === "DataGrid") {
                if (item === undefined || item < 0 || item >= e.rows.length) throw new Error(e.objectName + " has no row " + item + " (it has " + e.rows.length + ")");
                // (keys held: "ctrl", "shift")
                e.clickRow(item, keys || "");
            } else if (k === "Waveform") {
                // (a time on it, ms: the playhead goes there)
                e.clickedTime = Math.round(Number(item) || 0);
                e.seek(e.clickedTime);
                e.clicked();
            } else if (k === "TabPlayer") {
                // (a bar, from 1: its first beat)
                if (!e.loaded) throw new Error(e.objectName + " has no song loaded" + (e.error ? " (" + e.error + ")" : ""));
                if (!(Number(item) >= 1 && Number(item) <= e.barCount)) throw new Error(e.objectName + " has no bar " + item);
                if (!e.clickBar(Math.round(Number(item)))) throw new Error(e.objectName + ": bar " + item + " is never played");
            } else if (typeof e.clicked === "function") {
                e.clicked();
            } else {
                throw new Error(e.objectName + " (" + k + ") isn't something to click");
            }
        },
        // a TabPlayer that's playing, this much later (a test run has no sound, and its time stands still)
        tabsAdvance: function (f, name, ms) {
            var e = element(f, name);
            if (kind(e) !== "TabPlayer") throw new Error(e.objectName + " (" + kind(e) + ") isn't a TabPlayer");
            e.testAdvance(Math.max(0, Math.round(Number(ms) || 0)));
        },
        // sound for a Tuner that's listening: samples (-1 to 1, 44,100 a second), or a steady
        // tone's Hz (0: silence) for `ms` (500)
        tunerFeed: function (f, name, sound, ms) {
            var e = element(f, name);
            if (kind(e) !== "Tuner") throw new Error(e.objectName + " (" + kind(e) + ") isn't a Tuner");
            if (!e.listening) throw new Error(e.objectName + " isn't listening (" + e.objectName + ".start())");
            e.testFeed(sound, ms === undefined ? 500 : Number(ms));
        },
        doubleClick: function (f, name, row) {
            var e = element(f, name), k = kind(e);
            usable(e, "double-clicked");
            if (k === "DataGrid" && typeof row === "string") {
                // (a heading's right edge: the column fitted to what it shows)
                if (e.fieldIndex(row) < 0) throw new Error(e.objectName + " has no column " + row);
                if (!e.resizeColumns) throw new Error(e.objectName + ": its columns can't be resized (ResizeColumns is False)");
                e.fitColumn(row);
            } else if (k === "DataGrid") {
                if (row === undefined || row < 0 || row >= e.rows.length) throw new Error(e.objectName + " has no row " + row);
                e.select(row, true);
            } else if (k === "TreeView") {
                var node = e.located(row);
                if (!node) throw new Error(e.objectName + " has no node " + str(row));
                e.reveal(node.key);
                e.choose(node.key);
                if (node.node.lazy === true || (node.node.children || []).length) e.setOpen(node.key, true);
                e.doubleClicked();
            } else if (k === "TabPlayer") {
                // (a bar, from 1: it plays from there)
                if (!e.loaded || !e.clickBar(Math.round(Number(row) || 0))) throw new Error(e.objectName + " has no bar " + row);
                e.play();
            } else if (k === "ListBox") {
                e.choose(row);
                e.doubleClicked();
            } else {
                throw new Error(e.objectName + " (" + k + ") has nothing to double-click");
            }
        },
        // typing into a TextBox (all of what's there replaced), then Enter if `enter`
        type: function (f, name, text, enter) {
            var e = element(f, name);
            usable(e, "typed in");
            if (e.readOnly) throw new Error(e.objectName + " is Locked");
            if (kind(e) === "NumberBox") {
                var n = e.read(text);
                if (n === undefined) throw new Error(e.objectName + " takes a number, not " + str(text));
                e.put(n === null ? (e.bound ? null : e.value) : e.within(n));
                if (enter) e.accepted();
                return;
            }
            e.text = String(text);
            e.changed();
            if (enter) e.accepted();
        },
        // a DataGrid's row right-clicked (on the page, from 0), and an item of its menu
        // chosen by its text or name (none: the menu only opens, menuOpening runs)
        rightClick: function (f, name, row, item) {
            var e = element(f, name), k = kind(e);
            usable(e, "right-clicked");
            if (k !== "DataGrid") throw new Error(e.objectName + " (" + k + ") has no right-click menu here");
            if (row < 0 || row >= e.rows.length) throw new Error(e.objectName + " has no row " + row);
            if (!e.menuItems || e.menuItems.length === 0) throw new Error(e.objectName + " has no MenuItems");
            e.rightClickRow(row);
            e.menuOpening();
            if (item === undefined || item === null)
                return;
            var plain = function (t) { return String(t).replace(/&&/g, "\u0001").replace(/&/g, "").replace(/\u0001/g, "&"); };
            var found = e.menuEntries().filter(function (m) { return !m.separator && (m.name === item || plain(m.text) === item || m.text === item); })[0];
            if (!found) throw new Error(e.objectName + "'s menu has no item " + item);
            if (!found.enabled) throw new Error(e.objectName + "'s menu: " + item + " isn't enabled");
            e.chooseMenuItem(found.name);
        },
        // a DataGrid's filter box under a column's heading (ShowFilters), typed into
        filter: function (f, name, field, text) {
            var e = element(f, name);
            usable(e, "filtered");
            if (!e.showFilters) throw new Error(e.objectName + " has no filter boxes (ShowFilters is False)");
            if (e.fieldIndex(field) < 0) throw new Error(e.objectName + " has no column " + field);
            e.setFilter(field, text);
        },
        // a DataGrid heading's right edge dragged `pixels` right (left: less than 0)
        dragColumn: function (f, name, field, pixels) {
            var e = element(f, name);
            usable(e, "resized");
            if (!e.resizeColumns) throw new Error(e.objectName + ": its columns can't be resized (ResizeColumns is False)");
            if (e.fieldIndex(field) < 0) throw new Error(e.objectName + " has no column " + field);
            var before = e.columnWidth(field);
            e.holdWidths();
            e.resizeTo(field, before + Number(pixels));
            e.resizedColumn = field;
            e.columnResized();
        },
        // a ComboBox's or ListBox's item, a TabControl's page (its index from 0, or its text); a
        // Slider's or NumberBox's value; a TreeView's node (its text, or its path: ["Queen", "Jazz"])
        pick: function (f, name, what) {
            var e = element(f, name), k = kind(e);
            usable(e, "changed");
            if (k === "Slider") {
                e.moved(Number(what));
                return;
            }
            if (k === "NumberBox") {
                e.put(e.within(Number(what)));
                return;
            }
            if (k === "TreeView") {
                var node = e.located(what);
                if (!node) throw new Error(e.objectName + " has no node " + str(what));
                e.reveal(node.key);
                e.choose(node.key);
                return;
            }
            if (k === "TabControl") {
                if (e.pageNumber(what) < 0) throw new Error(e.objectName + " has no page " + str(what) + " (" + str(e.pages) + ")");
                e.choose(e.pageNumber(what));
                return;
            }
            var i = typeof what === "number" ? what : (e.items || []).indexOf(String(what));
            if (i < 0) throw new Error(e.objectName + " has no item " + str(what) + " (" + str(e.items) + ")");
            e.choose(i);
        },
        // a Timer's timer event, now
        tick: function (f, name) { var e = element(f, name); e.count += 1; e.timer(); },
        // the next message box's answer (a button's text or index; else the first),
        // and the next file box's (a path or a list; else it's cancelled)
        answer: function (a) { App.testAnswer(a); },
        choose: function (paths) { App.testChoose(paths); },
        // the last notification's action clicked (its text; "" the notification
        // itself; null closed); the tray icon clicked ("click") or a menu item chosen
        notificationAction: function (a) { App.testNotificationAction(a === undefined ? "" : a); },
        trayChoose: function (what) { App.tray.testChoose(what === undefined ? "click" : what); },
        // an API's answers, from the test instead of its server (no sign-in): "GET /products/*",
        // the data, { status, headers, delay }; an API with any has a 501 for the rest.
        // mockHttp: App.http's, by the whole address or its path. calls(): what was asked
        mockApi: function (api, request, data, options) { App.testMock(api, request, data, options); },
        // what App.system.info says, merged into a made-up healthy computer:
        // Test.systemInfo({ libraries: { mp3lame: { found: false } } })
        systemInfo: function (changes) { App.system.testSet(changes); },
        // the Recorders record from this WAV (its path; `speed` times as fast as it plays)
        recordFrom: function (wav, speed) { App.audio.testInput(String(wav), speed > 0 ? speed : 1); },
        // one of the made-up recording devices ("Scarlett", "Built-in") pulled out, or plugged back
        // in: a Recorder recording from it stops (failed, "unplugged"), App.system.watch's functions are called
        unplugInput: function (name) { if (!App.system.testPlugInput(String(name), false)) throw new Error("Test.unplugInput: no made-up recording device " + name); },
        plugInput: function (name) { if (!App.system.testPlugInput(String(name), true)) throw new Error("Test.plugInput: no made-up recording device " + name); },
        // the test's own folder: real, made as it starts, gone when it passes (kept, and said, when it fails)
        folder: D.folder,
        // a made-up side of a record, a WAV in Test.folder: its path
        makeSide: function (name, options) { return D.makeSide(String(name), options || {}); },
        // a file of `bytes` (zeros; sparse, so a 5 GB one is fine) in Test.folder: its path
        makeFile: function (name, bytes) { return D.makeFile(String(name), Number(bytes) || 0); },
        // a made-up USB stick App.drives lists, mounted at a folder in Test.folder:
        // { label: "CAR USB", uuid, fsType: "vfat", size: 1e9, mounted: true, speed (bytes/s) } -> its id
        fakeDrive: function (options) { return App.drives.testFake(options || {}); },
        // a fake drive pulled out, or plugged back in (App.drives.watch's functions are called)
        unplug: function (id) { if (!App.drives.testPlug(String(id), false)) throw new Error("Test.unplug: no plugged-in fake drive " + id); },
        plug: function (id) { if (!App.drives.testPlug(String(id), true)) throw new Error("Test.plug: no unplugged fake drive " + id); },
        // a made-up CD drive App.cd lists, with a CD in it: { tracks: [ms, ...], data, cdText, mcn,
        // badSectors: { track: n }, unreadable: [tracks], speed } -> { id, insert(cd), remove() }
        fakeCd: function (options) {
            var id = App.cd.testFake(options || {});
            var put = function (cd) { var why = App.cd.testInsert(id, cd); if (why) throw new Error("Test.fakeCd: " + why); };
            return { id: id, insert: function (cd) { put(cd || options || {}); }, remove: function () { put(null); } };
        },
        mockHttp: function (request, data, options) { App.testMock("", request, data, options); },
        calls: function () { return App.testMockCalls(); },
        messages: function () { return App.testMessages(); },
        lastMessage: function () { var m = App.testMessages(); return m.length ? m[m.length - 1] : ""; }
    };
})();
)JS";

QJsonObject readProject(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("%1 can't be read: %2").arg(path, file.errorString());
        return {};
    }
    QJsonParseError parse;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parse);
    if (!doc.isObject()) {
        *error = QStringLiteral("%1 isn't a Wayland Studio project (%2).").arg(path, parse.errorString());
        return {};
    }
    return doc.object();
}

// open the app's database and bring it up to the project's tables
// (`always`: even a project with no tables yet, to read what's in it: --eval)
bool openDatabase(AppDatabase &db, const QJsonObject &compiled, const QString &dataDir, QString *error, bool always = false)
{
    const QVariantList tables = compiled.value(QLatin1String("tables")).toVariant().toList();
    // (its requests' proxy: Project > Properties)
    const QJsonObject app = compiled.value(QLatin1String("app")).toObject();
    AppDatabase::setProxy(app.value(QLatin1String("proxy")).toString(), app.value(QLatin1String("noProxy")).toString());
    db.setApis(compiled.value(QLatin1String("apis")).toVariant().toList());
    db.setSchema(tables);
    if (tables.isEmpty() && !always)
        return true;
    if (!db.open(compiled.value(QLatin1String("database")).toObject().toVariantMap(), dataDir)) {
        *error = QStringLiteral("The database didn't open.\n\n") + db.lastError();
        return false;
    }
    const QVariantMap synced = db.syncSchema();
    if (!synced.value(QStringLiteral("ok")).toBool()) {
        *error = QStringLiteral("The database's tables couldn't be set up.\n\n") + synced.value(QStringLiteral("error")).toString();
        return false;
    }
    return true;
}

// the ${secret:...} the app uses, read from the keyring before anything signs
// in or opens the database; the ones it hasn't got are asked for (`ask`: a
// run someone sees) or said (a test's). false: they cancelled
bool loadSecrets(const QJsonObject &compiled, const QString &appName, QQmlEngine *ask, const QString &title, bool quiet = false)
{
    AppSecrets *secrets = AppSecrets::instance();
    secrets->setApp(appName);
    const QVariantMap c = compiled.toVariantMap();
    const QStringList names = AppSecrets::namesUsed(c);
    if (names.isEmpty())
        return true;
    const QStringList missing = secrets->loadAndWait(names);
    if (missing.isEmpty())
        return true;
    if (!ask) {
        if (quiet)
            return true;
        for (const QString &n : missing)
            say(QStringLiteral("The secret %1 isn't set (Project > Secrets..., or W95_SECRET_%2).").arg(n, n.toUpper()));
        return true;
    }
    return askForSecrets(ask, title, missing, c.value(QStringLiteral("secrets")).toList());
}


// --test-all: each test kept with the project, run by this program on its
// own, on a fresh copy of the SQLite database, with no form open first
int runAllTests(const QString &projectPath, const QJsonObject &project, double timeout, const QString &only)
{
    QVariantList tests = TestScripts::all(projectPath);
    QTextStream out(stdout);
    if (!only.isEmpty()) {
        QString want = only;
        if (want.endsWith(QLatin1String(".js")))
            want.chop(3);
        QVariantList kept;
        for (const QVariant &v : std::as_const(tests))
            if (v.toMap().value(QStringLiteral("name")).toString() == want)
                kept << v;
        if (kept.isEmpty()) {
            QStringList names;
            for (const QVariant &v : std::as_const(tests))
                names << v.toMap().value(QStringLiteral("name")).toString();
            out << "There's no test " << want << " (the tests: " << names.join(QStringLiteral(", ")) << ")\n";
            return 1;
        }
        tests = kept;
    }
    if (tests.isEmpty()) {
        out << "No tests: put them in " << QDir(QFileInfo(projectPath).absolutePath()).relativeFilePath(TestScripts::folder(projectPath))
            << "/ (record-side.js...)\n";
        return 0;
    }
    const QJsonObject database = project.value(QLatin1String("database")).toObject();
    const QString driver = database.value(QLatin1String("driver")).toString(QStringLiteral("sqlite"));
    QString file = database.value(QLatin1String("file")).toString().trimmed();
    if (file.isEmpty())
        file = QStringLiteral("data.db");
    int passed = 0, failed = 0;
    for (const QVariant &v : tests) {
        const QVariantMap t = v.toMap();
        const QString name = t.value(QStringLiteral("name")).toString();
        QTemporaryDir dir(QDir::tempPath() + QStringLiteral("/w95tests-XXXXXX"));
        QStringList args{ QStringLiteral("--test"), t.value(QStringLiteral("file")).toString(), projectPath,
                          QStringLiteral("--timeout"), QString::number(timeout), QStringLiteral("--no-start") };
        if (driver == QLatin1String("sqlite") && file != QLatin1String(":memory:")) {
            const QString from = QFileInfo(file).isAbsolute() ? file : QFileInfo(projectPath).absoluteDir().filePath(file);
            const QString to = QFileInfo(file).isAbsolute() ? dir.filePath(QFileInfo(file).fileName()) : dir.filePath(file);
            QDir().mkpath(QFileInfo(to).absolutePath());
            if (QFileInfo::exists(from))
                QFile::copy(from, to);
            args << QStringLiteral("--data") << dir.path();
        }
        QProcess p;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        env.insert(QStringLiteral("W95APP_NO_MPRIS"), QStringLiteral("1"));
        p.setProcessEnvironment(env);
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(QCoreApplication::applicationFilePath(), args);
        const bool ended = p.waitForFinished(int(timeout * 1000) + 20000);
        if (!ended) {
            p.kill();
            p.waitForFinished(2000);
        }
        const QString said = QString::fromUtf8(p.readAll());
        static const QRegularExpression summary(QStringLiteral("(\\d+) passed, (\\d+) failed, (\\d+) errors?"));
        const auto m = summary.match(said);
        const bool ok = ended && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
        QString counts = m.hasMatch() ? QStringLiteral("%1 passed, %2 failed, %3 %4").arg(m.captured(1), m.captured(2), m.captured(3),
                                                                                        m.captured(3) == QLatin1String("1") ? QStringLiteral("error") : QStringLiteral("errors"))
                                      : (ended ? QStringLiteral("it stopped (exit %1)").arg(p.exitCode()) : QStringLiteral("it didn't end"));
        if (ok) {
            ++passed;
            out << "PASS  " << name << " (" << counts << ")\n";
        } else {
            ++failed;
            out << "FAIL  " << name << " (" << counts << ")\n";
            for (const QString &line : said.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                if (line.startsWith(QLatin1String("[pass]")) || line.contains(QLatin1String("VDPAU")))
                    continue;
                out << "      " << line << '\n';
            }
        }
        out.flush();
    }
    out << passed << " passed, " << failed << " failed\n";
    return failed ? 1 : 0;
}

} // namespace

int main(int argc, char *argv[])
{
    // --shot draws off the screen, with Qt Quick's software renderer
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], "--shot") == 0 || qstrcmp(argv[i], "--test") == 0) {
            qputenv("QT_QPA_PLATFORM", "offscreen");
            QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
        }
        // (a picture or a test run never shows on the desktop's sound menu)
        if (qstrcmp(argv[i], "--shot") == 0 || qstrcmp(argv[i], "--test") == 0 || qstrcmp(argv[i], "--check") == 0)
            qputenv("W95APP_NO_MPRIS", "1");
    }
    QGuiApplication app(argc, argv);
    QStringList args = app.arguments();
    args.removeFirst();

    // a program: the app on the end of this file
    QJsonObject compiled;
    QString dataDir;
    const QByteArray payload = AppCompiler::payloadOf(QCoreApplication::applicationFilePath());
    const bool program = !payload.isEmpty();
    QString mode;
    QString projectPath;
    QString shotForm, shotPath;
    QStringList shotPages;
    QString testScript, testData;
    QString startUrl; // (a web address of the app's own: myapp://...)
    double testTimeout = 20;
    bool timeoutGiven = false;
    QString onlyTest;
    bool testStart = true;

    // (W95APP_RECORD_FROM: a program's Recorders record from a prepared WAV)
    if (!qEnvironmentVariableIsEmpty("W95APP_RECORD_FROM"))
        AudioRecorder::setTestInput(QFileInfo(qEnvironmentVariable("W95APP_RECORD_FROM")).absoluteFilePath());

    if (program) {
        // started by its address (the .desktop file's %u)
        static const QRegularExpression scheme(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]*:"));
        for (const QString &a : std::as_const(args)) {
            if (scheme.match(a).hasMatch()) {
                startUrl = a;
                break;
            }
        }
        compiled = AppCompiler::unpack(payload);
        if (compiled.isEmpty()) {
            say(QStringLiteral("This program's app can't be read (the file is damaged)."));
            return 1;
        }
    } else {
        QString outPath, script, formName;
        for (int i = 0; i < args.size(); ++i) {
            const QString a = args.at(i);
            if (a == QLatin1String("--check") || a == QLatin1String("--build") || a == QLatin1String("--qml")
                || a == QLatin1String("--shot")) {
                mode = a.mid(2);
            } else if (a == QLatin1String("--eval") && i + 1 < args.size()) {
                mode = QStringLiteral("eval");
                script = args.at(++i);
            } else if (a == QLatin1String("--test-all")) {
                mode = QStringLiteral("test-all");
            } else if (a == QLatin1String("--page") && i + 1 < args.size()) {
                shotPages << args.at(++i);
            } else if (a == QLatin1String("--only") && i + 1 < args.size()) {
                onlyTest = args.at(++i);
            } else if (a == QLatin1String("--test") && i + 1 < args.size()) {
                mode = QStringLiteral("test");
                script = args.at(++i);
            } else if (a == QLatin1String("--data") && i + 1 < args.size()) {
                testData = args.at(++i);
            } else if (a == QLatin1String("--timeout") && i + 1 < args.size()) {
                testTimeout = args.at(++i).toDouble();
                timeoutGiven = true;
            } else if (a == QLatin1String("--url") && i + 1 < args.size()) {
                startUrl = args.at(++i);
            } else if (a == QLatin1String("--record-from") && i + 1 < args.size()) {
                // (Recorders record from this WAV instead of a device; --record-speed: faster)
                AudioRecorder::setTestInput(QFileInfo(args.at(++i)).absoluteFilePath());
            } else if (a == QLatin1String("--record-speed") && i + 1 < args.size()) {
                AudioRecorder::setTestInput(AudioRecorder::testInput(), args.at(++i).toDouble());
            } else if (a == QLatin1String("--no-start")) {
                testStart = false;
            } else if (a == QLatin1String("--at-login")) {
                // (App.atLogin: as the session's autostart starts it)
            } else if (a == QLatin1String("-o") && i + 1 < args.size()) {
                outPath = args.at(++i);
            } else if (projectPath.isEmpty()) {
                projectPath = a;
            } else {
                formName = a;
            }
        }
        if (projectPath.isEmpty()) {
            say(QStringLiteral("usage: win95apprun [--check | --build -o FILE | --qml | --shot -o FILE.png | --eval SCRIPT.js | --test SCRIPT.js [--data DIR] [--timeout S] [--no-start] | --test-all] [--record-from WAV [--record-speed N]] [--url ADDRESS] PROJECT.w95proj"));
            return 2;
        }
        QString error;
        const QJsonObject project = readProject(projectPath, &error);
        if (project.isEmpty()) {
            say(error);
            return 1;
        }
        const QString projectDir = QFileInfo(projectPath).absolutePath();
        dataDir = projectDir;

        if (mode == QLatin1String("test-all"))
            return runAllTests(QFileInfo(projectPath).absoluteFilePath(), project, timeoutGiven ? testTimeout : 60, onlyTest);
        if (mode == QLatin1String("qml")) {
            const QJsonArray forms = project.value(QLatin1String("forms")).toArray();
            for (const QJsonValue &f : forms) {
                const QJsonObject form = f.toObject();
                if (formName.isEmpty() || form.value(QLatin1String("name")).toString() == formName)
                    QTextStream(stdout) << AppCompiler::formQml(form, project, projectDir);
            }
            return 0;
        }

        QStringList problems;
        compiled = AppCompiler::compile(project, projectDir, &problems, HelpPages::folder(projectPath));
        if (mode == QLatin1String("check") || mode == QLatin1String("build")) {
            // the forms' code too: each one has to compile as QML
            QQmlEngine engine;
            engine.addImportPath(QStringLiteral("qrc:/qt/qml"));
            engine.setOutputWarningsToStandardError(false);
            AppDatabase db;
            AppRuntime runtime(compiled, &engine, &db);
            engine.rootContext()->setContextProperty(QStringLiteral("App"), &runtime);
            engine.rootContext()->setContextProperty(QStringLiteral("Db"), &db);
            problems += runtime.check();
            for (const QString &p : std::as_const(problems))
                QTextStream(stdout) << p << '\n';
            if (!problems.isEmpty())
                return 1;
            if (mode == QLatin1String("check"))
                return 0;
            if (outPath.isEmpty()) {
                say(QStringLiteral("--build needs -o FILE"));
                return 2;
            }
            if (!AppCompiler::writeProgram(QCoreApplication::applicationFilePath(), compiled, outPath, &error)) {
                say(error);
                return 1;
            }
            return 0;
        }
        if (mode == QLatin1String("eval")) {
            const QString appName = compiled.value(QLatin1String("app")).toObject().value(QLatin1String("name")).toString();
            loadSecrets(compiled, appName.isEmpty() ? QFileInfo(projectPath).baseName() : appName, nullptr, QString(), true);
            AppDatabase db;
            if (!openDatabase(db, compiled, dataDir, &error, true)) {
                say(error);
                return 1;
            }
            QFile file(script);
            if (!file.open(QIODevice::ReadOnly)) {
                say(QStringLiteral("%1 can't be read").arg(script));
                return 1;
            }
            QQmlEngine engine;
            TestHelper helper;
            helper.db = &db;
            db.setEngine(&engine);
            AppRuntime runtime(compiled, &engine, &db);
            engine.globalObject().setProperty(QStringLiteral("App"), engine.newQObject(&runtime));
            QQmlEngine::setObjectOwnership(&runtime, QQmlEngine::CppOwnership);
            engine.globalObject().setProperty(QStringLiteral("Db"), engine.newQObject(&db));
            engine.globalObject().setProperty(QStringLiteral("Test"), engine.newQObject(&helper));
            QQmlEngine::setObjectOwnership(&db, QQmlEngine::CppOwnership);
            QQmlEngine::setObjectOwnership(&helper, QQmlEngine::CppOwnership);
            const QJSValue result = engine.evaluate(QString::fromUtf8(file.readAll()), script);
            if (result.isError()) {
                say(QStringLiteral("%1:%2: %3").arg(script).arg(result.property(QStringLiteral("lineNumber")).toInt()).arg(result.toString()));
                return 1;
            }
            if (helper.held) {
                QTimer::singleShot(helper.holdSeconds * 1000, &app, [&]() {
                    say(QStringLiteral("%1: Test.done() didn't come (%2 s)").arg(script).arg(helper.holdSeconds));
                    app.exit(1);
                });
                return app.exec();
            }
            return 0;
        }
        if (mode == QLatin1String("test")) {
            if (!problems.isEmpty()) {
                for (const QString &p : std::as_const(problems))
                    QTextStream(stdout) << "[error] " << p << '\n';
                return 1;
            }
            testScript = script;
            if (!testData.isEmpty())
                dataDir = testData;
        }
        if (mode == QLatin1String("shot")) {
            if (outPath.isEmpty()) {
                say(QStringLiteral("--shot needs -o FILE.png"));
                return 2;
            }
            // (what's wrong is said, and the form drawn as far as it goes)
            for (const QString &p : std::as_const(problems))
                say(p);
            shotForm = formName;
            shotPath = outPath;
        } else if (!problems.isEmpty()) {
            for (const QString &p : std::as_const(problems))
                say(p);
            return 1;
        }
    }

    // --- run the app ----------------------------------------------------------
    const QJsonObject info = compiled.value(QLatin1String("app")).toObject();
    QString name = info.value(QLatin1String("name")).toString();
    if (name.isEmpty())
        name = program ? QFileInfo(QCoreApplication::applicationFilePath()).baseName() : QFileInfo(projectPath).baseName();
    app.setApplicationName(name);
    app.setApplicationDisplayName(QString());
    app.setDesktopFileName(name);
    if (program) {
        dataDir = qEnvironmentVariable("W95APP_DATA_DIR");
        if (dataDir.isEmpty())
            dataDir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QLatin1Char('/') + name;
    }

    // a program with an address of its own is one program: another start
    // gives the one running the address, and ends
    AppRuntime *running = nullptr;
    QStringList early; // (addresses sent before the app is there)
    AppUrlService urlService([&running, &early](const QString &url) {
        if (running)
            running->receiveUrl(url);
        else
            early << url;
    });
    if (testScript.isEmpty() && shotPath.isEmpty() && !info.value(QLatin1String("urlScheme")).toString().isEmpty()
        && !AppUrlService::claim(name, startUrl, &urlService))
        return 0;

    // the project's key, for its AI Chats (Project > Properties)
    AiClient::setProjectKey(compiled.value(QLatin1String("ai")).toObject().value(QLatin1String("apiKey")).toString());

    // The Studio's breakpoints (a project it runs, never a finished program): Qt's
    // JavaScript debugger, before there's an engine; it waits for the Studio.
    DebugTurn *debugTurn = nullptr;
    const QString debugAt = qEnvironmentVariable("W95APP_DEBUG");
    if (!debugAt.isEmpty() && !projectPath.isEmpty() && testScript.isEmpty() && shotPath.isEmpty()) {
        qunsetenv("W95APP_DEBUG"); // (not for what it starts)
        // Only the forms' code is debugged: the elements' own stays the compiled one
        // it always is (faster; from its source, a method can't be named print).
        qputenv("QML_FORCE_DISK_CACHE", "1");
        QQmlDebuggingEnabler::enableDebugging(false);
        QQmlDebuggingEnabler::setServices({ QStringLiteral("V8Debugger") });
        if (QQmlDebuggingEnabler::connectToLocalDebugger(debugAt, QQmlDebuggingEnabler::WaitForClient))
            app.installEventFilter(debugTurn = new DebugTurn(&app));
        else
            say(QStringLiteral("Breakpoints don't work here: Qt's debugger isn't installed (the package qt6-qmltooling-plugins)."));
    }

    QQmlEngine engine;
    engine.addImportPath(QStringLiteral("qrc:/qt/qml")); // Qt 6.4 doesn't search it by default
    engine.addImageProvider(QStringLiteral("app"), new AppImages(compiled.value(QLatin1String("assets")).toObject()));
    // its keys (${secret:...}): from the keyring, or asked for the first time it runs
    if (!loadSecrets(compiled, name, testScript.isEmpty() && shotPath.isEmpty() ? &engine : nullptr,
                     info.value(QLatin1String("title")).toString().isEmpty() ? name : info.value(QLatin1String("title")).toString()))
        return 0;
    AppDatabase db;
    AppRuntime runtime(compiled, &engine, &db);
    engine.rootContext()->setContextProperty(QStringLiteral("App"), &runtime);
    engine.rootContext()->setContextProperty(QStringLiteral("Db"), &db);
    if (debugTurn)
        engine.rootContext()->setContextProperty(QStringLiteral("_w95debug"), debugTurn);
    // the address it started with, and any sent since: for App.onUrl
    runtime.setStartUrl(startUrl);
    running = &runtime;
    if (!startUrl.isEmpty())
        runtime.receiveUrl(startUrl);
    for (const QString &u : std::as_const(early))
        runtime.receiveUrl(u);
    // what goes wrong in the app's code, by form, event and the event's own line
    engine.setOutputWarningsToStandardError(false);
    QObject::connect(&engine, &QQmlEngine::warnings, &runtime, [&runtime](const QList<QQmlError> &warnings) {
        for (const QQmlError &w : warnings)
            say(runtime.located(w.toString()));
    });

    QString error;
    if (!testScript.isEmpty()) {
        // --- a test run ------------------------------------------------------
        QFile file(testScript);
        if (!file.open(QIODevice::ReadOnly)) {
            say(QStringLiteral("%1 can't be read").arg(testScript));
            return 2;
        }
        runtime.setTesting(true);
        AudioRecorder::setTesting(true);
        // (a test's secrets: kept and forgotten in the run, the person's keyring left as it is)
        if (qEnvironmentVariableIsEmpty("W95APP_SECRETS_FILE"))
            AppSecrets::instance()->setInMemory(true);
        TestDriver driver;
        driver.clock.start();
        driver.engine = &engine;
        // (the test's own folder: Test.folder, Test.makeSide's files)
        QTemporaryDir testDir(QDir::tempPath() + QStringLiteral("/w95test-") + QFileInfo(testScript).completeBaseName() + QStringLiteral("-XXXXXX"));
        testDir.setAutoRemove(false);
        driver.folder = testDir.isValid() ? QFileInfo(testDir.path()).canonicalFilePath() : QString();
        AppSystem::setTestFolder(driver.folder);
        // everything the app says, in order: console.log, warnings, mistakes in its code
        static TestDriver *current = &driver;
        qInstallMessageHandler([](QtMsgType type, const QMessageLogContext &context, const QString &msg) {
            // (Qt's own chatter: FFmpeg's decoders and the like)
            if (context.category && qstrncmp(context.category, "qt.", 3) == 0)
                return;
            if (type == QtDebugMsg || type == QtInfoMsg)
                TestDriver::line(QStringLiteral("[app] ") + msg);
            else
                current->error(msg);
        });
        QObject::disconnect(&engine, &QQmlEngine::warnings, nullptr, nullptr);
        QObject::connect(&engine, &QQmlEngine::warnings, &driver, [&runtime, &driver](const QList<QQmlError> &warnings) {
            for (const QQmlError &w : warnings)
                driver.error(runtime.located(w.toString()));
        });
        QObject::connect(&runtime, &AppRuntime::testSaid, &driver, [](const QString &what) { TestDriver::line(what); });
        int status = 0;
        driver.finish = [&]() {
            driver.finished = true;
            const double secs = driver.clock.elapsed() / 1000.0;
            TestDriver::line(QStringLiteral("Finished in %1 s: %2 passed, %3 failed, %4 %5.")
                                 .arg(secs, 0, 'f', 1).arg(driver.passed).arg(driver.failed).arg(driver.errors)
                                 .arg(driver.errors == 1 ? QStringLiteral("error") : QStringLiteral("errors")));
            status = driver.failed || driver.errors ? 1 : 0;
            if (!driver.folder.isEmpty()) {
                if (status == 0 && qEnvironmentVariableIsEmpty("W95APP_KEEP_TEST_FOLDER"))
                    QDir(driver.folder).removeRecursively();
                else
                    TestDriver::line(QStringLiteral("Test.folder kept: %1").arg(driver.folder));
            }
            app.exit(status);
        };
        QTimer::singleShot(int(qMax(1.0, testTimeout) * 1000), &driver, [&]() {
            if (driver.finished)
                return;
            driver.error(QStringLiteral("it timed out after %1 s (a Test.wait still waiting: Test.done() ends it)").arg(testTimeout));
            driver.finish();
        });
        if (!openDatabase(db, compiled, dataDir, &error)) {
            TestDriver::line(QStringLiteral("[error] ") + error);
            return 1;
        }
        engine.rootContext()->setContextProperty(QStringLiteral("TestDriver"), &driver);
        const QString startForm = info.value(QLatin1String("startForm")).toString();
        if (testStart) {
            if (!runtime.openForm(startForm)) {
                TestDriver::line(QStringLiteral("[error] the start form %1 didn't open").arg(startForm));
                return 1;
            }
            TestDriver::line(QStringLiteral("Test run: %1 open").arg(startForm));
        } else {
            TestDriver::line(QStringLiteral("Test run: no form open yet"));
        }
        // the script, inside a QML object so App, Db and the forms are in reach
        const QString prelude = QString::fromUtf8(testPrelude);
        TestDriver::kPreludeLines = int(prelude.count(QLatin1Char('\n'))) + 3;
        const QString qml = QStringLiteral("import QtQuick\nQtObject {\nfunction run() {\n") + prelude
                          + QString::fromUtf8(file.readAll()) + QStringLiteral("\n}\n}\n");
        QQmlComponent component(&engine);
        component.setData(qml.toUtf8(), QUrl(QStringLiteral("file:///test.qml")));
        QObject *runner = component.create(engine.rootContext());
        if (!runner) {
            for (const QQmlError &e : component.errors())
                driver.error(QStringLiteral("test script, line %1: %2").arg(e.line() - TestDriver::kPreludeLines).arg(e.description()));
            driver.finish();
            return status;
        }
        // (after the forms' load code has run)
        QTimer::singleShot(100, &driver, [&]() {
            QJSValue fn = engine.toScriptValue(runner).property(QStringLiteral("run"));
            const QJSValue r = fn.callWithInstance(engine.toScriptValue(runner));
            if (r.isError())
                driver.error(QStringLiteral("test script, line %1: %2").arg(TestDriver::scriptLine(r)).arg(r.toString()));
            driver.settle();
        });
        app.exec();
        qInstallMessageHandler(nullptr);
        return status;
    }
    if (!shotPath.isEmpty()) {
        // one form, drawn off the screen once its load code has run; its
        // records too if the database opens (it's the project's own)
        if (!openDatabase(db, compiled, dataDir, &error))
            say(error);
        if (shotForm.isEmpty())
            shotForm = info.value(QLatin1String("startForm")).toString();
        auto *window = qobject_cast<QQuickWindow *>(runtime.openForm(shotForm));
        if (!window) {
            // (openForm has said why)
            say(QStringLiteral("The form %1 didn't open.").arg(shotForm));
            return 1;
        }
        for (const QString &p : std::as_const(shotPages)) {
            const QString tabs = p.section(QLatin1Char('='), 0, 0), page = p.section(QLatin1Char('='), 1);
            QObject *found = window->findChild<QObject *>(tabs);
            const QStringList titles = found ? found->property("pages").toStringList() : QStringList();
            bool isNumber = false;
            int number = int(titles.indexOf(page));
            if (number < 0)
                number = page.toInt(&isNumber);
            if (number < 0 || number >= titles.size() || (page != titles.at(number) && !isNumber)) {
                say(QStringLiteral("There's no page %1 on %2.").arg(page, tabs));
                return 1;
            }
            found->setProperty("currentPage", number);
        }
        int status = 1;
        QTimer::singleShot(700, &app, [&]() {
            const QImage image = window->grabWindow();
            if (image.isNull())
                say(QStringLiteral("The form couldn't be drawn."));
            else if (!image.save(shotPath, "PNG"))
                say(QStringLiteral("%1 can't be written.").arg(shotPath));
            else
                status = 0;
            app.exit(status);
        });
        app.exec();
        return status;
    }
    // the database file the person chose (Db.open(path)), kept outside the database:
    // a made program's, and the Studio's runs of the project apart
    {
        const QString keep = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1Char('/') + name
                           + (program ? QStringLiteral("/database.json") : QStringLiteral("/database-studio-run.json"));
        db.setRememberFile(keep);
        const QString chosen = AppDatabase::rememberedFile(keep);
        if (!chosen.isEmpty()) {
            if (QFileInfo::exists(chosen))
                db.setStartFile(chosen);
            else
                db.setMissingDatabaseFile(chosen);
        }
    }
    if (!openDatabase(db, compiled, dataDir, &error) || !runtime.start(&error)) {
        say(error);
        runtime.msgBox(error, runtime.title(), QStringLiteral("error"));
        // (the message box is the only window: closing it ends the program)
        app.exec();
        return 1;
    }
    return app.exec();
}

#include "main.moc"
