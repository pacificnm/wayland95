#pragma once

#include <QJSValue>
#include <QObject>
#include <QStringList>
#include <QThreadPool>
#include <QVariantMap>

#include <atomic>
#include <map>
#include <memory>

class QJSEngine;
namespace tabengine { struct Score; }

// App.tabs: Guitar Pro (3 to 8) and MusicXML files, read by our own tab engine
// (tabengine/), off the main thread.
//
//   App.tabs.formats                                    ["gp3", "gp4", "gp5", "gpx", "gp", "musicxml", "xml", "mxl"]
//   App.tabs.patterns                                   "*.gp *.gpx ...", for App.listFiles and App.chooseFiles
//   App.tabs.isTabFile(path)                            by the end of its name
//   App.tabs.readInfo(path, function (r) { })           what's in one (and a Promise): readFile below
//   App.tabs.readInfoMany(paths, function (p) { }, function (r) { })   (and a Promise)
//                                                       many in turn: p { index, count, path, info },
//                                                       r { ok, read, failed: [{ path, error }], cancelled }
//   App.tabs.cancel()                                   readInfoMany stopped after the current file
//
// Nothing here throws: a file that can't be read is { ok: false, error }.
class AppTabs : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList formats READ formats CONSTANT)
    Q_PROPERTY(QString patterns READ patterns CONSTANT)

public:
    AppTabs(QJSEngine *engine, QObject *parent);
    ~AppTabs() override;

    QStringList formats() const;
    QString patterns() const;
    Q_INVOKABLE bool isTabFile(const QString &path) const;
    Q_INVOKABLE QJSValue readInfo(const QString &path, const QJSValue &callback = QJSValue());
    Q_INVOKABLE QJSValue readInfoMany(const QJSValue &paths, const QJSValue &progress = QJSValue(), const QJSValue &done = QJSValue());
    Q_INVOKABLE bool cancel();

    // (the work itself: any thread)
    static QVariantMap readFile(const QString &path);
    // what readInfo says of a file once it's read: title, tempo, sections, tracks... (the TabPlayer's too)
    static void describe(const tabengine::Score &score, QVariantMap &info);

private:
    void call(const QJSValue &fn, const QVariantMap &value);
    void reported(int id, int index, const QString &path, const QVariantMap &info);
    void finished(int id);

    struct Import {
        std::shared_ptr<std::atomic_bool> cancel;
        int count = 0;
        int read = 0;
        QVariantList failed;
        bool cancelled = false;
        QJSValue progress, done, resolve;
    };
    struct Read {
        QJSValue done, resolve;
    };
    QJSEngine *m_engine;
    // One file at a time for the imports; a single file asked for meanwhile doesn't wait for them.
    QThreadPool m_imports, m_single;
    std::map<int, Import> m_jobs;
    std::map<int, Read> m_reads;
    int m_nextJob = 1;
};
