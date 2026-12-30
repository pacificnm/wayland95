#pragma once

#include <QHash>
#include <QJSValue>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QQueue>
#include <QVariantMap>

class AppDatabase;
class QMediaPlayer;
class QTimer;

// A running app: `App` in its code.
//
//   App.openForm("Orders", { customer: 3 })   open a form (the form sees args)
//   App.showForm("Orders")                     the open one to the front, or open it
//   App.form("Orders")                         an open one (or null)
//   App.msgBox("Saved.")                       App.msgBox(text, title, icon, buttons, callback)
//   App.asset("song.mp3")                      a file put inside the program, as a file:// URL
//   App.quit()
//   App.secret("shop_key")                     a ${secret:...}'s value (the keyring's); setSecret, forgetSecret
//   App.http.get(url, options).then(function (r) {})   any web address (apphttp.h)
//   App.ai.ask(prompt, { schema }).then(function (r) {})  a question for Claude (appai.h)
//   App.notify(title, text, options, fn), App.tray.show(options, fn), App.onUrl(fn)   (appdesktop.h)
//   App.name, App.title, App.version, App.formNames
//
// Files and folders on the computer:
//
//   App.chooseFile(options, function (path) {})       the Open box ("" if cancelled)
//   App.chooseFiles(options, function (paths) {})     several at once ([] if cancelled)
//   App.chooseFolder(options, function (path) {})     Select Folder
//   App.chooseSaveFile(options, function (path) {})   Save As (asks before replacing)
//       options: { title, folder, name, filters: ["Music (*.mp3 *.flac)", "All Files (*.*)"], suffix }
//   App.listFiles(folder, "*.mp3 *.flac", recursive)  the files' paths, in order
//   App.listFolders(folder)                           the folders in it: [{ name, path }]
//   App.fileInfo(path)                                 { exists, isFile, isDir, path, name, baseName, suffix, folder, size, modified }
//   App.readTags(path, function (tags) {})            a sound's or video's own title, artist,
//                                                     album, cover art... (without playing it)
//   App.writeTags(mp3, tags, options, fn)              an MP3's ID3v2.3 tags, its cover too (appfiles.h)
//   App.downloadFile(url, path, options, fn)           a web address saved to a file (appfiles.h)
//   App.image.fit(src, out, options, fn)               a picture made to fit (500 x 500, under 200 KB)
//   App.removeFile(path)                               one file deleted, only in home, the app's folder
//                                                     or on a mounted removable drive
//   App.removeEmptyFolders(path)                       the empty folders under it removed
//   App.writeTextFile(path, text, options)             a small text file (a playlist), safely (appfiles.h)
//   App.readTextFile(path)                             { ok, error, text }
//   App.drives                                         removable drives: list, watch, mount, eject,
//                                                     format, copyFiles (appdrives.h)
//   App.cd                                             music CDs: drives, watch, read, rip, eject (appcd.h)
//   App.tabs                                           Guitar Pro and MusicXML files: what's in one,
//                                                     or in many in turn (apptabs.h)
//   App.showHelp()  App.showHelp("paying-a-bill")      the app's help (Project window > Help)
//                                                     in the Markdown Reader; false if it has none
//   App.hasHelp  App.helpPages()                       whether it has help; [{ file, title }]
class AppRuntime : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString title READ title CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QStringList formNames READ formNames CONSTANT)
    // a test run (win95apprun --test): message and file boxes are answered
    // by the test, said as they come; MediaPlayers are muted
    Q_PROPERTY(bool testing READ testing CONSTANT)
    // App.http: requests of any web address (apphttp.h)
    Q_PROPERTY(QJSValue http READ http CONSTANT)
    // App.atLogin: started as the computer's user signed in (its installer's Start
    // When Signing In, or App.startAtLogin); App.startAtLogin: whether it is (and set it)
    Q_PROPERTY(bool atLogin READ atLogin CONSTANT)
    Q_PROPERTY(bool startAtLogin READ startAtLogin WRITE setStartAtLogin)
    // App.updateUrl: where its newer versions are said (the installer's Updates From)
    Q_PROPERTY(QString updateUrl READ updateUrl CONSTANT)
    // App.clipboard: the clipboard's text (and set it)
    Q_PROPERTY(QString clipboard READ clipboard WRITE setClipboard)
    // App.ws: WebSockets (applive.h)
    Q_PROPERTY(QJSValue ws READ ws CONSTANT)
    // App.ai: a question for Claude, its answer as text or fitting a schema (appai.h)
    Q_PROPERTY(QObject *ai READ ai CONSTANT)
    // App.calendar: the desktop's Calendar (appcalendar.h)
    Q_PROPERTY(QObject *calendar READ calendar CONSTANT)
    // App.tray: an icon in the taskbar's tray (appdesktop.h)
    Q_PROPERTY(QObject *tray READ tray CONSTANT)
    // App.system: libraries, sound devices, drives, disk room, for a System Check (appsystem.h)
    Q_PROPERTY(QObject *system READ system CONSTANT)
    // App.audio: sound files: analyze a recorded side for its gaps (appaudiotools.h)
    Q_PROPERTY(QObject *audio READ audio CONSTANT)
    // App.image: pictures: App.image.fit(src, out, options, fn) (appfiles.h)
    // App.drives: removable drives: list, watch, mount, unmount, eject, format, copyFiles (appdrives.h)
    Q_PROPERTY(QObject *drives READ drives CONSTANT)
    // App.cd: music CDs: drives, watch, read, rip, cancel, eject (appcd.h)
    Q_PROPERTY(QObject *cd READ cd CONSTANT)
    // App.tabs: Guitar Pro and MusicXML files: readInfo, readInfoMany (apptabs.h)
    Q_PROPERTY(QObject *tabs READ tabs CONSTANT)
    Q_PROPERTY(QObject *image READ image CONSTANT)
    // the project's Shared Code: its functions and properties, which forms'
    // code also has by name (null if there's none)
    Q_PROPERTY(QObject *shared READ shared CONSTANT)
    // the web address of the app's own it was started with ("" if none)
    Q_PROPERTY(QString url READ url CONSTANT)
    // it has help pages (the project's NAME.help/), for App.showHelp() and F1
    Q_PROPERTY(bool hasHelp READ hasHelp CONSTANT)

