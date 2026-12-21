#include "appdrives.h"

#include "apphttp.h"
#include "appsystem.h"
#include "drives.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QLocale>
#include <QStorageInfo>
#include <QThread>
#include <QTimer>
#include <QUrl>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

const qint64 FatLimit = 4294967296LL; // FAT32 holds files up to a byte under 4 GiB

QString expand(const QString &path)
{
    QString p = path.trimmed();
    if (p.startsWith(QLatin1String("file://")))
        p = QUrl(p).toLocalFile();
    return AppSystem::expand(p);
}

QVariantMap failed(const QString &error)
{
    return { { QStringLiteral("ok"), false }, { QStringLiteral("error"), error } };
}

QVariantMap fine(const QVariantMap &more = {})
{
    QVariantMap m = more;
    m.insert(QStringLiteral("ok"), true);
    m.insert(QStringLiteral("error"), QString());
    return m;
}

QVariantMap plainMap(const QJSValue &v)
{
    return v.isUndefined() || v.isNull() || v.isCallable() ? QVariantMap() : v.toVariant().toMap();
}

QString sizeText(qint64 bytes)
{
    if (bytes <= 0)
        return QStringLiteral("nothing");
    if (bytes < 1000)
        return QStringLiteral("%1 bytes").arg(bytes);
    return QLocale::system().formattedDataSize(bytes, 1, QLocale::DataSizeSIFormat);
}

bool isFat(const QString &fsType)
{
    return fsType == QLatin1String("vfat") || fsType == QLatin1String("msdos") || fsType == QLatin1String("fat")
           || fsType == QLatin1String("fat32") || fsType == QLatin1String("fat16");
}

// what's wrong with a path (under a FAT drive's mount) for FAT, or ""
QString fatNameProblem(const QString &relative)
{
    static const QString bad = QStringLiteral("\"*:<>?\\|");
    for (const QString &part : relative.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        if (part.size() > 255)
            return QStringLiteral("the name \"%1\" is too long for FAT (255 characters at most)").arg(part);
        for (const QChar c : part)
            if (bad.contains(c) || c.unicode() < 0x20)
                return QStringLiteral("the name \"%1\" has a character FAT can't hold (%2)")
                    .arg(part, c.unicode() < 0x20 ? QStringLiteral("a control character") : QString(c));
        if (part.endsWith(QLatin1Char('.')) || part.endsWith(QLatin1Char(' ')))
            return QStringLiteral("the name \"%1\" ends in a dot or a space, which FAT drops").arg(part);
    }
    return QString();
}

qint64 bytesIn(const QString &folder)
{
    qint64 total = 0;
    QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        total += it.fileInfo().size();
    }
    return total;
}

// a drive's room left: a fake's size less its files, a real one's filesystem's
qint64 freeOn(const QString &mountPath, const QString &fakeFolder, qint64 fakeSize)
{
    if (!fakeFolder.isEmpty())
        return qMax<qint64>(0, fakeSize - bytesIn(fakeFolder));
    QStorageInfo s(mountPath);
    return s.isValid() ? s.bytesAvailable() : -1;
}

// --- the copy (off the main thread) ------------------------------------------

struct CopyJob {
    QString from, to;
    qint64 size = 0;
    qint64 mtime = 0; // ms
    int drive = 0;    // in CopyPlan::drives
    bool skip = false;
    qint64 replaces = 0; // the size of what's at `to` now
};

struct CopyDrive {
    QString name, mountPath, fakeFolder;
    qint64 fakeSize = 0, speed = 0;
};

struct CopyPlan {
    QList<CopyJob> jobs;
    QList<CopyDrive> drives;
    bool skipSame = true, keepTimes = true, checkRoom = true;
};

using Progress = std::function<void(const QVariantMap &)>;

QString errnoText(int e)
{
    if (e == ENOSPC)
        return QStringLiteral("the drive is full");
    if (e == EROFS)
        return QStringLiteral("the drive is read-only");
    if (e == EACCES || e == EPERM)
        return QStringLiteral("not allowed (%1)").arg(QString::fromLocal8Bit(std::strerror(e)));
    return QString::fromLocal8Bit(std::strerror(e));
}

