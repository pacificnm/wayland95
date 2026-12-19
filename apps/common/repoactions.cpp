#include "repoactions.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <memory>

namespace {

const QString Service = QStringLiteral("org.wayland95.Repositories");
const QString Path = QStringLiteral("/org/wayland95/Repositories");

QJsonObject failed(const QString &error)
{
    return { { QStringLiteral("ok"), false }, { QStringLiteral("error"), error } };
}

QJsonObject fine(QJsonObject r = {})
{
    r.insert(QStringLiteral("ok"), true);
    if (!r.contains(QStringLiteral("error")))
        r.insert(QStringLiteral("error"), QString());
    return r;
}

QString slugOf(const QString &url)
{
    static const QRegularExpression re(QStringLiteral(
        "^(?:https?://(?:[^@/]+@)?github\\.com/|git@github\\.com:|ssh://git@github\\.com/|git://github\\.com/)"
        "([A-Za-z0-9_.-]+)/([A-Za-z0-9_.-]+?)(?:\\.git)?/?$"));
    const QRegularExpressionMatch m = re.match(url.trimmed());
    return m.hasMatch() ? m.captured(1) + QLatin1Char('/') + m.captured(2) : QString();
}

QStringList lines(const QString &text)
{
    QStringList out;
    for (const QString &l : text.split(QLatin1Char('\n'))) {
        if (!l.trimmed().isEmpty())
            out << l;
    }
    return out;
}

QString lastLine(const QString &text)
{
    const QStringList l = lines(text);
    return l.isEmpty() ? QString() : l.last().trimmed();
}

QString plusLines(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    const QByteArray data = f.read(200000);
    if (data.contains('\0'))
        return QStringLiteral("(not text)");
    QStringList out;
    for (const QString &l : QString::fromUtf8(data).split(QLatin1Char('\n')))
        out << QLatin1Char('+') + l;
    return out.join(QLatin1Char('\n'));
}

} // namespace

QString repoFailure(const QString &what, const QString &errIn)
{
    const QString err = errIn.trimmed();
    if (err.contains(QRegularExpression(QStringLiteral("tell me who you are|user\\.email|user\\.name"), QRegularExpression::CaseInsensitiveOption)))
        return QStringLiteral("git doesn't know your name and email yet, which every commit records. Set them in a terminal:\n\n"
                              "git config --global user.name \"Your Name\"\ngit config --global user.email you@example.com");
    if (err.contains(QRegularExpression(QStringLiteral("could not read Username|terminal prompts disabled|Authentication failed|Permission denied"),
                                        QRegularExpression::CaseInsensitiveOption)))
        return QStringLiteral("git couldn't sign in to GitHub. Let git use your GitHub sign-in (from gh), then %1 again.").arg(what.toLower());
    if (what == QLatin1String("Push") && err.contains(QRegularExpression(QStringLiteral("rejected|fetch first|non-fast-forward"))))
        return QStringLiteral("GitHub has commits this copy doesn't. Pull first, then push.");
    if (what == QLatin1String("Pull") && err.contains(QRegularExpression(QStringLiteral("Not possible to fast-forward|diverg"), QRegularExpression::CaseInsensitiveOption)))
        return QStringLiteral("This branch and the one on GitHub have both changed since they were last the same, so they "
                              "can't simply be lined up. Merge the one on GitHub into this one (origin/<branch>), then push.");
    if (err.contains(QLatin1String("would be overwritten")))
        return QStringLiteral("There are changes here that aren't committed, and it would overwrite them. Commit them first.\n\n") + err;
    QString t = err;
    t.remove(QRegularExpression(QStringLiteral("^(fatal|error): "), QRegularExpression::MultilineOption));
    return t.isEmpty() ? QStringLiteral("%1 didn't work.").arg(what) : t;
}

// ------------------------------------------------------------ RepoActions

RepoActions::RepoActions(QObject *parent) : QObject(parent) {}

QString RepoActions::rootOf(const QString &folder)
{
    if (folder.isEmpty())
        return {};
    QFileInfo fi(QDir::cleanPath(QDir::isAbsolutePath(folder) ? folder : QDir::current().absoluteFilePath(folder)));
    QDir dir(fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath());
    if (!dir.exists())
        return {};
    for (;;) {
        if (QFileInfo::exists(dir.absoluteFilePath(QStringLiteral(".git"))))
            return QFileInfo(dir.absolutePath()).canonicalFilePath();
        if (!dir.cdUp())
            return {};
    }
}

