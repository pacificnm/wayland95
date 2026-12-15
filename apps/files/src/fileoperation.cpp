#include "fileoperation.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QMutexLocker>
#include <QtConcurrent/QtConcurrentRun>

#include <atomic>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <system_error>

#include <unistd.h>

namespace fs = std::filesystem;

struct FileOperation::Shared {
    QMutex mutex;
    // what it's on (guarded by mutex)
    QString file;
    QString from;
    QString to;
    bool preparing = true;
    // bytes (copy, move) or items (delete, Recycle Bin): what's done of all
    std::atomic<qint64> done{0};
    std::atomic<qint64> total{0};
    std::atomic<bool> cancel{false};

    void at(const QString &path, const QString &toDir)
    {
        const QFileInfo info(path);
        QMutexLocker lock(&mutex);
        file = info.fileName();
        from = folderName(info.absolutePath());
        to = toDir.isEmpty() ? QString() : folderName(toDir);
    }
    void prepared()
    {
        QMutexLocker lock(&mutex);
        preparing = false;
    }
    // "Documents" for /home/you/Documents, as Win95's From/To lines
    static QString folderName(const QString &dir)
    {
        const QString name = QFileInfo(dir).fileName();
        return name.isEmpty() ? dir : name;
    }
};

namespace {

// every file and folder copied counts this much on top of its size, so
// thousands of small files move the bar (and the time left) too
constexpr qint64 Overhead = 4096;
constexpr qint64 Chunk = 1 << 20;
// files this big are flushed to the disk as they finish, so a copy to a
// slow USB stick shows its real speed instead of the page cache's
constexpr qint64 SyncAbove = 4 << 20;

fs::path toFsPath(const QString &p)
{
    return fs::path(QFile::encodeName(p).toStdString());
}

QString fromFsPath(const fs::path &p)
{
    return QFile::decodeName(QByteArray::fromStdString(p.string()));
}

QString message(const std::error_code &ec)
{
    return QString::fromLocal8Bit(ec.message());
}

// a folder's entries, or false (and why) if it can't be read: an
// unreadable folder must never look empty, or a move would delete it
bool listDir(const QString &dir, QStringList *paths, QString *why)
{
    std::error_code ec;
    fs::directory_iterator it(toFsPath(dir), ec);
    for (; !ec && it != fs::directory_iterator(); it.increment(ec))
        paths->append(fromFsPath(it->path()));
    if (ec) {
        *why = message(ec);
        return false;
    }
    return true;
}

// "Copy of x", "Copy (2) of x", ... - the Win95 naming for pasting a file
// next to an existing one with the same name
QString uniqueName(const QDir &dir, const QString &name)
{
    if (!QFileInfo::exists(dir.filePath(name)) && !QFileInfo(dir.filePath(name)).isSymLink())
        return name;
    for (int n = 1;; ++n) {
        const QString candidate = n == 1 ? QStringLiteral("Copy of %1").arg(name)
                                         : QStringLiteral("Copy (%1) of %2").arg(n).arg(name);
        if (!QFileInfo::exists(dir.filePath(candidate)) && !QFileInfo(dir.filePath(candidate)).isSymLink())
            return candidate;
    }
}

// adds what `path` holds to the total: bytes (and Overhead each), or items
void count(const QString &path, bool bytes, FileOperation::Shared &s)
{
    if (s.cancel)
        return;
    const QFileInfo info(path);
    if (info.isDir() && !info.isSymLink()) {
        QStringList children;
        QString why;
        listDir(path, &children, &why); // unreadable: the copy or delete says so
        for (const QString &child : std::as_const(children))
            count(child, bytes, s);
    }
    s.total += bytes ? Overhead + (info.isFile() && !info.isSymLink() ? info.size() : 0) : 1;
}

bool copyFile(const QString &src, const QString &dst, FileOperation::Shared &s, QStringList &errors)
{
    const QString name = QFileInfo(src).fileName();
    QFile in(src);
    QFile out(dst);
    if (!in.open(QIODevice::ReadOnly | QIODevice::Unbuffered)) {
        errors << QStringLiteral("Cannot copy '%1': %2").arg(name, in.errorString());
        return false;
    }
    if (!out.open(QIODevice::WriteOnly | QIODevice::NewOnly | QIODevice::Unbuffered)) {
        errors << QStringLiteral("Cannot copy '%1': %2").arg(name, out.errorString());
        return false;
    }
    auto fail = [&](const QString &why) {
        out.close();
        out.remove();
        if (!why.isEmpty())
            errors << QStringLiteral("Cannot copy '%1': %2").arg(name, why);
        return false;
    };
    QByteArray buffer(Chunk, Qt::Uninitialized);
    for (;;) {
        if (s.cancel)
            return fail(QString());
        const qint64 n = in.read(buffer.data(), buffer.size());
        if (n < 0)
            return fail(in.errorString());
        if (n == 0)
            break;
        if (out.write(buffer.constData(), n) != n)
            return fail(out.errorString());
        s.done += n;
    }
    if (in.size() > SyncAbove && ::fdatasync(out.handle()) != 0)
        return fail(QString::fromLocal8Bit(strerror(errno)));
    out.setPermissions(in.permissions());
    out.setFileTime(QFileInfo(src).lastModified(), QFileDevice::FileModificationTime);
    out.close();
    s.done += Overhead;
    return true;
}

// copies `src` (a file, a folder and all in it, or a link as a link) to
// `dst`, which doesn't exist yet. True if all of it was copied.
bool copyTree(const QString &src, const QString &dst, FileOperation::Shared &s, QStringList &errors)
{
    if (s.cancel)
        return false;
    const QFileInfo info(src);
    const QString name = info.fileName();
    s.at(src, QFileInfo(dst).absolutePath());
    if (info.isSymLink()) {
        std::error_code ec;
        fs::copy_symlink(toFsPath(src), toFsPath(dst), ec);
        s.done += Overhead;
        if (ec)
            errors << QStringLiteral("Cannot copy '%1': %2").arg(name, message(ec));
        return !ec;
    }
    if (info.isDir()) {
        QStringList children;
        QString why;
        if (!listDir(src, &children, &why)) {
            errors << QStringLiteral("Cannot copy '%1': %2").arg(name, why);
            return false;
        }
        if (!QDir().mkdir(dst)) {
            errors << QStringLiteral("Cannot create the folder '%1'.").arg(QFileInfo(dst).fileName());
            return false;
        }
        bool ok = true;
        for (const QString &child : std::as_const(children)) {
            if (!copyTree(child, dst + QLatin1Char('/') + QFileInfo(child).fileName(), s, errors))
                ok = false;
            if (s.cancel)
                return false;
        }
        QFile::setPermissions(dst, info.permissions()); // after its contents: it may be read-only
        s.done += Overhead;
        return ok;
    }
    if (info.isFile())
        return copyFile(src, dst, s, errors);
    s.done += Overhead;
    errors << QStringLiteral("Cannot copy '%1': it isn't a file or a folder.").arg(name);
    return false;
}

// deletes `path` (a folder with all in it); a link goes, not what it
// points at. True if all of it went.
bool removeTree(const QString &path, FileOperation::Shared &s, QStringList &errors)
{
    if (s.cancel)
        return false;
    const fs::path p = toFsPath(path);
    std::error_code ec;
    const fs::file_status status = fs::symlink_status(p, ec);
    s.at(path, QString());
    if (status.type() == fs::file_type::directory) {
        QStringList children;
        QString why;
        if (!listDir(path, &children, &why)) {
            errors << QStringLiteral("Cannot delete '%1': %2").arg(QFileInfo(path).fileName(), why);
            return false;
        }
        bool ok = true;
        for (const QString &child : std::as_const(children)) {
            if (!removeTree(child, s, errors))
                ok = false;
            if (s.cancel)
                return false;
        }
        if (!ok)
            return false; // what's left in it is said already
    }
    fs::remove(p, ec);
    s.done += 1;
    if (ec) {
        errors << QStringLiteral("Cannot delete '%1': %2").arg(QFileInfo(path).fileName(), message(ec));
        return false;
    }
    return true;
}

QStringList transfer(FileOperation::Shared &s, const QStringList &sources, const QString &destDir, bool move)
{
    QStringList errors;
    const QDir dest(destDir);
    const QString destCanonical = QFileInfo(destDir).canonicalFilePath();

    // what needs copying: everything, or for a move what can't just be
    // renamed (on another disk)
    QStringList todo;
    for (const QString &src : sources) {
        const QFileInfo info(src);
        const QString name = info.fileName();
        if (!info.exists() && !info.isSymLink()) {
            errors << QStringLiteral("Cannot find '%1'.").arg(name);
            continue;
        }
        if (info.isDir() && !info.isSymLink()) {
            const QString srcCanonical = info.canonicalFilePath();
            if (destCanonical == srcCanonical || destCanonical.startsWith(srcCanonical + QLatin1Char('/'))) {
                errors << QStringLiteral("Cannot %1 '%2': the destination folder is inside the source folder.")
                              .arg(move ? QStringLiteral("move") : QStringLiteral("copy"), name);
                continue;
            }
        }
        if (move) {
            // moving something into the folder it's already in is a no-op
            if (QFileInfo(info.absolutePath()).canonicalFilePath() == destCanonical)
                continue;
            std::error_code ec;
            fs::rename(toFsPath(src), toFsPath(dest.filePath(uniqueName(dest, name))), ec);
            if (!ec)
                continue;
            if (ec != std::errc::cross_device_link) {
                errors << QStringLiteral("Cannot move '%1': %2").arg(name, message(ec));
                continue;
            }
        }
        todo << src;
    }

    for (const QString &src : std::as_const(todo))
        count(src, true, s);
    s.prepared();

    for (const QString &src : std::as_const(todo)) {
        if (s.cancel)
            break;
        const QString target = dest.filePath(uniqueName(dest, QFileInfo(src).fileName()));
        if (!copyTree(src, target, s, errors) || !move)
            continue; // a move keeps the original of anything not all copied
        std::error_code ec;
        fs::remove_all(toFsPath(src), ec);
        if (ec)
            errors << QStringLiteral("Copied '%1' but could not remove the original: %2")
                          .arg(QFileInfo(src).fileName(), message(ec));
    }
    return errors;
}

// Runs on a worker thread. Returns human-readable error lines.
QStringList work(std::shared_ptr<FileOperation::Shared> shared, FileOperation::Kind kind, const QStringList &sources,
                 const QString &destDir, const QString &trashInfoDir)
{
    FileOperation::Shared &s = *shared;
    QStringList errors;
    switch (kind) {
    case FileOperation::Copy:
    case FileOperation::Move:
        return transfer(s, sources, destDir, kind == FileOperation::Move);
    case FileOperation::Trash:
        s.total = sources.size();
        s.prepared();
        for (const QString &src : sources) {
            if (s.cancel)
                break;
            s.at(src, QString());
            if (!QFile::moveToTrash(src))
                errors << QStringLiteral("Cannot move '%1' to the Recycle Bin.").arg(QFileInfo(src).fileName());
            s.done += 1;
        }
        break;
    case FileOperation::Delete:
        for (const QString &src : sources)
            count(src, false, s);
        s.prepared();
        for (const QString &src : sources) {
            if (s.cancel)
                break;
            if (removeTree(src, s, errors) && !trashInfoDir.isEmpty())
                QFile::remove(trashInfoDir + QLatin1Char('/') + QFileInfo(src).fileName() + QStringLiteral(".trashinfo"));
        }
        break;
    }
    return errors;
}

QString remainingText(qint64 seconds)
{
    if (seconds < 60)
        return seconds <= 1 ? QStringLiteral("1 Second Remaining") : QStringLiteral("%1 Seconds Remaining").arg(seconds);
    const qint64 minutes = (seconds + 59) / 60;
    if (minutes < 120)
        return minutes == 1 ? QStringLiteral("1 Minute Remaining") : QStringLiteral("%1 Minutes Remaining").arg(minutes);
    return QStringLiteral("%1 Hours Remaining").arg((minutes + 59) / 60);
}

} // namespace

