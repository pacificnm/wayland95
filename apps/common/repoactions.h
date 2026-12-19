#pragma once

// Repositories' work on a clone, for any program: what's changed, commit,
// push, pull, fetch, branches, merge, history, a file's changes, a new
// repository, publishing it on GitHub and opening a pull request. It runs
// `git` and `gh` (never a shell), so it uses their settings and gh's sign-in;
// neither ever asks on a terminal: they fail and say why.
//
// Other programs reach it through the Repositories program, over D-Bus:
// org.wayland95.Repositories at /org/wayland95/Repositories on the session
// bus (win95repos owns it; D-Bus starts it, without a window, when it isn't
// running). Each method takes the folder (the clone or any folder in it) and
// answers with JSON, always { ok, error, ... }:
//
//   Status(s folder) -> s       { repo, root, branch, upstream, ahead, behind,
//                                 noCommits, detached, merging, slug, url,
//                                 files: [{ path, kind }] }   kind: new,
//                                 modified, deleted, renamed, conflict
//   Commit(s folder, s message, as files) -> s   { commit, branch } (files []: all)
//   Push(s folder) -> s          (a branch never pushed: to origin, followed)
//   Pull(s folder) -> s          (only when it lines up: --ff-only)
//   Fetch(s folder) -> s
//   Branches(s folder) -> s      { current, branches: [...], remote: [...] }
//   SwitchBranch(s folder, s name, b create) -> s
//   Merge(s folder, s branch) -> s     { conflicts: [...] } when it stopped
//   AbortMerge(s folder) -> s
//   History(s folder, i count) -> s    { commits: [{ hash, short, author, date, when, subject }] }
//   Diff(s folder, s file) -> s        { text }  (file: as Status names it)
//   ShowCommit(s folder, s hash) -> s  { text }
//   Init(s folder) -> s                a new repository there (branch main)
//   Publish(s folder, s name, b private, s description) -> s   { url, slug }
//   CreatePullRequest(s folder, s title, s body, s base) -> s  { url }
//   SetupGit() -> s              git signs in to GitHub with gh's sign-in
//   Show(s folder) -> b          Repositories' window, on that repository
//   signal Changed(s root)       after anything that changed a repository
//
// The QML singleton `Repos` (RepoClient below) calls them, or does the work
// itself when there's no session bus (a test run).

#include <QJSValue>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QtDBus/QDBusContext>
#include <QtQmlIntegration/qqmlintegration.h>
#include <functional>

class QJSEngine;
class QQmlEngine;

class RepoActions : public QObject
{
    Q_OBJECT

public:
    using Done = std::function<void(const QJsonObject &result)>;

    explicit RepoActions(QObject *parent = nullptr);
    int busy() const { return m_busy; }

    // the repository a folder is in ("" if none): walks up to the .git
    static QString rootOf(const QString &folder);

    void status(const QString &folder, const Done &done);
    void commit(const QString &folder, const QString &message, const QStringList &files, const Done &done);
    void push(const QString &folder, const Done &done);
    void pull(const QString &folder, const Done &done);
    void fetch(const QString &folder, const Done &done);
    void branches(const QString &folder, const Done &done);
    void switchBranch(const QString &folder, const QString &name, bool create, const Done &done);
    void merge(const QString &folder, const QString &branch, const Done &done);
    void abortMerge(const QString &folder, const Done &done);
    void history(const QString &folder, int count, const Done &done);
    void diff(const QString &folder, const QString &file, const Done &done);
    void showCommit(const QString &folder, const QString &hash, const Done &done);
    void init(const QString &folder, const Done &done);
    void publish(const QString &folder, const QString &name, bool isPrivate, const QString &description, const Done &done);
    void createPullRequest(const QString &folder, const QString &title, const QString &body, const QString &base,
                           const Done &done);
    void setupGit(const Done &done);

    // the same, by name with JSON arguments (D-Bus, the Studio's tools)
    void call(const QString &action, const QJsonObject &args, const Done &done);

signals:
    // a repository was changed (committed, pushed, pulled, merged...)
    void changed(const QString &root);
    void busyChanged();

private:
    using Ran = std::function<void(int code, const QString &out, const QString &err)>;
    void run(const QString &program, const QStringList &args, const QString &cwd, const Ran &ran,
             const QString &input = QString());
    // the repository's root, or done({ ok: false, error }) and ""
    QString needRoot(const QString &folder, const Done &done);
    void finishChange(const QString &root, const Done &done, QJsonObject result);

    int m_busy = 0;
};

// what the result of a failed git or gh run says, for a person
QString repoFailure(const QString &what, const QString &err);

// org.wayland95.Repositories (win95repos owns it)
class RepoDBusService : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.wayland95.Repositories")

public:
    RepoDBusService(RepoActions *actions, QObject *parent);
    // the window: Show(folder) asks for it (folder "" just shows it)
    std::function<bool(const QString &root)> show;

public Q_SLOTS:
    QString Status(const QString &folder);
    QString Commit(const QString &folder, const QString &message, const QStringList &files);
    QString Push(const QString &folder);
    QString Pull(const QString &folder);
    QString Fetch(const QString &folder);
    QString Branches(const QString &folder);
    QString SwitchBranch(const QString &folder, const QString &name, bool create);
    QString Merge(const QString &folder, const QString &branch);
    QString AbortMerge(const QString &folder);
    QString History(const QString &folder, int count);
    QString Diff(const QString &folder, const QString &file);
    QString ShowCommit(const QString &folder, const QString &hash);
    QString Init(const QString &folder);
    QString Publish(const QString &folder, const QString &name, bool isPrivate, const QString &description);
    QString CreatePullRequest(const QString &folder, const QString &title, const QString &body, const QString &base);
    QString SetupGit();
    bool Show(const QString &folder);

Q_SIGNALS:
    void Changed(const QString &root);

private:
    QString later(const QString &action, const QJsonObject &args);
    RepoActions *m_actions;
};

// Repos in QML: the calls above, each answered with a callback(result).
// Through Repositories over D-Bus when it's there (or D-Bus can start it),
// else done here.
class RepoClient : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Repos)
    QML_SINGLETON
    Q_PROPERTY(int busy READ busy NOTIFY busyChanged)

public:
    // (no default argument: QML would make its own rather than ask create())
    explicit RepoClient(QObject *parent);
    static RepoClient *create(QQmlEngine *, QJSEngine *engine);
    int busy() const { return m_busy; }

    // action: status, commit, push, pull, fetch, branches, switchBranch, merge,
    // abortMerge, history, diff, showCommit, init, publish, createPullRequest,
    // setupGit; args: { folder, message, files, name, create, branch, count,
    // file, hash, private, description, title, body, base }
    Q_INVOKABLE void call(const QString &action, const QJSValue &args, const QJSValue &callback);
    // Repositories' window on the folder's repository
    Q_INVOKABLE bool show(const QString &folder);
    // C++ (the Studio's tools)
    void request(const QString &action, const QJsonObject &args, const RepoActions::Done &done);
    // the same, waiting for it
    QJsonObject requestAndWait(const QString &action, const QJsonObject &args);

signals:
    void busyChanged();
    // a repository changed (by this program or another, through Repositories)
    void changed(const QString &root);

private slots:
    void remoteChanged(const QString &root);

private:
    bool useService();
    QJSEngine *m_engine = nullptr;
    RepoActions *m_local = nullptr;
    int m_busy = 0;
    bool m_watching = false;
};
