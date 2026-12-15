#pragma once

#include <QElapsedTimer>
#include <QFuture>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

// One copy, move, delete or send-to-Recycle-Bin of a window's files, run
// on a worker thread with what Win95's "Copying..." box shows: the file
// it's on, from and to which folder, how far along and the time left, and
// Cancel. It counts what it has to do first ("Preparing to copy..."), then
// copies a file at a time in 1 MiB pieces, so even one big file moves the
// bar. Cancel stops mid-file (the part-copied file is removed; what's
// finished stays, and a move keeps every original it didn't finish).
//
// DirectoryModel owns one (its `operation`); the window's progress box
// shows while `running`.
class FileOperation : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("a DirectoryModel's")

    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    // "copy", "move", "delete" (permanently) or "trash"
    Q_PROPERTY(QString kind READ kind NOTIFY runningChanged)
    Q_PROPERTY(bool preparing READ preparing NOTIFY progressChanged)
    Q_PROPERTY(bool cancelling READ cancelling NOTIFY progressChanged)
    Q_PROPERTY(QString file READ file NOTIFY progressChanged)
    Q_PROPERTY(QString fromDir READ fromDir NOTIFY progressChanged)
    Q_PROPERTY(QString toDir READ toDir NOTIFY progressChanged)
    Q_PROPERTY(int percent READ percent NOTIFY progressChanged) // 0-100, -1 while preparing
    Q_PROPERTY(QString remainingText READ remainingText NOTIFY progressChanged)

public:
    enum Kind { Copy, Move, Delete, Trash };

    explicit FileOperation(QObject *parent = nullptr);
    ~FileOperation() override; // cancels, and waits for the worker

    // `trashInfoDir`: deleting from the Recycle Bin, so each item's
    // .trashinfo there goes too. Does nothing while one is running.
    void start(Kind kind, const QStringList &sources, const QString &destDir = QString(),
               const QString &trashInfoDir = QString());
    Q_INVOKABLE void cancel();

    bool running() const { return m_running; }
    QString kind() const;
    bool preparing() const { return m_preparing; }
    bool cancelling() const { return m_cancelling; }
    QString file() const { return m_file; }
    QString fromDir() const { return m_from; }
    QString toDir() const { return m_to; }
    int percent() const { return m_percent; }
    QString remainingText() const { return m_remaining; }

    struct Shared; // what the worker reports (fileoperation.cpp)

signals:
    void runningChanged();
    void progressChanged();
    // human-readable error lines (empty if all went well)
    void finished(const QStringList &errors, bool cancelled);

private:
    void poll();
    void finish();

    std::shared_ptr<Shared> m_shared;
    QFuture<QStringList> m_future;
    QTimer m_poll;
    QElapsedTimer m_clock; // since preparing ended
    qint64 m_lastEstimate = 0; // m_clock's time at the last time-left
    Kind m_kind = Copy;
    bool m_running = false;
    bool m_preparing = false;
    bool m_cancelling = false;
    QString m_file;
    QString m_from;
    QString m_to;
    int m_percent = -1;
    QString m_remaining;
};