FileOperation::FileOperation(QObject *parent)
    : QObject(parent)
{
    m_poll.setInterval(100);
    connect(&m_poll, &QTimer::timeout, this, &FileOperation::poll);
}

FileOperation::~FileOperation()
{
    if (m_shared)
        m_shared->cancel = true;
    if (m_future.isValid())
        m_future.waitForFinished();
}

void FileOperation::start(Kind kind, const QStringList &sources, const QString &destDir, const QString &trashInfoDir)
{
    if (m_running)
        return;
    m_shared = std::make_shared<Shared>();
    m_kind = kind;
    m_running = true;
    m_preparing = true;
    m_cancelling = false;
    m_file.clear();
    m_from.clear();
    m_to.clear();
    m_percent = -1;
    m_remaining.clear();
    m_lastEstimate = 0;
    m_clock.invalidate();
    m_future = QtConcurrent::run(work, m_shared, kind, sources, destDir, trashInfoDir);
    m_poll.start();
    emit runningChanged();
    emit progressChanged();
}

void FileOperation::cancel()
{
    if (!m_running || m_cancelling)
        return;
    m_shared->cancel = true;
    m_cancelling = true;
    emit progressChanged();
}

QString FileOperation::kind() const
{
    switch (m_kind) {
    case Copy: return QStringLiteral("copy");
    case Move: return QStringLiteral("move");
    case Delete: return QStringLiteral("delete");
    case Trash: return QStringLiteral("trash");
    }
    return {};
}