// one file: TO.part, fsync'd, its time set, renamed. "" or what went wrong;
// *unplugged when the drive went away
QString copyOne(const CopyJob &job, const CopyDrive &drive, bool keepTimes, const std::atomic_bool &cancel, qint64 *done,
                const std::function<void()> &tick, bool *unplugged)
{
    const QString part = job.to + QStringLiteral(".part");
    QDir().mkpath(QFileInfo(job.to).absolutePath());
    const int in = ::open(QFile::encodeName(job.from).constData(), O_RDONLY | O_CLOEXEC);
    if (in < 0)
        return QStringLiteral("%1 can't be read: %2").arg(job.from, errnoText(errno));
    const int out = ::open(QFile::encodeName(part).constData(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (out < 0) {
        const int e = errno;
        ::close(in);
        *unplugged = e == ENODEV || e == EIO || !QFileInfo::exists(drive.mountPath);
        return *unplugged ? QStringLiteral("the drive was unplugged") : QStringLiteral("%1 can't be written: %2").arg(part, errnoText(e));
    }
    QByteArray buffer(256 * 1024, Qt::Uninitialized);
    QElapsedTimer clock;
    clock.start();
    qint64 written = 0;
    QString error;
    while (!cancel) {
        const ssize_t n = ::read(in, buffer.data(), buffer.size());
        if (n < 0) {
            if (errno == EINTR)
                continue;
            error = QStringLiteral("%1 can't be read: %2").arg(job.from, errnoText(errno));
            break;
        }
        if (n == 0)
            break;
        ssize_t off = 0;
        while (off < n) {
            const ssize_t w = ::write(out, buffer.constData() + off, size_t(n - off));
            if (w < 0) {
                if (errno == EINTR)
                    continue;
                const int e = errno;
                *unplugged = e == ENODEV || e == EIO || !QFileInfo::exists(drive.mountPath);
                error = *unplugged ? QStringLiteral("the drive was unplugged") : QStringLiteral("%1: %2").arg(job.to, errnoText(e));
                break;
            }
            off += w;
        }
        if (!error.isEmpty())
            break;
        written += n;
        *done += n;
        // (a made-up slow drive: written no faster than its speed)
        if (drive.speed > 0) {
            const qint64 due = written * 1000 / drive.speed;
            if (due > clock.elapsed())
                QThread::msleep(quint64(due - clock.elapsed()));
        }
        tick();
    }
    ::close(in);
    if (error.isEmpty() && !cancel && ::fsync(out) != 0) {
        const int e = errno;
        *unplugged = e == ENODEV || e == EIO;
        error = *unplugged ? QStringLiteral("the drive was unplugged") : QStringLiteral("%1: %2").arg(job.to, errnoText(e));
    }
    if (error.isEmpty() && !cancel && keepTimes) {
        struct timespec times[2];
        times[0].tv_sec = 0;
        times[0].tv_nsec = UTIME_OMIT;
        times[1].tv_sec = time_t(job.mtime / 1000);
        times[1].tv_nsec = long(job.mtime % 1000) * 1000000L;
        ::futimens(out, times);
    }
    ::close(out);
    if (cancel || !error.isEmpty()) {
        ::unlink(QFile::encodeName(part).constData());
        return error;
    }
    if (::rename(QFile::encodeName(part).constData(), QFile::encodeName(job.to).constData()) != 0) {
        const int e = errno;
        ::unlink(QFile::encodeName(part).constData());
        return QStringLiteral("%1 can't be renamed into place: %2").arg(job.to, errnoText(e));
    }
    return QString();
}

QVariantMap runCopy(CopyPlan plan, const std::atomic_bool &cancel, const Progress &progress)
{
    QVariantMap r { { QStringLiteral("copied"), 0 }, { QStringLiteral("skipped"), 0 }, { QStringLiteral("bytes"), 0 },
                    { QStringLiteral("cancelled"), false }, { QStringLiteral("failed"), QVariantList() } };
    auto fail = [&r](const QString &error) {
        r.insert(QStringLiteral("ok"), false);
        r.insert(QStringLiteral("error"), error);
        return r;
    };
    // what's there already, the same: skipped (FAT keeps times in 2-second steps)
    QList<qint64> need(plan.drives.size(), 0);
    qint64 totalBytes = 0;
    int skipped = 0;
    for (CopyJob &j : plan.jobs) {
        const QFileInfo there(j.to);
        if (there.isFile()) {
            j.replaces = there.size();
            const qint64 diff = qAbs(there.lastModified().toMSecsSinceEpoch() - j.mtime);
            j.skip = plan.skipSame && there.size() == j.size && diff <= 2000;
        }
        if (j.skip) {
            ++skipped;
            continue;
        }
        need[j.drive] += j.size - j.replaces;
        totalBytes += j.size;
    }
    if (plan.checkRoom) {
        for (int i = 0; i < plan.drives.size(); ++i) {
            const CopyDrive &d = plan.drives.at(i);
            const qint64 free = freeOn(d.mountPath, d.fakeFolder, d.fakeSize);
            if (free >= 0 && need.at(i) > free)
                return fail(QStringLiteral("not enough room on %1: needs %2, has %3").arg(d.name, sizeText(need.at(i)), sizeText(free)));
        }
    }

    int copied = 0;
    qint64 done = 0;
    QVariantList failedList;
    QElapsedTimer clock;
    clock.start();
    qint64 lastSaid = -1000;
    const int count = plan.jobs.size();
    QString stopped;
    for (int i = 0; i < count && !cancel; ++i) {
        const CopyJob &j = plan.jobs.at(i);
        if (j.skip)
            continue;
        auto say = [&](bool now) {
            if (!now && clock.elapsed() - lastSaid < 200)
                return;
            lastSaid = clock.elapsed();
            progress({ { QStringLiteral("index"), i }, { QStringLiteral("count"), count }, { QStringLiteral("file"), j.to },
                       { QStringLiteral("bytes"), done }, { QStringLiteral("totalBytes"), totalBytes } });
        };
        say(true);
        bool unplugged = false;
        const qint64 before = done;
        const QString error = copyOne(j, plan.drives.at(j.drive), plan.keepTimes, cancel, &done, [&]() { say(false); }, &unplugged);
        if (cancel) {
            done = before;
            break;
        }
        if (!error.isEmpty()) {
            done = before;
            failedList << QVariantMap { { QStringLiteral("to"), j.to }, { QStringLiteral("error"), error } };
            if (unplugged) {
                stopped = QStringLiteral("the drive was unplugged");
                break;
            }
            continue;
        }
        ++copied;
    }
    progress({ { QStringLiteral("index"), count }, { QStringLiteral("count"), count }, { QStringLiteral("file"), QString() },
               { QStringLiteral("bytes"), done }, { QStringLiteral("totalBytes"), totalBytes } });
    r.insert(QStringLiteral("copied"), copied);
    r.insert(QStringLiteral("skipped"), skipped);
    r.insert(QStringLiteral("bytes"), done);
    r.insert(QStringLiteral("failed"), failedList);
    r.insert(QStringLiteral("cancelled"), bool(cancel));
    if (cancel)
        return fail(QStringLiteral("cancelled"));
    if (!stopped.isEmpty())
        return fail(stopped);
    if (!failedList.isEmpty())
        return fail(failedList.size() == 1 ? failedList.first().toMap().value(QStringLiteral("error")).toString()
                                           : QStringLiteral("%1 files weren't copied (the first: %2)")
                                                 .arg(failedList.size())
                                                 .arg(failedList.first().toMap().value(QStringLiteral("error")).toString()));
    r.insert(QStringLiteral("ok"), true);
    r.insert(QStringLiteral("error"), QString());
    return r;
}

// (unmount and eject: what's written reaches the drive first)
void syncFolder(const QString &path)
{
    const int fd = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd >= 0) {
        ::syncfs(fd);
        ::close(fd);
    }
}

// a label a filesystem can hold, or what's wrong (*label made fit: FAT's upper case)
QString labelProblem(const QString &type, QString *label)
{
    if (type == QLatin1String("vfat")) {
        *label = label->toUpper();
        if (label->toLatin1().size() > 11 || label->size() > 11)
            return QStringLiteral("a FAT label is 11 letters at most: \"%1\" is %2").arg(*label).arg(label->size());
        for (const QChar c : *label)
            if (QStringLiteral("\"*+,./:;<=>?[\\]|").contains(c) || c.unicode() < 0x20 || c.unicode() > 0x7e)
                return QStringLiteral("a FAT label can't have \"%1\" in it").arg(c);
        return QString();
    }
    const int most = type == QLatin1String("exfat") ? 15 : type == QLatin1String("ntfs") ? 32 : 16;
    if (label->size() > most)
        return QStringLiteral("a label for %1 is %2 letters at most").arg(type).arg(most);
    return QString();
}

} // namespace