void RepoActions::run(const QString &program, const QStringList &args, const QString &cwd, const Ran &ran,
                      const QString &input)
{
    auto *p = new QProcess(this);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("GH_PROMPT_DISABLED"), QStringLiteral("1"));
    env.insert(QStringLiteral("GH_NO_UPDATE_NOTIFIER"), QStringLiteral("1"));
    env.insert(QStringLiteral("GH_SPINNER_DISABLED"), QStringLiteral("1"));
    env.insert(QStringLiteral("NO_COLOR"), QStringLiteral("1"));
    env.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
    env.insert(QStringLiteral("GIT_EDITOR"), QStringLiteral("true"));
    env.insert(QStringLiteral("GIT_PAGER"), QStringLiteral("cat"));
    env.insert(QStringLiteral("GH_PAGER"), QStringLiteral("cat"));
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
    env.insert(QStringLiteral("LANGUAGE"), QStringLiteral("C"));
    p->setProcessEnvironment(env);
    if (!cwd.isEmpty())
        p->setWorkingDirectory(cwd);
    ++m_busy;
    emit busyChanged();
    auto finished = std::make_shared<bool>(false);
    auto finish = [this, p, ran, finished](int code, const QString &err) {
        if (*finished)
            return;
        *finished = true;
        --m_busy;
        emit busyChanged();
        const QString out = QString::fromUtf8(p->readAllStandardOutput());
        const QString errText = err.isEmpty() ? QString::fromUtf8(p->readAllStandardError()) : err;
        p->deleteLater();
        ran(code, out, errText);
    };
    connect(p, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus status) {
        finish(status == QProcess::NormalExit ? code : -1, QString());
    });
    connect(p, &QProcess::errorOccurred, this, [finish, program](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(-2, QStringLiteral("'%1' isn't installed (or can't be run).").arg(program));
    });
    p->start(program, args);
    if (!input.isNull()) {
        p->write(input.toUtf8());
        p->closeWriteChannel();
    }
}

QString RepoActions::needRoot(const QString &folder, const Done &done)
{
    const QString root = rootOf(folder);
    if (root.isEmpty())
        done(failed(QFileInfo(folder).exists() || folder.isEmpty()
                        ? QStringLiteral("%1 isn't in a git repository.").arg(folder.isEmpty() ? QStringLiteral("(no folder)") : folder)
                        : QStringLiteral("There's no folder %1.").arg(folder)));
    return root;
}

void RepoActions::finishChange(const QString &root, const Done &done, QJsonObject result)
{
    result.insert(QStringLiteral("root"), root);
    emit changed(root);
    done(fine(result));
}

void RepoActions::status(const QString &folder, const Done &done)
{
    const QString root = rootOf(folder);
    if (root.isEmpty()) {
        if (!QFileInfo(folder).isDir()) {
            done(failed(QStringLiteral("There's no folder %1.").arg(folder)));
            return;
        }
        done(fine({ { QStringLiteral("repo"), false }, { QStringLiteral("root"), QString() }, { QStringLiteral("files"), QJsonArray() } }));
        return;
    }
    run(QStringLiteral("git"), { QStringLiteral("status"), QStringLiteral("--porcelain=v1"), QStringLiteral("-b"), QStringLiteral("-z"),
                                 QStringLiteral("--untracked-files=all") },
        root, [this, root, done](int code, const QString &out, const QString &err) {
        if (code != 0) {
            done(failed(repoFailure(QStringLiteral("Status"), err)));
            return;
        }
        QJsonObject s{ { QStringLiteral("repo"), true }, { QStringLiteral("root"), root } };
        QString branch, upstream;
        int ahead = 0, behind = 0;
        bool noCommits = false, detached = false;
        QJsonArray files;
        const QStringList parts = out.split(QChar(0));
        static const QRegularExpression headRe(QStringLiteral("^(.+?)(?:\\.\\.\\.(\\S+))?(?: \\[(.*)\\])?$"));
        static const QRegularExpression noneRe(QStringLiteral("^(?:No commits yet on|Initial commit on) (.+)$"));
        for (int i = 0; i < parts.size(); ++i) {
            const QString p = parts.at(i);
            if (p.isEmpty())
                continue;
            if (p.startsWith(QLatin1String("## "))) {
                const QString head = p.mid(3);
                QRegularExpressionMatch m = noneRe.match(head);
                if (m.hasMatch()) {
                    branch = m.captured(1);
                    noCommits = true;
                } else if (head.startsWith(QLatin1String("HEAD (no branch)"))) {
                    detached = true;
                } else if ((m = headRe.match(head)).hasMatch()) {
                    branch = m.captured(1);
                    upstream = m.captured(2);
                    const QString counts = m.captured(3);
                    const QRegularExpressionMatch a = QRegularExpression(QStringLiteral("ahead (\\d+)")).match(counts);
                    const QRegularExpressionMatch b = QRegularExpression(QStringLiteral("behind (\\d+)")).match(counts);
                    ahead = a.hasMatch() ? a.captured(1).toInt() : 0;
                    behind = b.hasMatch() ? b.captured(1).toInt() : 0;
                }
                continue;
            }
            const QString xy = p.left(2), path = p.mid(3);
            if (xy.startsWith(QLatin1Char('R')) || xy.startsWith(QLatin1Char('C')))
                ++i; // (the name it had)
            QString kind;
            if (xy.contains(QLatin1Char('U')) || xy == QLatin1String("AA") || xy == QLatin1String("DD"))
                kind = QStringLiteral("conflict");
            else if (xy == QLatin1String("??") || xy.contains(QLatin1Char('A')))
                kind = QStringLiteral("new");
            else if (xy.contains(QLatin1Char('D')))
                kind = QStringLiteral("deleted");
            else if (xy.contains(QLatin1Char('R')))
                kind = QStringLiteral("renamed");
            else
                kind = QStringLiteral("modified");
            files.append(QJsonObject{ { QStringLiteral("path"), path }, { QStringLiteral("kind"), kind } });
        }
        s.insert(QStringLiteral("branch"), branch);
        s.insert(QStringLiteral("upstream"), upstream);
        s.insert(QStringLiteral("ahead"), ahead);
        s.insert(QStringLiteral("behind"), behind);
        s.insert(QStringLiteral("noCommits"), noCommits);
        s.insert(QStringLiteral("detached"), detached);
        s.insert(QStringLiteral("files"), files);
        run(QStringLiteral("git"), { QStringLiteral("rev-parse"), QStringLiteral("-q"), QStringLiteral("--verify"), QStringLiteral("MERGE_HEAD") },
            root, [this, root, done, s](int code, const QString &, const QString &) mutable {
            s.insert(QStringLiteral("merging"), code == 0);
            // (as written: not through url.insteadOf)
            run(QStringLiteral("git"), { QStringLiteral("config"), QStringLiteral("--get"), QStringLiteral("remote.origin.url") }, root,
                [done, s](int c2, const QString &out, const QString &) mutable {
                const QString url = c2 == 0 ? out.trimmed() : QString();
                s.insert(QStringLiteral("remoteUrl"), url);
                s.insert(QStringLiteral("slug"), slugOf(url));
                s.insert(QStringLiteral("url"), slugOf(url).isEmpty() ? QString() : QStringLiteral("https://github.com/") + slugOf(url));
                done(fine(s));
            });
        });
    });
}