public:
    AppRuntime(const QJsonObject &compiled, QQmlEngine *engine, AppDatabase *db, QObject *parent = nullptr);

    QString name() const;
    QString title() const;
    QString version() const;
    QStringList formNames() const;
    bool testing() const { return m_testing; }
    QJSValue http();
    QJSValue ws();
    QString clipboard() const;
    bool atLogin() const;
    bool startAtLogin() const;
    void setStartAtLogin(bool on);
    QString updateUrl() const;
    // App.checkForUpdate(function (r) { }) (and a Promise): the JSON at updateUrl,
    // { "version": "1.3", "url": "https://.../app_1.3.deb", "notes": "..." }, against
    // App.version -> { ok, newer, version, current, url, notes, error }
    Q_INVOKABLE QJSValue checkForUpdate(const QJSValue &a = QJSValue(), const QJSValue &b = QJSValue());
    // (once a day, a while after it starts: a notification when there's a newer one)
    void checkForUpdatesNow();
    void setClipboard(const QString &text);
    QObject *ai();
    QObject *calendar();
    QObject *tray();
    QObject *system();
    QObject *audio();
    QObject *image();
    QObject *shared();
    QObject *drives();
    QObject *cd();
    QObject *tabs();
    QString url() const { return m_startUrl; }
    bool hasHelp() const;
    // its help in the Markdown Reader: a page ("" the first, index.md); false if there's none
    Q_INVOKABLE bool showHelp(const QString &page = QString());
    Q_INVOKABLE QVariantList helpPages() const;
    // (a test's) the pages showHelp showed
    Q_INVOKABLE QStringList testHelpShown() const { return m_helpShown; }
    // (the runner) the address it was started with; one sent later by another start
    void setStartUrl(const QString &url) { m_startUrl = url; }
    void setTesting(bool on) { m_testing = on; }
    // (a test's) the next message box's answer (a button's index or text),
    // the next file box's (paths; [] cancels it)
    Q_INVOKABLE void testAnswer(const QVariant &answer) { m_answers.enqueue(answer); }
    Q_INVOKABLE void testChoose(const QVariant &paths) { m_chosen.enqueue(paths); }
    Q_INVOKABLE QStringList testMessages() const { return m_messages; }

    Q_INVOKABLE QObject *openForm(const QString &name, const QVariantMap &args = QVariantMap());
    Q_INVOKABLE QObject *showForm(const QString &name, const QVariantMap &args = QVariantMap());
    Q_INVOKABLE QObject *form(const QString &name) const;
    Q_INVOKABLE void msgBox(const QString &text, const QString &title = QString(),
                            const QString &icon = QStringLiteral("info"),
                            const QStringList &buttons = { QStringLiteral("OK") },
                            const QJSValue &callback = QJSValue(), QObject *owner = nullptr);
    Q_INVOKABLE void quit();
    // ${secret:NAME}'s value ("" if it isn't set); keep one in the keyring
    // (fn(ok, error)); forget one (the next run asks again)
    Q_INVOKABLE QString secret(const QString &name) const;
    Q_INVOKABLE void setSecret(const QString &name, const QString &value, const QJSValue &callback = QJSValue());
    Q_INVOKABLE void forgetSecret(const QString &name);
    // a notification: options { actions: ["Open"], icon, urgent, seconds };
    // fn(action): the action's text, "" for the notification, null if closed
    Q_INVOKABLE int notify(const QString &title, const QString &text = QString(), const QJSValue &options = QJSValue(),
                           const QJSValue &callback = QJSValue());
    // fn(url) for each web address of the app's own that's opened (the one it
    // started with too); receiveUrl gives it one, as if it had been opened
    Q_INVOKABLE void onUrl(const QJSValue &callback);
    Q_INVOKABLE void receiveUrl(const QString &url);
    // (a test's) the last notification's action ("" the notification, null closed)
    Q_INVOKABLE void testNotificationAction(const QJSValue &action);
    // (a test's) answers for an API's requests ("" for App.http's), instead of
    // its server: "GET /products/*", the data, { status, headers, delay };
    // what was asked of them: [{ source, method, path, query, body }]
    Q_INVOKABLE void testMock(const QString &source, const QString &request, const QJSValue &data,
                              const QJSValue &options = QJSValue());
    Q_INVOKABLE QVariantList testMockCalls() const;
    Q_INVOKABLE void testClearMocks();
    // a file the compiler put inside the app (a sound, a video), unpacked
    // to the program's cache the first time: its file:// URL ("" if there's none)
    Q_INVOKABLE QString asset(const QString &name);
    // (AppForm, as its window closes)
    Q_INVOKABLE void formClosed(QObject *form);

    // the Win95 Open, Save As and Select Folder boxes, in a window of their
    // own; the answer goes to the callback. They return the box's window.
    Q_INVOKABLE QObject *chooseFile(const QVariantMap &options = QVariantMap(), const QJSValue &callback = QJSValue());
    Q_INVOKABLE QObject *chooseFiles(const QVariantMap &options = QVariantMap(), const QJSValue &callback = QJSValue());
    Q_INVOKABLE QObject *chooseFolder(const QVariantMap &options = QVariantMap(), const QJSValue &callback = QJSValue());
    Q_INVOKABLE QObject *chooseSaveFile(const QVariantMap &options = QVariantMap(), const QJSValue &callback = QJSValue());
    // the files in a folder whose names match (a pattern or several: "*.mp3 *.flac",
    // or a list), in its folders too with recursive; sorted the way people
    // count ("2" before "10"); at most 20000
    Q_INVOKABLE QVariantList listFolders(const QString &folder) const;
    Q_INVOKABLE QStringList listFiles(const QString &folder, const QJSValue &patterns = QJSValue(),
                                      bool recursive = false) const;
    Q_INVOKABLE QVariantMap fileInfo(const QString &path) const;
    // a media file's tags, read one file at a time (a list of paths waits its turn)
    Q_INVOKABLE void readTags(const QString &path, const QJSValue &callback);
    // an MP3's tags written (appfiles.h): (mp3, tags, fn) or (mp3, tags, options, fn), and a Promise
    Q_INVOKABLE QJSValue writeTags(const QString &mp3, const QJSValue &tags, const QJSValue &options = QJSValue(),
                                   const QJSValue &done = QJSValue());
    // a web address saved to a file: (url, path, fn) or (url, path, options, fn), and a Promise
    Q_INVOKABLE QJSValue downloadFile(const QString &url, const QString &path, const QJSValue &options = QJSValue(),
                                      const QJSValue &done = QJSValue());
    // one file deleted: { ok, error }
    Q_INVOKABLE QVariantMap removeFile(const QString &path);
    // the empty folders under path removed: { ok, error, removed }
    Q_INVOKABLE QVariantMap removeEmptyFolders(const QString &path);
    // a text file written safely (a .part renamed): { ok, error, path, bytes }; read: { ok, error, text }
    Q_INVOKABLE QVariantMap writeTextFile(const QString &path, const QString &text, const QVariantMap &options = QVariantMap());
    Q_INVOKABLE QVariantMap readTextFile(const QString &path, const QVariantMap &options = QVariantMap());

    // each form's QML compiled: what's wrong, as "Form1, button1.clicked,
    // line 2: ..." (empty if all of them are fine)
    QStringList check();
    // a message naming a line of a form's QML, with the event's name and
    // its own line number instead
    QString located(const QString &message) const;
    // open the startup form; false (and why) if it can't be
    bool start(QString *error);