AppDrives::AppDrives(QJSEngine *engine, bool testing, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
    , m_testing(testing)
{
    // (a test run sees the computer's drives only with W95_DRIVES_LOOP, and then
    // only disk images its user set up: never a real stick)
    m_real = !m_testing || qEnvironmentVariableIsSet("W95_DRIVES_LOOP");
    if (m_real)
        connect(Drives::instance(), &Drives::drivesChanged, this, &AppDrives::changed);
}

AppDrives::~AppDrives()
{
    cancel();
}

QVariantMap AppDrives::fakeInfo(const Fake &f) const
{
    return {
        { QStringLiteral("id"), f.id },
        { QStringLiteral("name"), f.label.isEmpty() ? QStringLiteral("USB Drive") : f.label },
        { QStringLiteral("device"), f.device },
        { QStringLiteral("label"), f.label },
        { QStringLiteral("uuid"), f.uuid },
        { QStringLiteral("fsType"), f.fsType },
        { QStringLiteral("size"), f.size },
        { QStringLiteral("free"), f.mounted ? QVariant(freeOn(QString(), f.folder, f.size)) : QVariant::fromValue(nullptr) },
        { QStringLiteral("mounted"), f.mounted },
        { QStringLiteral("mountPath"), f.mounted ? f.folder : QString() },
        { QStringLiteral("readOnly"), false },
        { QStringLiteral("vendor"), f.vendor },
        { QStringLiteral("model"), f.model },
        { QStringLiteral("connection"), f.connection },
    };
}

QVariantList AppDrives::list() const
{
    QVariantList out;
    for (const Fake &f : m_fakes)
        if (f.plugged)
            out << fakeInfo(f);
    if (!m_real)
        return out;
    for (const QVariant &v : Drives::instance()->drives() + Drives::instance()->blankDrives()) {
        const QVariantMap d = v.toMap();
        if (!d.value(QStringLiteral("removable")).toBool())
            continue;
        if (m_testing && d.value(QStringLiteral("connection")) != QLatin1String("loop"))
            continue;
        const bool mounted = d.value(QStringLiteral("mounted")).toBool();
        const QString mountPath = d.value(QStringLiteral("mountPath")).toString();
        QVariant free = QVariant::fromValue(nullptr);
        if (mounted) {
            const QStorageInfo s(mountPath);
            if (s.isValid())
                free = s.bytesAvailable();
        }
        out << QVariantMap {
            { QStringLiteral("id"), d.value(QStringLiteral("id")) },
            { QStringLiteral("name"), d.value(QStringLiteral("name")) },
            { QStringLiteral("device"), d.value(QStringLiteral("device")) },
            { QStringLiteral("label"), d.value(QStringLiteral("label")) },
            { QStringLiteral("uuid"), d.value(QStringLiteral("uuid")) },
            { QStringLiteral("fsType"), d.value(QStringLiteral("fsType")) },
            { QStringLiteral("size"), d.value(QStringLiteral("size")) },
            { QStringLiteral("free"), free },
            { QStringLiteral("mounted"), mounted },
            { QStringLiteral("mountPath"), mounted ? mountPath : QString() },
            { QStringLiteral("readOnly"), d.value(QStringLiteral("readOnly")) },
            { QStringLiteral("vendor"), d.value(QStringLiteral("vendor")) },
            { QStringLiteral("model"), d.value(QStringLiteral("model")) },
            { QStringLiteral("connection"), d.value(QStringLiteral("connection")) },
        };
    }
    return out;
}

QStringList AppDrives::mountPaths() const
{
    QStringList out;
    for (const QVariant &v : list()) {
        const QVariantMap d = v.toMap();
        if (d.value(QStringLiteral("mounted")).toBool() && !d.value(QStringLiteral("mountPath")).toString().isEmpty())
            out << d.value(QStringLiteral("mountPath")).toString();
    }
    return out;
}

QVariantMap AppDrives::find(const QString &id) const
{
    for (const QVariant &v : list())
        if (v.toMap().value(QStringLiteral("id")) == id)
            return v.toMap();
    return {};
}

AppDrives::Fake *AppDrives::fake(const QString &id)
{
    for (Fake &f : m_fakes)
        if (f.id == id)
            return &f;
    return nullptr;
}

AppDrives::Drive AppDrives::driveFor(const QString &path) const
{
    const QString p = QDir::cleanPath(path);
    Drive best;
    int longest = -1;
    for (const QVariant &v : list()) {
        const QVariantMap d = v.toMap();
        const QString mp = QDir::cleanPath(d.value(QStringLiteral("mountPath")).toString());
        if (!d.value(QStringLiteral("mounted")).toBool() || mp.isEmpty() || mp == QLatin1String("."))
            continue;
        if ((p == mp || p.startsWith(mp + QLatin1Char('/'))) && mp.size() > longest) {
            longest = int(mp.size());
            best.info = d;
        }
    }
    if (!best.info.isEmpty())
        for (const Fake &f : m_fakes)
            if (f.id == best.info.value(QStringLiteral("id"))) {
                best.speed = f.speed;
                best.size = f.size;
                best.folder = f.folder;
            }
    return best;
}

void AppDrives::changed()
{
    const QVariantList now = list();
    m_watchers.removeAll(nullptr);
    const auto watchers = m_watchers;
    for (const QPointer<QObject> &w : watchers) {
        auto *watch = qobject_cast<AppDrivesWatch *>(w.data());
        if (!watch || !watch->fn.isCallable())
            continue;
        const QJSValue e = watch->fn.call({ m_engine->toScriptValue(now) });
        if (e.isError())
            reportCallbackError(e);
    }
}

QObject *AppDrives::watch(const QJSValue &fn)
{
    auto *w = new AppDrivesWatch(this);
    w->fn = fn;
    QJSEngine::setObjectOwnership(w, QJSEngine::CppOwnership);
    m_watchers << w;
    return w;
}

QJSValue AppDrives::pending(QJSValue *resolve)
{
    QJSValue d = HttpCore::deferred(m_engine);
    *resolve = d.property(QStringLiteral("resolve"));
    return d.property(QStringLiteral("promise"));
}

void AppDrives::call(QJSValue fn, QJSValue resolve, const QVariantMap &result)
{
    const QJSValue value = m_engine->toScriptValue(result);
    if (fn.isCallable()) {
        const QJSValue e = fn.call({ value });
        if (e.isError())
            reportCallbackError(e);
    }
    resolve.call({ value });
}

QJSValue AppDrives::answerLater(const QVariantMap &result, const QJSValue &fn)
{
    QJSValue resolve;
    const QJSValue promise = pending(&resolve);
    QTimer::singleShot(0, this, [this, fn, resolve, result]() { call(fn, resolve, result); });
    return promise;
}

namespace {
// "not plugged in" or "not removable": why an id isn't one of App.drives'
QString notOurs(const QString &id)
{
    if (!Drives::instance()->drive(id).isEmpty())
        return QStringLiteral("not allowed: it isn't a removable drive");
    return QStringLiteral("the drive was unplugged (or there's no drive \"%1\")").arg(id);
}
QString busy(const QString &error)
{
    return error.contains(QLatin1String("still in use")) ? QStringLiteral("busy: ") + error : error;
}
} // namespace

QJSValue AppDrives::mount(const QString &id, const QJSValue &done)
{
    if (Fake *f = fake(id)) {
        if (!f->plugged)
            return answerLater(failed(QStringLiteral("the drive was unplugged (or there's no drive \"%1\")").arg(id)), done);
        if (f->fsType.isEmpty())
            return answerLater(failed(QStringLiteral("%1 isn't formatted: format it first").arg(f->label.isEmpty() ? QStringLiteral("USB Drive") : f->label)), done);
        if (!f->mounted) {
            f->mounted = true;
            changed();
        }
        return answerLater(fine({ { QStringLiteral("mountPath"), f->folder } }), done);
    }
    const QVariantMap d = find(id);
    if (d.isEmpty())
        return answerLater(failed(notOurs(id)), done);
    if (d.value(QStringLiteral("fsType")).toString().isEmpty())
        return answerLater(failed(QStringLiteral("%1 isn't formatted: format it first").arg(d.value(QStringLiteral("name")).toString())), done);
    QJSValue resolve;
    const QJSValue promise = pending(&resolve);
    Drives::instance()->mount(id, [this, done, resolve](bool ok, const QString &pathOrError) {
        call(done, resolve, ok ? fine({ { QStringLiteral("mountPath"), pathOrError } }) : failed(pathOrError));
    });
    return promise;
}

QJSValue AppDrives::unmount(const QString &id, const QJSValue &done)
{
    if (Fake *f = fake(id)) {
        if (!f->plugged)
            return answerLater(failed(QStringLiteral("the drive was unplugged (or there's no drive \"%1\")").arg(id)), done);
        if (f->mounted) {
            f->mounted = false;
            changed();
        }
        return answerLater(fine(), done);
    }
    const QVariantMap d = find(id);
    if (d.isEmpty())
        return answerLater(failed(notOurs(id)), done);
    QJSValue resolve;
    const QJSValue promise = pending(&resolve);
    const QString mountPath = d.value(QStringLiteral("mountPath")).toString();
    QThread *t = QThread::create([mountPath]() { if (!mountPath.isEmpty()) syncFolder(mountPath); });
    connect(t, &QThread::finished, this, [this, t, id, done, resolve]() {
        t->deleteLater();
        Drives::instance()->unmount(id, [this, done, resolve](bool ok, const QString &error) {
            call(done, resolve, ok ? fine() : failed(busy(error)));
        });
    });
    t->start();
    return promise;
}

QJSValue AppDrives::eject(const QString &id, const QJSValue &done)
{
    if (Fake *f = fake(id)) {
        if (!f->plugged)
            return answerLater(failed(QStringLiteral("the drive was unplugged (or there's no drive \"%1\")").arg(id)), done);
        f->mounted = false;
        f->plugged = false;
        changed();
        return answerLater(fine(), done);
    }
    const QVariantMap d = find(id);
    if (d.isEmpty())
        return answerLater(failed(notOurs(id)), done);
    QJSValue resolve;
    const QJSValue promise = pending(&resolve);
    const QString mountPath = d.value(QStringLiteral("mountPath")).toString();
    QThread *t = QThread::create([mountPath]() { if (!mountPath.isEmpty()) syncFolder(mountPath); });
    connect(t, &QThread::finished, this, [this, t, id, done, resolve]() {
        t->deleteLater();
        Drives::instance()->eject(id, [this, done, resolve](bool ok, const QString &error) {
            call(done, resolve, ok ? fine() : failed(busy(error)));
        });
    });
    t->start();
    return promise;
}

QJSValue AppDrives::format(const QString &id, const QJSValue &options, const QJSValue &done)
{
    QJSValue fn = done;
    if (options.isCallable())
        fn = options;
    const QVariantMap o = plainMap(options);
    const QString type = o.value(QStringLiteral("type"), QStringLiteral("vfat")).toString().toLower();
    static const QStringList types { QStringLiteral("vfat"), QStringLiteral("exfat"), QStringLiteral("ntfs"), QStringLiteral("ext4") };
    if (!types.contains(type))
        return answerLater(failed(QStringLiteral("a drive is formatted as vfat (FAT32), exfat, ntfs or ext4, not \"%1\"").arg(type)), fn);
    QString label = o.value(QStringLiteral("label")).toString();
    const QString why = labelProblem(type, &label);
    if (!why.isEmpty())
        return answerLater(failed(why), fn);

    if (Fake *f = fake(id)) {
        if (!f->plugged)
            return answerLater(failed(QStringLiteral("the drive was unplugged (or there's no drive \"%1\")").arg(id)), fn);
        QDir(f->folder).removeRecursively();
        QDir().mkpath(f->folder);
        f->label = label;
        f->fsType = type;
        f->mounted = false;
        const QByteArray h = QCryptographicHash::hash((f->id + QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)).toUtf8(),
                                                      QCryptographicHash::Sha1).toHex().toUpper();
        f->uuid = type == QLatin1String("vfat") ? QString::fromLatin1(h.left(4) + '-' + h.mid(4, 4)) : QString::fromLatin1(h.left(16));
        changed();
        return answerLater(fine(), fn);
    }
    const QVariantMap d = find(id);
    if (d.isEmpty())
        return answerLater(failed(notOurs(id)), fn);
    QJSValue resolve;
    const QJSValue promise = pending(&resolve);
    Drives::instance()->format(id, type, label, [this, fn, resolve](bool ok, const QString &error) {
        call(fn, resolve, ok ? fine() : failed(busy(error)));
    });
    return promise;
}