void RepoActions::commit(const QString &folder, const QString &messageIn, const QStringList &files, const Done &done)
{
    const QString root = needRoot(folder, done);
    if (root.isEmpty())
        return;
    const QString message = messageIn.trimmed();
    if (message.isEmpty()) {
        done(failed(QStringLiteral("A commit needs a message saying what changed.")));
        return;
    }
    QStringList add{ QStringLiteral("add"), QStringLiteral("-A") };
    QStringList commitArgs{ QStringLiteral("commit"), QStringLiteral("-F"), QStringLiteral("-") };
    if (!files.isEmpty()) {
        add << QStringLiteral("--") << files;
        commitArgs << QStringLiteral("--") << files;
    }
    run(QStringLiteral("git"), add, root, [this, root, done, commitArgs, message](int code, const QString &, const QString &err) {
        if (code != 0) {
            done(failed(repoFailure(QStringLiteral("Commit"), err)));
            return;
        }
        run(QStringLiteral("git"), commitArgs, root, [this, root, done](int c2, const QString &out, const QString &e2) {
            if (c2 != 0) {
                const QString why = (e2 + out).contains(QLatin1String("nothing to commit")) || (e2 + out).contains(QLatin1String("no changes added"))
                    ? QStringLiteral("There's nothing to commit: nothing has changed since the last commit.")
                    : repoFailure(QStringLiteral("Commit"), e2.trimmed().isEmpty() ? out : e2);
                done(failed(why));
                return;
            }
            run(QStringLiteral("git"), { QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--format=%h%x1f%H") }, root,
                [this, root, done](int, const QString &o3, const QString &) {
                run(QStringLiteral("git"), { QStringLiteral("branch"), QStringLiteral("--show-current") }, root,
                    [this, root, done, o3](int, const QString &o4, const QString &) {
                    const QStringList f = o3.trimmed().split(QChar(0x1f));
                    finishChange(root, done, { { QStringLiteral("commit"), f.value(0) }, { QStringLiteral("hash"), f.value(1) },
                                               { QStringLiteral("branch"), o4.trimmed() } });
                });
            });
        }, message + QLatin1Char('\n'));
    });
}

void RepoActions::push(const QString &folder, const Done &done)
{
    const QString root = needRoot(folder, done);
    if (root.isEmpty())
        return;
    run(QStringLiteral("git"), { QStringLiteral("remote") }, root, [this, root, done](int, const QString &remotes, const QString &) {
        if (!lines(remotes).contains(QStringLiteral("origin"))) {
            done(failed(QStringLiteral("This repository isn't on GitHub yet (it has no origin): publish it first.")));
            return;
        }
        run(QStringLiteral("git"), { QStringLiteral("rev-parse"), QStringLiteral("--abbrev-ref"), QStringLiteral("--symbolic-full-name"), QStringLiteral("@{u}") },
            root, [this, root, done](int code, const QString &, const QString &) {
            const QStringList args = code == 0 ? QStringList{ QStringLiteral("push") }
                                               : QStringList{ QStringLiteral("push"), QStringLiteral("-u"), QStringLiteral("origin"), QStringLiteral("HEAD") };
            run(QStringLiteral("git"), args, root, [this, root, done](int c2, const QString &, const QString &err) {
                if (c2 != 0) {
                    QJsonObject r = failed(repoFailure(QStringLiteral("Push"), err));
                    if (r.value(QStringLiteral("error")).toString().startsWith(QLatin1String("git couldn't sign in")))
                        r.insert(QStringLiteral("needsSignIn"), true);
                    done(r);
                    return;
                }
                finishChange(root, done, { { QStringLiteral("upToDate"), err.contains(QLatin1String("Everything up-to-date")) } });
            });
        });
    });
}

void RepoActions::pull(const QString &folder, const Done &done)
{
    const QString root = needRoot(folder, done);
    if (root.isEmpty())
        return;
    run(QStringLiteral("git"), { QStringLiteral("pull"), QStringLiteral("--ff-only") }, root,
        [this, root, done](int code, const QString &out, const QString &err) {
        if (code != 0) {
            QJsonObject r = failed(repoFailure(QStringLiteral("Pull"), err));
            if (r.value(QStringLiteral("error")).toString().startsWith(QLatin1String("git couldn't sign in")))
                r.insert(QStringLiteral("needsSignIn"), true);
            done(r);
            return;
        }
        finishChange(root, done, { { QStringLiteral("upToDate"), out.contains(QLatin1String("Already up to date")) } });
    });
}

void RepoActions::fetch(const QString &folder, const Done &done)
{
    const QString root = needRoot(folder, done);
    if (root.isEmpty())
        return;
    run(QStringLiteral("git"), { QStringLiteral("fetch"), QStringLiteral("--prune") }, root,
        [this, root, done](int code, const QString &, const QString &err) {
        if (code != 0) {
            QJsonObject r = failed(repoFailure(QStringLiteral("Fetch"), err));
            if (r.value(QStringLiteral("error")).toString().startsWith(QLatin1String("git couldn't sign in")))
                r.insert(QStringLiteral("needsSignIn"), true);
            done(r);
            return;
        }
        finishChange(root, done, {});
    });
}

void RepoActions::branches(const QString &folder, const Done &done)
{
    const QString root = needRoot(folder, done);
    if (root.isEmpty())
        return;
    run(QStringLiteral("git"), { QStringLiteral("for-each-ref"), QStringLiteral("--format=%(refname)%09%(HEAD)"),
                                 QStringLiteral("refs/heads"), QStringLiteral("refs/remotes") },
        root, [this, root, done](int code, const QString &out, const QString &err) {
        if (code != 0) {
            done(failed(repoFailure(QStringLiteral("Branches"), err)));
            return;
        }
        QJsonArray local, remote;
        QString current;
        for (const QString &l : lines(out)) {
            const QStringList f = l.split(QLatin1Char('\t'));
            const QString ref = f.value(0);
            if (ref.startsWith(QLatin1String("refs/heads/"))) {
                local.append(ref.mid(11));
                if (f.value(1) == QLatin1String("*"))
                    current = ref.mid(11);
            } else if (ref.startsWith(QLatin1String("refs/remotes/")) && !ref.endsWith(QLatin1String("/HEAD"))) {
                remote.append(ref.mid(13));
            }
        }
        run(QStringLiteral("git"), { QStringLiteral("branch"), QStringLiteral("--show-current") }, root,
            [done, local, remote, current](int, const QString &o2, const QString &) {
            // (a repository with no commits yet has its branch only in HEAD)
            done(fine({ { QStringLiteral("current"), current.isEmpty() ? o2.trimmed() : current },
                        { QStringLiteral("branches"), local }, { QStringLiteral("remote"), remote } }));
        });
    });
}

void RepoActions::switchBranch(const QString &folder, const QString &nameIn, bool create, const Done &done)
{
    const QString root = needRoot(folder, done);
    if (root.isEmpty())
        return;
    QString name = nameIn.trimmed();
    if (!create && name.startsWith(QLatin1String("origin/")))
        name = name.mid(7); // (a branch on GitHub: a local one following it)
    if (name.isEmpty()) {
        done(failed(QStringLiteral("Which branch?")));
        return;
    }
    QStringList args{ QStringLiteral("switch") };
    if (create)
        args << QStringLiteral("-c");
    args << name;
    run(QStringLiteral("git"), args, root, [this, root, done, name](int code, const QString &, const QString &err) {
        if (code != 0) {
            done(failed(repoFailure(QStringLiteral("Switch Branch"), err)));
            return;
        }
        finishChange(root, done, { { QStringLiteral("branch"), name } });
    });
}

void RepoActions::merge(const QString &folder, const QString &branch, const Done &done)
{
    const QString root = needRoot(folder, done);
    if (root.isEmpty())
        return;
    if (branch.trimmed().isEmpty()) {
        done(failed(QStringLiteral("Which branch should be merged in?")));
        return;
    }
    run(QStringLiteral("git"), { QStringLiteral("merge"), QStringLiteral("--no-edit"), branch.trimmed() }, root,
        [this, root, done, branch](int code, const QString &out, const QString &err) {
        if (code == 0) {
            finishChange(root, done, { { QStringLiteral("upToDate"), out.contains(QLatin1String("Already up to date")) },
                                       { QStringLiteral("conflicts"), QJsonArray() } });
            return;
        }
        run(QStringLiteral("git"), { QStringLiteral("diff"), QStringLiteral("--name-only"), QStringLiteral("--diff-filter=U") }, root,
            [this, root, done, branch, out, err](int, const QString &o2, const QString &) {
            const QStringList conflicts = lines(o2);
            if (conflicts.isEmpty()) {
                done(failed(repoFailure(QStringLiteral("Merge"), err.trimmed().isEmpty() ? out : err)));
                return;
            }
            emit changed(root);
            QJsonObject r = failed(QStringLiteral("%1 and this branch both changed the same lines in %2. In each, keep what's right "
                                                  "between the <<<<<<< and >>>>>>> lines (and take those lines out), then commit: "
                                                  "or abort the merge.")
                                       .arg(branch, conflicts.join(QStringLiteral(", "))));
            r.insert(QStringLiteral("conflicts"), QJsonArray::fromStringList(conflicts));
            r.insert(QStringLiteral("merging"), true);
            r.insert(QStringLiteral("root"), root);
            done(r);
        });
    });
}

void RepoActions::abortMerge(const QString &folder, const Done &done)
{
    const QString root = needRoot(folder, done);
    if (root.isEmpty())
        return;
    run(QStringLiteral("git"), { QStringLiteral("merge"), QStringLiteral("--abort") }, root,
        [this, root, done](int code, const QString &, const QString &err) {
        if (code != 0)
            done(failed(repoFailure(QStringLiteral("Abort Merge"), err)));
        else
            finishChange(root, done, {});
    });
}

void RepoActions::history(const QString &folder, int count, const Done &done)
{
    const QString root = needRoot(folder, done);
    if (root.isEmpty())
        return;
    run(QStringLiteral("git"), { QStringLiteral("log"), QStringLiteral("-n"), QString::number(count > 0 ? count : 100),
                                 QStringLiteral("--date=iso-strict"), QStringLiteral("--format=%H%x1f%h%x1f%an%x1f%ad%x1f%ar%x1f%s") },
        root, [done](int code, const QString &out, const QString &err) {
        if (code != 0 && !err.contains(QLatin1String("does not have any commits"))) {
            done(failed(repoFailure(QStringLiteral("History"), err)));
            return;
        }
        QJsonArray commits;
        if (code == 0) {
            for (const QString &l : lines(out)) {
                const QStringList f = l.split(QChar(0x1f));
                commits.append(QJsonObject{ { QStringLiteral("hash"), f.value(0) }, { QStringLiteral("short"), f.value(1) },
                                            { QStringLiteral("author"), f.value(2) }, { QStringLiteral("date"), f.value(3) },
                                            { QStringLiteral("when"), f.value(4) }, { QStringLiteral("subject"), f.value(5) } });
            }
        }
        done(fine({ { QStringLiteral("commits"), commits } }));
    });
}

void RepoActions::diff(const QString &folder, const QString &file, const Done &done)
{
    const QString root = needRoot(folder, done);
    if (root.isEmpty())
        return;
    if (file.isEmpty()) {
        run(QStringLiteral("git"), { QStringLiteral("diff"), QStringLiteral("HEAD") }, root, [done](int, const QString &out, const QString &) {
            done(fine({ { QStringLiteral("text"), out } }));
        });
        return;
    }
    run(QStringLiteral("git"), { QStringLiteral("ls-files"), QStringLiteral("--error-unmatch"), QStringLiteral("--"), file }, root,
        [this, root, done, file](int tracked, const QString &, const QString &) {
        if (tracked != 0) {
            done(fine({ { QStringLiteral("text"), plusLines(QDir(root).filePath(file)) }, { QStringLiteral("new"), true } }));
            return;
        }
        run(QStringLiteral("git"), { QStringLiteral("diff"), QStringLiteral("HEAD"), QStringLiteral("--"), file }, root,
            [root, done, file](int code, const QString &out, const QString &) {
            done(fine({ { QStringLiteral("text"), code == 0 ? out : plusLines(QDir(root).filePath(file)) } }));
        });
    });
}

void RepoActions::showCommit(const QString &folder, const QString &hash, const Done &done)
{
    const QString root = needRoot(folder, done);
    if (root.isEmpty())
        return;
    run(QStringLiteral("git"), { QStringLiteral("show"), QStringLiteral("--stat"), QStringLiteral("--patch"),
                                 QStringLiteral("--format=fuller"), hash, QStringLiteral("--") },
        root, [done](int code, const QString &out, const QString &err) {
        if (code != 0)
            done(failed(repoFailure(QStringLiteral("Show Commit"), err)));
        else
            done(fine({ { QStringLiteral("text"), out } }));
    });
}

void RepoActions::init(const QString &folder, const Done &done)
{
    if (!QFileInfo(folder).isDir()) {
        done(failed(QStringLiteral("There's no folder %1.").arg(folder)));
        return;
    }
    const QString already = rootOf(folder);
    if (!already.isEmpty()) {
        done(failed(QStringLiteral("%1 is in a repository already (%2).").arg(folder, already)));
        return;
    }
    const QString dir = QFileInfo(folder).canonicalFilePath();
    run(QStringLiteral("git"), { QStringLiteral("init"), QStringLiteral("-q"), QStringLiteral("-b"), QStringLiteral("main") }, dir,
        [this, dir, done](int code, const QString &, const QString &err) {
        if (code != 0)
            done(failed(repoFailure(QStringLiteral("New Repository"), err)));
        else
            finishChange(dir, done, { { QStringLiteral("branch"), QStringLiteral("main") } });
    });
}

void RepoActions::publish(const QString &folder, const QString &nameIn, bool isPrivate, const QString &description, const Done &done)
{
    const QString root = needRoot(folder, done);
    if (root.isEmpty())
        return;
    const QString name = nameIn.trimmed().isEmpty() ? QFileInfo(root).fileName() : nameIn.trimmed();
    run(QStringLiteral("git"), { QStringLiteral("remote"), QStringLiteral("get-url"), QStringLiteral("origin") }, root,
        [this, root, done, name, isPrivate, description](int hasOrigin, const QString &url, const QString &) {
        if (hasOrigin == 0) {
            done(failed(QStringLiteral("It's on GitHub already: %1").arg(url.trimmed())));
            return;
        }
        run(QStringLiteral("git"), { QStringLiteral("rev-parse"), QStringLiteral("-q"), QStringLiteral("--verify"), QStringLiteral("HEAD") }, root,
            [this, root, done, name, isPrivate, description](int hasCommits, const QString &, const QString &) {
            if (hasCommits != 0) {
                done(failed(QStringLiteral("Commit first: GitHub gets the commits, and there aren't any yet.")));
                return;
            }
            QStringList args{ QStringLiteral("repo"), QStringLiteral("create"), name, QStringLiteral("--source"), root,
                              QStringLiteral("--remote"), QStringLiteral("origin"), QStringLiteral("--push"),
                              isPrivate ? QStringLiteral("--private") : QStringLiteral("--public") };
            if (!description.trimmed().isEmpty())
                args << QStringLiteral("--description") << description.trimmed();
            run(QStringLiteral("gh"), args, root, [this, root, done](int code, const QString &out, const QString &err) {
                if (code != 0) {
                    const QString why = err.contains(QLatin1String("gh auth login"))
                        ? QStringLiteral("gh isn't signed in to GitHub: sign in with Repositories (or 'gh auth login' in a terminal) first.")
                        : repoFailure(QStringLiteral("Publish"), err);
                    done(failed(why));
                    return;
                }
                const QString url = lastLine(out);
                finishChange(root, done, { { QStringLiteral("url"), url }, { QStringLiteral("slug"), slugOf(url) } });
            });
        });
    });
}

void RepoActions::createPullRequest(const QString &folder, const QString &title, const QString &body, const QString &base,
                                    const Done &done)
{
    const QString root = needRoot(folder, done);
    if (root.isEmpty())
        return;
    if (title.trimmed().isEmpty()) {
        done(failed(QStringLiteral("A pull request needs a title.")));
        return;
    }
    // pushed first (GitHub has to have the branch), then asked for
    push(root, [this, root, done, title, body, base](const QJsonObject &pushed) {
        if (!pushed.value(QStringLiteral("ok")).toBool()) {
            done(pushed);
            return;
        }
        run(QStringLiteral("git"), { QStringLiteral("branch"), QStringLiteral("--show-current") }, root,
            [this, root, done, title, body, base](int, const QString &branch, const QString &) {
            QStringList args{ QStringLiteral("pr"), QStringLiteral("create"), QStringLiteral("--title"), title.trimmed(),
                              QStringLiteral("--body"), body, QStringLiteral("--head"), branch.trimmed() };
            if (!base.trimmed().isEmpty())
                args << QStringLiteral("--base") << base.trimmed();
            run(QStringLiteral("gh"), args, root, [this, root, done](int code, const QString &out, const QString &err) {
                if (code != 0) {
                    done(failed(repoFailure(QStringLiteral("Pull Request"), err)));
                    return;
                }
                finishChange(root, done, { { QStringLiteral("url"), lastLine(out) } });
            });
        });
    });
}

void RepoActions::setupGit(const Done &done)
{
    run(QStringLiteral("gh"), { QStringLiteral("auth"), QStringLiteral("setup-git") }, QString(),
        [done](int code, const QString &, const QString &err) {
        if (code != 0)
            done(failed(err.contains(QLatin1String("gh auth login"))
                            ? QStringLiteral("gh isn't signed in to GitHub: sign in with Repositories (or 'gh auth login' in a terminal) first.")
                            : repoFailure(QStringLiteral("Sign In"), err)));
        else
            done(fine({}));
    });
}

void RepoActions::call(const QString &action, const QJsonObject &a, const Done &done)
{
    const QString folder = a.value(QStringLiteral("folder")).toString();
    const auto str = [&a](const char *k) { return a.value(QLatin1String(k)).toString(); };
    if (action == QLatin1String("status"))
        status(folder, done);
    else if (action == QLatin1String("commit")) {
        QStringList files;
        for (const QJsonValue &v : a.value(QStringLiteral("files")).toArray())
            files << v.toString();
        commit(folder, str("message"), files, done);
    } else if (action == QLatin1String("push"))
        push(folder, done);
    else if (action == QLatin1String("pull"))
        pull(folder, done);
    else if (action == QLatin1String("fetch"))
        fetch(folder, done);
    else if (action == QLatin1String("branches"))
        branches(folder, done);
    else if (action == QLatin1String("switchBranch"))
        switchBranch(folder, str("name"), a.value(QStringLiteral("create")).toBool(), done);
    else if (action == QLatin1String("merge"))
        merge(folder, str("branch"), done);
    else if (action == QLatin1String("abortMerge"))
        abortMerge(folder, done);
    else if (action == QLatin1String("history"))
        history(folder, a.value(QStringLiteral("count")).toInt(100), done);
    else if (action == QLatin1String("diff"))
        diff(folder, str("file"), done);
    else if (action == QLatin1String("showCommit"))
        showCommit(folder, str("hash"), done);
    else if (action == QLatin1String("init"))
        init(folder, done);
    else if (action == QLatin1String("publish"))
        publish(folder, str("name"), a.value(QStringLiteral("private")).toBool(true), str("description"), done);
    else if (action == QLatin1String("createPullRequest"))
        createPullRequest(folder, str("title"), str("body"), str("base"), done);
    else if (action == QLatin1String("setupGit"))
        setupGit(done);
    else
        done(failed(QStringLiteral("There's no %1 (status, commit, push, pull, fetch, branches, switchBranch, merge, abortMerge, "
                                   "history, diff, showCommit, init, publish, createPullRequest, setupGit).").arg(action)));
}

// ------------------------------------------------------------ the D-Bus service

RepoDBusService::RepoDBusService(RepoActions *actions, QObject *parent) : QObject(parent), m_actions(actions)
{
    connect(actions, &RepoActions::changed, this, &RepoDBusService::Changed);
}

QString RepoDBusService::later(const QString &action, const QJsonObject &args)
{
    setDelayedReply(true);
    const QDBusMessage msg = message();
    QDBusConnection conn = connection();
    m_actions->call(action, args, [msg, conn](const QJsonObject &r) mutable {
        conn.send(msg.createReply(QString::fromUtf8(QJsonDocument(r).toJson(QJsonDocument::Compact))));
    });
    return {};
}

static QJsonObject at(const QString &folder) { return { { QStringLiteral("folder"), folder } }; }

QString RepoDBusService::Status(const QString &f) { return later(QStringLiteral("status"), at(f)); }
QString RepoDBusService::Commit(const QString &f, const QString &message, const QStringList &files)
{
    QJsonObject a = at(f);
    a.insert(QStringLiteral("message"), message);
    a.insert(QStringLiteral("files"), QJsonArray::fromStringList(files));
    return later(QStringLiteral("commit"), a);
}
QString RepoDBusService::Push(const QString &f) { return later(QStringLiteral("push"), at(f)); }
QString RepoDBusService::Pull(const QString &f) { return later(QStringLiteral("pull"), at(f)); }
QString RepoDBusService::Fetch(const QString &f) { return later(QStringLiteral("fetch"), at(f)); }
QString RepoDBusService::Branches(const QString &f) { return later(QStringLiteral("branches"), at(f)); }
QString RepoDBusService::SwitchBranch(const QString &f, const QString &name, bool create)
{
    QJsonObject a = at(f);
    a.insert(QStringLiteral("name"), name);
    a.insert(QStringLiteral("create"), create);
    return later(QStringLiteral("switchBranch"), a);
}
QString RepoDBusService::Merge(const QString &f, const QString &branch)
{
    QJsonObject a = at(f);
    a.insert(QStringLiteral("branch"), branch);
    return later(QStringLiteral("merge"), a);
}
QString RepoDBusService::AbortMerge(const QString &f) { return later(QStringLiteral("abortMerge"), at(f)); }
QString RepoDBusService::History(const QString &f, int count)
{
    QJsonObject a = at(f);
    a.insert(QStringLiteral("count"), count);
    return later(QStringLiteral("history"), a);
}
QString RepoDBusService::Diff(const QString &f, const QString &file)
{
    QJsonObject a = at(f);
    a.insert(QStringLiteral("file"), file);
    return later(QStringLiteral("diff"), a);
}
QString RepoDBusService::ShowCommit(const QString &f, const QString &hash)
{
    QJsonObject a = at(f);
    a.insert(QStringLiteral("hash"), hash);
    return later(QStringLiteral("showCommit"), a);
}
QString RepoDBusService::Init(const QString &f) { return later(QStringLiteral("init"), at(f)); }
QString RepoDBusService::Publish(const QString &f, const QString &name, bool isPrivate, const QString &description)
{
    QJsonObject a = at(f);
    a.insert(QStringLiteral("name"), name);
    a.insert(QStringLiteral("private"), isPrivate);
    a.insert(QStringLiteral("description"), description);
    return later(QStringLiteral("publish"), a);
}
QString RepoDBusService::CreatePullRequest(const QString &f, const QString &title, const QString &body, const QString &base)
{
    QJsonObject a = at(f);
    a.insert(QStringLiteral("title"), title);
    a.insert(QStringLiteral("body"), body);
    a.insert(QStringLiteral("base"), base);
    return later(QStringLiteral("createPullRequest"), a);
}
QString RepoDBusService::SetupGit() { return later(QStringLiteral("setupGit"), {}); }
bool RepoDBusService::Show(const QString &folder)
{
    const QString root = RepoActions::rootOf(folder);
    if (!folder.isEmpty() && root.isEmpty())
        return false;
    return show ? show(root) : false;
}

// ------------------------------------------------------------ the client

RepoClient::RepoClient(QObject *parent) : QObject(parent) {}

RepoClient *RepoClient::create(QQmlEngine *, QJSEngine *engine)
{
    auto *c = new RepoClient(nullptr);
    c->m_engine = engine;
    return c;
}

bool RepoClient::useService()
{
    if (qEnvironmentVariableIsSet("W95_REPOS_LOCAL"))
        return false;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface())
        return false;
    static int activatable = -1;
    if (!bus.interface()->isServiceRegistered(Service)) {
        if (activatable < 0)
            activatable = bus.interface()->activatableServiceNames().value().contains(Service) ? 1 : 0;
        if (!activatable)
            return false;
    }
    if (!m_watching) {
        m_watching = true;
        bus.connect(Service, Path, Service, QStringLiteral("Changed"), this, SLOT(remoteChanged(QString)));
    }
    return true;
}