void FileOperation::poll()
{
    if (m_future.isFinished()) {
        finish();
        return;
    }
    QString file, from, to;
    bool preparing;
    {
        QMutexLocker lock(&m_shared->mutex);
        file = m_shared->file;
        from = m_shared->from;
        to = m_shared->to;
        preparing = m_shared->preparing;
    }
    const qint64 done = m_shared->done;
    const qint64 total = m_shared->total;
    if (!preparing && !m_clock.isValid())
        m_clock.start();
    const int percent = preparing ? -1 : total > 0 ? int(qMin<qint64>(100, done * 100 / total)) : 0;

    // the time left, from the speed so far: once it's had a couple of
    // seconds to tell, then each second (so it doesn't flicker)
    QString remaining = m_remaining;
    if (m_clock.isValid() && m_clock.elapsed() > 2000 && m_clock.elapsed() - m_lastEstimate >= 1000
        && done > 0 && done < total) {
        m_lastEstimate = m_clock.elapsed();
        remaining = ::remainingText(qint64(double(m_clock.elapsed()) / 1000.0 * double(total - done) / double(done)) + 1);
    }

    if (file == m_file && from == m_from && to == m_to && preparing == m_preparing && percent == m_percent
        && remaining == m_remaining)
        return;
    m_file = file;
    m_from = from;
    m_to = to;
    m_preparing = preparing;
    m_percent = percent;
    m_remaining = remaining;
    emit progressChanged();
}

void FileOperation::finish()
{
    m_poll.stop();
    const QStringList errors = m_future.result();
    const bool cancelled = m_shared->cancel;
    m_running = false;
    m_cancelling = false;
    emit runningChanged();
    emit progressChanged();
    emit finished(errors, cancelled);
}