QJSValue AppDrives::copyFiles(const QJSValue &jobs, const QJSValue &options, const QJSValue &progress, const QJSValue &done)
{
    // (jobs, progress), (jobs, options, progress), (jobs, options, progress, done)
    QJSValue onProgress = progress, fn = done;
    QVariantMap o;
    if (options.isCallable()) {
        onProgress = options;
        fn = progress;
    } else {
        o = plainMap(options);
    }
    auto refuse = [this, &fn](const QString &error) {
        QVariantMap r = failed(error);
        r.insert(QStringLiteral("copied"), 0);
        r.insert(QStringLiteral("skipped"), 0);
        r.insert(QStringLiteral("bytes"), 0);
        r.insert(QStringLiteral("cancelled"), false);
        r.insert(QStringLiteral("failed"), QVariantList());
        return answerLater(r, fn);
    };
    if (!jobs.isArray())
        return refuse(QStringLiteral("copyFiles takes a list of { from, to }"));

    CopyPlan plan;
    plan.skipSame = o.value(QStringLiteral("skipSame"), true).toBool();
    plan.keepTimes = o.value(QStringLiteral("keepTimes"), true).toBool();
    plan.checkRoom = o.value(QStringLiteral("checkRoom"), true).toBool();
    QHash<QString, int> driveIndex;
    QSet<QString> targets;
    const int n = jobs.property(QStringLiteral("length")).toInt();
    for (int i = 0; i < n; ++i) {
        const QVariantMap job = jobs.property(quint32(i)).toVariant().toMap();
        CopyJob j;
        j.from = expand(job.value(QStringLiteral("from")).toString());
        j.to = QDir::cleanPath(expand(job.value(QStringLiteral("to")).toString()));
        const QFileInfo from(j.from);
        if (j.from.isEmpty() || !from.isFile())
            return refuse(QStringLiteral("there's no such file: %1").arg(j.from.isEmpty() ? QStringLiteral("(no from)") : j.from));
        if (!QDir::isAbsolutePath(j.to))
            return refuse(QStringLiteral("\"to\" is a whole path on the drive (/media/...): %1").arg(j.to));
        if (targets.contains(j.to))
            return refuse(QStringLiteral("two files are copied to %1").arg(j.to));
        targets.insert(j.to);
        const Drive d = driveFor(j.to);
        if (d.info.isEmpty())
            return refuse(QStringLiteral("not allowed: %1 isn't on a mounted removable drive").arg(j.to));
        if (d.info.value(QStringLiteral("readOnly")).toBool())
            return refuse(QStringLiteral("%1 is read-only").arg(d.info.value(QStringLiteral("name")).toString()));
        j.size = from.size();
        j.mtime = from.lastModified().toMSecsSinceEpoch();
        const QString mountPath = d.info.value(QStringLiteral("mountPath")).toString();
        if (isFat(d.info.value(QStringLiteral("fsType")).toString())) {
            if (j.size >= FatLimit)
                return refuse(QStringLiteral("%1 is %2: FAT32 can't hold a file of 4 GB or more").arg(j.from, sizeText(j.size)));
            const QString why = fatNameProblem(j.to.mid(mountPath.size()));
            if (!why.isEmpty())
                return refuse(QStringLiteral("%1 can't go on a FAT drive: %2").arg(j.to, why));
        }
        const QString id = d.info.value(QStringLiteral("id")).toString();
        if (!driveIndex.contains(id)) {
            driveIndex.insert(id, int(plan.drives.size()));
            CopyDrive cd;
            cd.name = d.info.value(QStringLiteral("name")).toString();
            cd.mountPath = mountPath;
            cd.fakeFolder = d.folder;
            cd.fakeSize = d.size;
            cd.speed = d.speed;
            plan.drives << cd;
        }
        j.drive = driveIndex.value(id);
        plan.jobs << j;
    }

    QJSValue resolve;
    const QJSValue promise = pending(&resolve);
    auto flag = std::make_shared<std::atomic_bool>(false);
    m_copies << flag;
    auto result = std::make_shared<QVariantMap>();
    QPointer<AppDrives> self(this);
    Progress said = [self, onProgress](const QVariantMap &p) {
        if (!onProgress.isCallable())
            return;
        QMetaObject::invokeMethod(self.data(), [self, onProgress, p]() {
            if (!self)
                return;
            const QJSValue e = QJSValue(onProgress).call({ self->m_engine->toScriptValue(p) });
            if (e.isError())
                reportCallbackError(e);
        }, Qt::QueuedConnection);
    };
    QThread *t = QThread::create([plan, flag, said, result]() { *result = runCopy(plan, *flag, said); });
    connect(t, &QThread::finished, this, [this, t, flag, result, fn, resolve]() {
        t->deleteLater();
        m_copies.removeAll(flag);
        // (after the progress that's on its way)
        QTimer::singleShot(0, this, [this, fn, resolve, result]() { call(fn, resolve, *result); });
    });
    t->start();
    return promise;
}