void RepoClient::remoteChanged(const QString &root)
{
    emit changed(root);
}

void RepoClient::request(const QString &action, const QJsonObject &a, const RepoActions::Done &done)
{
    ++m_busy;
    emit busyChanged();
    QPointer<RepoClient> self(this);
    auto finish = [self, done](const QJsonObject &r) {
        if (self) {
            --self->m_busy;
            emit self->busyChanged();
        }
        done(r);
    };
    const QString folder = a.value(QStringLiteral("folder")).toString();
    const auto str = [&a](const char *k) { return QVariant(a.value(QLatin1String(k)).toString()); };
    QVariantList args;
    QString method;
    if (action == QLatin1String("commit")) {
        QStringList files;
        for (const QJsonValue &v : a.value(QStringLiteral("files")).toArray())
            files << v.toString();
        method = QStringLiteral("Commit");
        args = { folder, str("message"), files };
    } else if (action == QLatin1String("switchBranch")) {
        method = QStringLiteral("SwitchBranch");
        args = { folder, str("name"), a.value(QStringLiteral("create")).toBool() };
    } else if (action == QLatin1String("merge")) {
        method = QStringLiteral("Merge");
        args = { folder, str("branch") };
    } else if (action == QLatin1String("history")) {
        method = QStringLiteral("History");
        args = { folder, a.value(QStringLiteral("count")).toInt(100) };
    } else if (action == QLatin1String("diff")) {
        method = QStringLiteral("Diff");
        args = { folder, str("file") };
    } else if (action == QLatin1String("showCommit")) {
        method = QStringLiteral("ShowCommit");
        args = { folder, str("hash") };
    } else if (action == QLatin1String("publish")) {
        method = QStringLiteral("Publish");
        args = { folder, str("name"), a.value(QStringLiteral("private")).toBool(true), str("description") };
    } else if (action == QLatin1String("createPullRequest")) {
        method = QStringLiteral("CreatePullRequest");
        args = { folder, str("title"), str("body"), str("base") };
    } else if (action == QLatin1String("setupGit")) {
        method = QStringLiteral("SetupGit");
    } else {
        static const QStringList simple{ QStringLiteral("status"), QStringLiteral("push"), QStringLiteral("pull"), QStringLiteral("fetch"),
                                         QStringLiteral("branches"), QStringLiteral("abortMerge"), QStringLiteral("init") };
        if (simple.contains(action)) {
            method = action.left(1).toUpper() + action.mid(1);
            args = { folder };
        }
    }
    if (method.isEmpty() || !useService()) {
        if (!m_local) {
            m_local = new RepoActions(this);
            connect(m_local, &RepoActions::changed, this, &RepoClient::changed);
        }
        m_local->call(action, a, finish);
        return;
    }
    QDBusMessage m = QDBusMessage::createMethodCall(Service, Path, Service, method);
    m.setArguments(args);
    // (a push or a publish can take a while)
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m, 10 * 60 * 1000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, action, a, finish](QDBusPendingCallWatcher *) {
        w->deleteLater();
        const QDBusMessage reply = w->reply();
        if (reply.type() != QDBusMessage::ReplyMessage) {
            // Repositories couldn't be reached (or started): done here instead
            if (!m_local) {
                m_local = new RepoActions(this);
                connect(m_local, &RepoActions::changed, this, &RepoClient::changed);
            }
            m_local->call(action, a, finish);
            return;
        }
        finish(QJsonDocument::fromJson(reply.arguments().value(0).toString().toUtf8()).object());
    });
}