signals:
    // (a test run's) a message box or a file box, as it was answered
    void testSaid(const QString &what);

private:
    QQmlComponent *component(const QString &name);
    QString describe(const QString &form, int line) const;
    QObject *choose(const QString &mode, bool multiple, const QVariantMap &options, const QJSValue &callback);
    void nextTags();
    void tagsDone(const QVariantMap &tags);

    class AppHttp *m_http = nullptr;
    class AppCalendar *m_calendar = nullptr;
    class AppAi *m_ai = nullptr;
    class AppTray *m_tray = nullptr;
    class AppSystem *m_system = nullptr;
    class AppAudioTools *m_audio = nullptr;
    class AppFiles *m_files = nullptr;
    class AppFiles *files();
    class AppDrives *m_drives = nullptr;
    class AppCd *m_cd = nullptr;
    class AppTabs *m_tabs = nullptr;
    // where removeFile and writeTextFile may write besides home: the app's data
    // folder, its database's, the removable drives
    QStringList writableFolders();
    class AppNotifier *m_notifier = nullptr;
    QString m_startUrl;
    QJSValue m_urlCallback;
    QStringList m_urls; // (before there's a function for them)
    QJsonObject m_compiled;
    QQmlEngine *m_engine;
    AppDatabase *m_db;
    QHash<QString, QQmlComponent *> m_components;
    QQmlContext *formContext(); // what forms are made in: the Shared Code's names, under their own
    QQmlContext *m_formContext = nullptr;
    QObject *m_shared = nullptr;
    QList<QPointer<QObject>> m_open;
    QPointer<QQmlComponent> m_fileWindow;
    bool m_testing = false;
    QQueue<QVariant> m_answers, m_chosen;
    QStringList m_helpShown;
    QStringList m_messages;
    // readTags: what's waiting, and the player that reads one at a time
    struct TagRequest { QString path; QJSValue callback; };
    QQueue<TagRequest> m_tagQueue;
    QMediaPlayer *m_tagPlayer = nullptr;
    QTimer *m_tagTimeout = nullptr;
    bool m_tagBusy = false;
};

// (a file box's answer on its way to the callback)
class AppChooseReply : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    QJSValue callback;
    bool multiple = false;
    QPointer<QQmlEngine> engine;
public slots:
    void answered(bool ok, const QVariant &paths);
};

// (a message box's answer on its way to the callback)
class AppMsgBoxReply : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    QJSValue callback;
public slots:
    void finished(int index);
};

// image://app/<name>: the pictures compiled into the app
class AppImages : public QQuickImageProvider
{
public:
    explicit AppImages(const QJsonObject &assets);
    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    QJsonObject m_assets;
};