bool AppDrives::cancel()
{
    for (const auto &flag : std::as_const(m_copies))
        *flag = true;
    return !m_copies.isEmpty();
}

QString AppDrives::testFake(const QVariantMap &options)
{
    Fake f;
    f.id = QStringLiteral("fake-%1").arg(m_fakes.size() + 1);
    f.label = options.value(QStringLiteral("label"), QStringLiteral("CAR USB")).toString();
    f.fsType = options.value(QStringLiteral("fsType"), QStringLiteral("vfat")).toString();
    f.size = options.contains(QStringLiteral("size")) ? qint64(options.value(QStringLiteral("size")).toDouble()) : 1000000000LL;
    f.speed = qint64(options.value(QStringLiteral("speed")).toDouble());
    f.mounted = options.value(QStringLiteral("mounted"), true).toBool() && !f.fsType.isEmpty();
    f.vendor = options.value(QStringLiteral("vendor"), QStringLiteral("SanDisk")).toString();
    f.model = options.value(QStringLiteral("model"), QStringLiteral("Cruzer Blade")).toString();
    f.connection = options.value(QStringLiteral("connection"), QStringLiteral("usb")).toString();
    f.device = QStringLiteral("/dev/sd%11").arg(QChar(QLatin1Char('x' + qMin<int>(m_fakes.size(), 2))));
    const QByteArray h = QCryptographicHash::hash(f.id.toUtf8() + f.label.toUtf8(), QCryptographicHash::Sha1).toHex().toUpper();
    f.uuid = options.value(QStringLiteral("uuid"), f.fsType == QLatin1String("vfat") ? QString::fromLatin1(h.left(4) + '-' + h.mid(4, 4))
                                                                                     : QString::fromLatin1(h.left(16))).toString();
    // where a desktop mounts it: Test.folder/media/<label>
    QString name = f.label.isEmpty() ? QStringLiteral("disk") : f.label;
    name.replace(QLatin1Char('/'), QLatin1Char('_'));
    const QString media = QDir(AppSystem::testFolder()).filePath(QStringLiteral("media"));
    f.folder = QDir(media).filePath(name);
    for (int k = 1; QFileInfo::exists(f.folder); ++k)
        f.folder = QDir(media).filePath(QStringLiteral("%1%2").arg(name).arg(k));
    QDir().mkpath(f.folder);
    m_fakes << f;
    changed();
    return f.id;
}

bool AppDrives::testPlug(const QString &id, bool in)
{
    Fake *f = fake(id);
    if (!f || f->plugged == in)
        return false;
    f->plugged = in;
    f->mounted = in && !f->fsType.isEmpty();
    changed();
    return true;
}