QJsonObject RepoClient::requestAndWait(const QString &action, const QJsonObject &args)
{
    QJsonObject out;
    bool finished = false;
    QEventLoop loop;
    request(action, args, [&](const QJsonObject &r) {
        out = r;
        finished = true;
        loop.quit();
    });
    if (!finished)
        loop.exec();
    return out;
}

void RepoClient::call(const QString &action, const QJSValue &args, const QJSValue &callback)
{
    const QJsonObject a = QJsonObject::fromVariantMap(args.toVariant().toMap());
    QJSValue cb = callback;
    QPointer<RepoClient> self(this);
    request(action, a, [self, cb](const QJsonObject &r) mutable {
        QJSEngine *engine = self ? (self->m_engine ? self->m_engine : qjsEngine(self)) : nullptr;
        if (!engine || !cb.isCallable())
            return;
        const QJSValue out = cb.call({ engine->toScriptValue(r.toVariantMap()) });
        if (out.isError())
            qWarning("%s", qPrintable(out.property(QStringLiteral("stack")).toString() + QLatin1Char(' ') + out.toString()));
    });
}

bool RepoClient::show(const QString &folder)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && useService()) {
        const QDBusMessage reply = bus.call(QDBusMessage::createMethodCall(Service, Path, Service, QStringLiteral("Show")) << folder,
                                            QDBus::Block, 15000);
        if (reply.type() == QDBusMessage::ReplyMessage)
            return reply.arguments().value(0).toBool();
    }
    // no D-Bus: the program itself, on that folder
    const QString root = RepoActions::rootOf(folder);
    return QProcess::startDetached(QStringLiteral("win95repos"), root.isEmpty() ? QStringList() : QStringList{ root });
}
