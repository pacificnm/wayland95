#pragma once

#include <QDateTime>
#include <QObject>
#include <QProcess>
#include <QVariantList>
#include <QVariantMap>
#include <QtQmlIntegration/qqmlintegration.h>

// What Wayland Studio's QML needs from C++: project files, the element
// registry, and the runner (win95apprun) to check, run and make programs.
// `StudioTools` in QML.
class StudioTools : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(bool testing READ testing NOTIFY testingChanged)

public:
    explicit StudioTools(QObject *parent = nullptr);
    ~StudioTools() override;

    bool running() const { return m_run && m_run->state() != QProcess::NotRunning; }

    // elements.json, and one element type's properties (its own, then the
    // sets it takes, then the common ones)
    Q_INVOKABLE QVariantMap registry() const;
    Q_INVOKABLE QVariantList elementProps(const QString &type) const;
    // Wayland 95's icons, for the Icon chooser: [{ name, label }]
    Q_INVOKABLE QVariantList icons() const;
    Q_INVOKABLE QString elementNameProblem(const QString &name) const;
    Q_INVOKABLE QString formNameProblem(const QString &name) const;

    // a project with one empty form
    Q_INVOKABLE QVariantMap newProject() const;
    // { ok, error, project }
    Q_INVOKABLE QVariantMap loadProject(const QString &path) const;
    // "" or what went wrong
    Q_INVOKABLE QString saveProject(const QString &path, const QVariantMap &project) const;
    // the QML a form compiles to
    Q_INVOKABLE QString formQml(const QVariantMap &project, const QString &form, const QString &dir) const;

    Q_INVOKABLE QStringList fontFamilies() const;
    Q_INVOKABLE bool isColor(const QString &text) const;
    // `file` as it's kept in a project in `dir`: relative if it's inside
    Q_INVOKABLE QString projectRelative(const QString &dir, const QString &file) const;
    // a picture's URL for the canvas
    Q_INVOKABLE QString pictureUrl(const QString &dir, const QString &file) const;

    // the manual (docs/studio-manual, installed in share/wayland95/studio-manual):
    // `page` (index.md, building-an-app.md...) in the Markdown Editor's
    // Reading View; "" or what went wrong
    Q_INVOKABLE QString openManual(const QString &page = QStringLiteral("index.md")) const;
    // the manual's Book Club sample, copied to ~/Book Club (once): its
    // project's path ("" if it can't be)
    Q_INVOKABLE QString sampleProject() const;

    // the saved project through the runner: { ok, problems: [...] }
    Q_INVOKABLE QVariantMap check(const QString &projectPath) const;
    Q_INVOKABLE QVariantMap build(const QString &projectPath, const QString &programPath) const;
    // Make Installer: the program as a Debian package (.deb) that puts it
    // in Start > Programs. `options`: { name, title, version, folder (a
    // Start menu folder: installerFolders), description, publisher, email,
    // icon (a picture, project-relative) }. { ok, path, problems: [...] }
    Q_INVOKABLE QVariantMap makeInstaller(const QString &projectPath, const QVariantMap &options,
                                          const QString &debPath) const;
    // what Make Installer starts with: { publisher (your full name), arch }
    Q_INVOKABLE QVariantMap installerDefaults() const;
    // the Start menu folders an installed program can go in
    Q_INVOKABLE QStringList installerFolders() const;
    // what's wrong with these installer options ("" if nothing)
    Q_INVOKABLE QString installerProblem(const QVariantMap &options) const;
    // the package's name for a program name (jukebox_95 -> jukebox-95)
    Q_INVOKABLE QString packageName(const QString &programName) const;
    // start the project; its output arrives line by line
    // (debugAt: AppDebugger.listen's address, to pause it at breakpoints)
    Q_INVOKABLE bool run(const QString &projectPath, const QString &debugAt = QString());
    Q_INVOKABLE void stop();
    // before requestActivate, paused at a breakpoint: with the turn the app handed on
    Q_INVOKABLE void takeTurn();
    // Run > Run Tests: every test kept with the project (win95apprun --test-all),
    // what it says to output, then testsFinished; false if it can't start
    Q_INVOKABLE bool runTests(const QString &projectPath);
    bool testing() const;
    // the tests kept with a project: [{ name, file }]
    Q_INVOKABLE QVariantList tests(const QString &projectPath) const;

    // Claude's tools (win95studio-mcp): the command an MCP client starts
    // ("" if it isn't installed), whether Claude Code is, and adding the
    // server to it (claude mcp add, for all its projects): "" or what went wrong
    Q_INVOKABLE QString mcpServer() const;
    Q_INVOKABLE bool claudeCodeInstalled() const;
    Q_INVOKABLE QString addToClaudeCode() const;
    Q_INVOKABLE void copyText(const QString &text) const;
    // what Output and View > Network show, kept for the Assistant's
    // studio_output tool (panelogs.h); "" or why not
    Q_INVOKABLE QString savePanes(const QString &projectPath, const QStringList &outputLines,
                                  const QVariantList &networkEntries) const;
    // a new repository's .gitignore: these lines added to it (those it hasn't)
    Q_INVOKABLE bool ensureGitignore(const QString &folder, const QStringList &lines) const;
    // the Assistant's conversations, kept beside the project (assistantchats.h)
    Q_INVOKABLE QVariantList chats(const QString &projectPath) const;
    Q_INVOKABLE QVariantMap loadChat(const QString &projectPath, const QString &id) const;
    Q_INVOKABLE QString saveChat(const QString &projectPath, const QVariantMap &chat) const;
    Q_INVOKABLE bool removeChat(const QString &projectPath, const QString &id) const;
    Q_INVOKABLE QString chatsFolder(const QString &projectPath) const;
    // the app's help pages, kept beside the project (helppages.h)
    Q_INVOKABLE QVariantList helpPages(const QString &projectPath) const;
    Q_INVOKABLE QString helpFolder(const QString &projectPath) const;
    Q_INVOKABLE QString helpFileName(const QString &title) const;
    Q_INVOKABLE QString readHelpPage(const QString &projectPath, const QString &page) const;
    Q_INVOKABLE QString writeHelpPage(const QString &projectPath, const QString &page, const QString &markdown) const;
    Q_INVOKABLE bool removeHelpPage(const QString &projectPath, const QString &page) const;
    // the Files list: what's in the project's folder (projectfiles.h)
    Q_INVOKABLE QVariantList projectFiles(const QString &projectPath, const QString &dir = QString()) const;
    Q_INVOKABLE QString projectFilePath(const QString &projectPath, const QString &file) const;
    Q_INVOKABLE QString markdownName(const QString &title) const;
    Q_INVOKABLE QVariantMap newMarkdownFile(const QString &projectPath, const QString &dir, const QString &title,
                                            const QString &kind) const;
    Q_INVOKABLE QString newProjectFolder(const QString &projectPath, const QString &dir) const;
    Q_INVOKABLE QVariantMap renameProjectFile(const QString &projectPath, const QString &file, const QString &newName) const;
    Q_INVOKABLE QString removeProjectFile(const QString &projectPath, const QString &file) const;
    // a file in the Markdown Editor (reader: only to read, as the app shows it); "" or why not
    Q_INVOKABLE QString openMarkdown(const QString &file, bool reader = false, const QString &title = QString()) const;
    // a file in the Markdown Editor's Reading View (it can be edited there too); "" or why not
    Q_INVOKABLE QString readMarkdown(const QString &file) const;

    // watch the open project's file ("": none): projectFileChanged when
    // another program (win95studio-mcp, an editor) writes it
    Q_INVOKABLE void watchProject(const QString &path);

signals:
    void runningChanged();
    void testingChanged();
    // the tests ran: how many passed and failed
    void testsFinished(int passed, int failed);
    void output(const QString &line);
    // a request the running app made: { id, time, source, method, url, status, ms, attempts,
    // error, mocked, requestHeaders, requestBody, responseHeaders, responseBody } (secrets hidden)
    void network(const QVariantMap &entry);
    void finished(int exitCode);
    // the app, paused since, has nothing more to do now (AppDebugger.returned)
    void appIdle();
    void projectFileChanged();

private:
    void projectFileTouched();

    QString runner() const;
    QString manualDir() const;
    QString claudeCode() const;
    QVariantMap runTool(const QStringList &arguments) const;

    QProcess *m_run = nullptr;
    QProcess *m_tests = nullptr;
    QByteArray m_pending, m_turn;
    bool m_stopping = false; // End, not a crash
    class QFileSystemWatcher *m_watcher = nullptr;
    class QTimer *m_settle = nullptr;
    QString m_watched;
    QDateTime m_watchedTime;
    qint64 m_watchedSize = -1;
};
