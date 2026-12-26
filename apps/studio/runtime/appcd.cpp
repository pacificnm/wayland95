#include "appcd.h"

#include "apphttp.h"
#include "appsystem.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJSEngine>
#include <QRegularExpression>
#include <QUrl>
#include <QtMath>

using CdRead::Disc;
using CdRead::Drive;
using CdRead::Track;

namespace {

QVariantMap failed(const QString &error)
{
    return { { QStringLiteral("ok"), false }, { QStringLiteral("error"), error } };
}

QVariantMap toMap(const Drive &d)
{
    return { { QStringLiteral("id"), d.id }, { QStringLiteral("device"), d.device }, { QStringLiteral("vendor"), d.vendor },
             { QStringLiteral("model"), d.model }, { QStringLiteral("state"), d.state }, { QStringLiteral("problem"), d.problem } };
}

QVariantList toList(const QList<Drive> &drives)
{
    QVariantList l;
    for (const Drive &d : drives)
        l << toMap(d);
    return l;
}

QVariantMap toMap(const Disc &d)
{
    if (!d.error.isEmpty())
        return failed(d.error);
    QVariantList tracks;
    for (const Track &t : d.tracks)
        tracks << QVariantMap { { QStringLiteral("number"), t.number }, { QStringLiteral("audio"), t.audio }, { QStringLiteral("start"), t.start },
                                { QStringLiteral("sectors"), t.sectors }, { QStringLiteral("duration"), qRound(t.sectors * 1000.0 / CdRead::SectorsPerSecond) } };
    return { { QStringLiteral("ok"), true }, { QStringLiteral("error"), QString() }, { QStringLiteral("discId"), d.discId() },
             { QStringLiteral("toc"), d.toc() }, { QStringLiteral("mcn"), d.mcn },
             { QStringLiteral("cdText"), d.cdText.isEmpty() ? QVariant::fromValue(nullptr) : QVariant(d.cdText) }, { QStringLiteral("tracks"), tracks } };
}

QVariantMap toMap(const CdRead::RipResult &r, const QString &path)
{
    return { { QStringLiteral("ok"), r.ok }, { QStringLiteral("error"), r.error }, { QStringLiteral("cancelled"), r.cancelled },
             { QStringLiteral("path"), path }, { QStringLiteral("bytes"), r.bytes }, { QStringLiteral("duration"), r.duration },
             { QStringLiteral("crc"), r.crc }, { QStringLiteral("badSectors"), r.badSectors }, { QStringLiteral("rereads"), r.rereads } };
}

bool hasMusic(const QString &state) { return state == QLatin1String("audio") || state == QLatin1String("mixed"); }

bool same(const QList<Drive> &a, const QList<Drive> &b) { return toList(a) == toList(b); }

} // namespace

AppCd::AppCd(QJSEngine *engine, bool testing, QObject *parent)
    : QObject(parent), m_engine(engine), m_testing(testing), m_real(!testing || qEnvironmentVariableIsSet("W95_CD_REAL"))
{
    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &AppCd::poll);
}

AppCd::~AppCd()
{
    // (a rip takes its unfinished file away with it)
    for (const Job &j : std::as_const(m_jobs))
        *j.cancel = true;
    for (const Job &j : std::as_const(m_jobs)) {
        if (j.thread)
            j.thread->wait(20000);
    }
}

// ------------------------------------------------------------------ the drives

AppCd::Fake *AppCd::fake(const QString &id)
{
    for (Fake &f : m_fakes)
        if (f.drive.id == id)
            return &f;
    return nullptr;
}

bool AppCd::ripping(const QString &id) const
{
    for (const Job &j : m_jobs)
        if (j.rip && j.drive == id)
            return true;
    return false;
}

QList<Drive> AppCd::now()
{
    QList<Drive> list;
    for (const Fake &f : std::as_const(m_fakes))
        list << f.drive;
    // (one that's ripping isn't asked anything: it's as it was)
    if (m_real)
        list << CdRead::drives(m_jobs.isEmpty() ? QList<Drive>() : m_known);
    return list;
}

QVariantList AppCd::drives()
{
    // (while it's watched the list is kept, and nothing has to wait for a drive)
    if (!m_timer.isActive())
        m_known = now();
    return toList(m_known);
}

QObject *AppCd::watch(const QJSValue &fn)
{
    auto *w = new AppCdWatch(this);
    w->fn = fn;
    QJSEngine::setObjectOwnership(w, QJSEngine::CppOwnership);
    m_watchers << w;
    if (!m_timer.isActive()) {
        m_known = now();
        m_timer.start();
    }
    return w;
}

void AppCd::poll()
{
    m_watchers.removeAll(nullptr);
    if (m_watchers.isEmpty()) {
        m_timer.stop();
        return;
    }
    if (m_polling || !m_real)
        return;
    for (const Job &j : std::as_const(m_jobs))
        if (!fake(j.drive))
            return; // (a drive does one thing at a time)
    m_polling = true;
    auto found = std::make_shared<QList<Drive>>();
    const QList<Drive> known = m_known;
    start(QString(), false, [found, known](const std::atomic_bool &) { *found = CdRead::drives(known); }, [this, found]() {
        m_polling = false;
        QList<Drive> list;
        for (const Fake &f : std::as_const(m_fakes))
            list << f.drive;
        changed(list + *found);
    });
}

void AppCd::changed(const QList<Drive> &list)
{
    if (same(list, m_known))
        return;
    m_known = list;
    const QVariantList now = toList(list);
    m_watchers.removeAll(nullptr);
    const auto watchers = m_watchers;
    for (const QPointer<QObject> &w : watchers) {
        auto *watch = qobject_cast<AppCdWatch *>(w.data());
        if (!watch || !watch->fn.isCallable())
            continue;
        const QJSValue e = QJSValue(watch->fn).call({ m_engine->toScriptValue(now) });
        if (e.isError())
            reportCallbackError(e);
    }
}

QString AppCd::device(const QString &id) const
{
    // (only a CD drive's own name: never another path)
    static const QRegularExpression name(QStringLiteral("^sr[0-9]+$"));
    return m_real && name.match(id).hasMatch() && QFileInfo::exists(QStringLiteral("/sys/class/block/") + id) ? QStringLiteral("/dev/") + id : QString();
}

// ------------------------------------------------------------------ answers

std::shared_ptr<std::atomic_bool> AppCd::start(const QString &drive, bool rip, const std::function<void(const std::atomic_bool &)> &work,
                                               const std::function<void()> &done)
{
    auto cancel = std::make_shared<std::atomic_bool>(false);
    QThread *t = QThread::create([work, cancel]() { work(*cancel); });
    m_jobs << Job { t, cancel, drive, rip };
    connect(t, &QThread::finished, this, [this, t, cancel, done]() {
        m_jobs.removeIf([&cancel](const Job &j) { return j.cancel == cancel; });
        t->deleteLater();
        done();
    });
    t->start();
    return cancel;
}

void AppCd::call(QJSValue fn, QJSValue resolve, const QVariantMap &result)
{
    const QJSValue value = m_engine->toScriptValue(result);
    if (fn.isCallable()) {
        const QJSValue e = fn.call({ value });
        if (e.isError())
            reportCallbackError(e);
    }
    resolve.call({ value });
}

QJSValue AppCd::answerLater(const QVariantMap &result, const QJSValue &fn)
{
    const QJSValue d = HttpCore::deferred(m_engine);
    const QJSValue resolve = d.property(QStringLiteral("resolve"));
    QTimer::singleShot(0, this, [this, fn, resolve, result]() { call(fn, resolve, result); });
    return d.property(QStringLiteral("promise"));
}

static QString noDrive(const QString &id)
{
    return QStringLiteral("the CD drive was unplugged (or there's no drive \"%1\")").arg(id);
}
static QString noCd(const QString &state)
{
    return state == QLatin1String("open") ? QStringLiteral("the drive is open")
        : state == QLatin1String("data") ? QStringLiteral("there's no music on it (a data disc)") : QStringLiteral("there's no CD in the drive");
}

QJSValue AppCd::read(const QString &id, const QJSValue &done)
{
    if (Fake *f = fake(id))
        return answerLater(hasMusic(f->drive.state) ? toMap(f->disc) : failed(noCd(f->drive.state)), done);
    const QString dev = device(id);
    if (dev.isEmpty())
        return answerLater(failed(noDrive(id)), done);
    if (ripping(id))
        return answerLater(failed(QStringLiteral("busy: the drive is ripping a track")), done);
    const QJSValue d = HttpCore::deferred(m_engine);
    const QJSValue resolve = d.property(QStringLiteral("resolve"));
    auto disc = std::make_shared<Disc>();
    start(id, false, [disc, dev](const std::atomic_bool &cancel) { *disc = CdRead::read(dev, cancel); },
          [this, disc, done, resolve]() { call(done, resolve, toMap(*disc)); });
    return d.property(QStringLiteral("promise"));
}

QJSValue AppCd::eject(const QString &id, const QJSValue &done)
{
    if (ripping(id))
        return answerLater(failed(QStringLiteral("busy: the drive is ripping a track")), done);
    if (Fake *f = fake(id)) {
        *f->in = false;
        f->drive.state = QStringLiteral("open");
        // (told on the next turn, as a real drive is)
        QTimer::singleShot(0, this, [this]() { changed(now()); });
        return answerLater({ { QStringLiteral("ok"), true }, { QStringLiteral("error"), QString() } }, done);
    }
    const QString dev = device(id);
    if (dev.isEmpty())
        return answerLater(failed(noDrive(id)), done);
    const QJSValue d = HttpCore::deferred(m_engine);
    const QJSValue resolve = d.property(QStringLiteral("resolve"));
    auto error = std::make_shared<QString>();
    start(id, false, [error, dev](const std::atomic_bool &) { *error = CdRead::eject(dev); }, [this, error, done, resolve]() {
        call(done, resolve, { { QStringLiteral("ok"), error->isEmpty() }, { QStringLiteral("error"), *error } });
    });
    return d.property(QStringLiteral("promise"));
}

// ------------------------------------------------------------------ ripping

QJSValue AppCd::rip(const QString &id, int number, const QString &to, const QJSValue &options, const QJSValue &progress, const QJSValue &done)
{
    // (id, track, path, progress), (..., options, progress), (..., options, progress, done)
    QJSValue onProgress = progress, fn = done;
    bool careful = true;
    if (options.isCallable()) {
        onProgress = options;
        fn = progress;
    } else if (options.isObject() && options.hasProperty(QStringLiteral("careful"))) {
        careful = options.property(QStringLiteral("careful")).toBool();
    }
    QString path = to.trimmed();
    if (path.startsWith(QLatin1String("file://")))
        path = QUrl(path).toLocalFile();
    path = AppSystem::expand(path);
    auto refuse = [&](const QString &error) {
        CdRead::RipResult r;
        r.error = error;
        return answerLater(toMap(r, path), fn);
    };
    if (path.isEmpty() || !QDir::isAbsolutePath(path) || QFileInfo(path).isDir())
        return refuse(QStringLiteral("rip writes to a file: give its whole path (~/Music/01.wav)"));
    path = QDir::cleanPath(path);
    if (m_testing && !path.startsWith(QDir(AppSystem::testFolder()).absolutePath() + QLatin1Char('/')))
        return refuse(QStringLiteral("a test rips only into Test.folder: %1").arg(path));

    Fake *f = fake(id);
    const QString dev = f ? QString() : device(id);
    if (!f && dev.isEmpty())
        return refuse(noDrive(id));
    if (ripping(id))
        return refuse(QStringLiteral("busy: the drive is ripping a track"));
    if (f && !hasMusic(f->drive.state))
        return refuse(noCd(f->drive.state));

    const QJSValue d = HttpCore::deferred(m_engine);
    const QJSValue resolve = d.property(QStringLiteral("resolve"));
    auto said = [this, onProgress](const CdRead::RipProgress &p) {
        if (!onProgress.isCallable())
            return;
        // (this waits for its threads before it goes, so it's here)
        QMetaObject::invokeMethod(this, [this, onProgress, p]() {
            const QJSValue e = QJSValue(onProgress).call({ m_engine->toScriptValue(QVariantMap {
                { QStringLiteral("fraction"), p.fraction }, { QStringLiteral("speed"), p.speed }, { QStringLiteral("rereads"), p.rereads } }) });
            if (e.isError())
                reportCallbackError(e);
        }, Qt::QueuedConnection);
    };
    auto pick = [number](const Disc &disc, Track *track) {
        for (const Track &t : disc.tracks)
            if (t.number == number) {
                *track = t;
                return t.audio ? QString() : QStringLiteral("track %1 is data, not music").arg(number);
            }
        return QStringLiteral("there's no track %1 on the CD").arg(number);
    };
    auto result = std::make_shared<CdRead::RipResult>();
    std::function<void(const std::atomic_bool &)> work;
    if (f) {
        const Disc disc = f->disc;
        const QVariantMap o = f->options;
        const auto in = f->in;
        work = [=](const std::atomic_bool &cancel) {
            Track t;
            result->error = pick(disc, &t);
            if (!result->error.isEmpty())
                return;
            const int bad = o.value(QStringLiteral("badSectors")).toMap().value(QString::number(number)).toInt();
            bool unreadable = false;
            for (const QVariant &v : o.value(QStringLiteral("unreadable")).toList())
                unreadable = unreadable || v.toInt() == number;
            const double speed = o.value(QStringLiteral("speed")).toDouble();
            QByteArray sector(CdRead::SectorBytes, '\0');
            QElapsedTimer clock;
            clock.start();
            int at = 0;
            // a tone of its own for each track: 220 Hz, 330, 440...
            *result = CdRead::writeWav([&](bool *isBad, int *rereads, QString *error) -> const char * {
                if (!*in) {
                    *error = QStringLiteral("the CD was taken out");
                    return nullptr;
                }
                if (unreadable && at >= t.sectors / 2)
                    return nullptr;
                auto *s = reinterpret_cast<qint16 *>(sector.data());
                for (int i = 0; i < 588; ++i)
                    s[2 * i] = s[2 * i + 1] = qint16(9000 * qSin(2 * M_PI * 110 * (number + 1) * (qint64(at) * 588 + i) / 44100.0));
                *isBad = at < bad;
                *rereads += *isBad;
                ++at;
                if (speed > 0) {
                    const qint64 due = qint64(at * 1000.0 / CdRead::SectorsPerSecond / speed);
                    if (due > clock.elapsed())
                        QThread::msleep(ulong(qMin<qint64>(due - clock.elapsed(), 100)));
                }
                return sector.constData();
            }, t.sectors, path, cancel, said);
        };
    } else {
        work = [=](const std::atomic_bool &cancel) {
            Track t;
            const Disc disc = CdRead::toc(dev, cancel);
            result->error = disc.error.isEmpty() ? pick(disc, &t) : disc.error;
            if (result->error.isEmpty())
                *result = CdRead::rip(dev, t, path, careful, cancel, said);
        };
    }
    start(id, true, work, [this, result, path, fn, resolve]() {
        // (after the progress that's on its way)
        QTimer::singleShot(0, this, [this, result, path, fn, resolve]() { call(fn, resolve, toMap(*result, path)); });
    });
    return d.property(QStringLiteral("promise"));
}

bool AppCd::cancel()
{
    bool any = false;
    for (const Job &j : std::as_const(m_jobs))
        if (j.rip) {
            *j.cancel = true;
            any = true;
        }
    return any;
}

// ------------------------------------------------------------------ a test's

QString AppCd::load(Fake *f, const QVariantMap &options)
{
    Disc disc;
    int at = CdRead::LeadIn;
    int number = 1;
    const QVariantList tracks = options.value(QStringLiteral("tracks")).toList();
    for (const QVariant &v : tracks) {
        const int sectors = qRound(v.toDouble() * CdRead::SectorsPerSecond / 1000.0);
        if (sectors < 1 || number > 98)
            return QStringLiteral("tracks is a list of lengths in ms, 98 at most: [4000, 5000]");
        disc.tracks << Track { number++, true, at, 0 };
        at += sectors;
    }
    if (options.value(QStringLiteral("data")).toBool()) {
        if (!disc.tracks.isEmpty())
            at += CdRead::SessionGap;
        disc.tracks << Track { number, false, at, 0 };
        at += 10 * CdRead::SectorsPerSecond;
    }
    disc.leadOut = at;
    CdRead::setLengths(&disc);
    disc.mcn = options.value(QStringLiteral("mcn")).toString();
    const QVariantMap text = options.value(QStringLiteral("cdText")).toMap();
    if (!text.isEmpty()) {
        QVariantList names;
        const QVariantList given = text.value(QStringLiteral("tracks")).toList();
        for (int i = 0; i < disc.tracks.size(); ++i) {
            const QVariantMap t = given.value(i).toMap();
            names << QVariantMap { { QStringLiteral("title"), t.value(QStringLiteral("title")).toString() }, { QStringLiteral("artist"), t.value(QStringLiteral("artist")).toString() } };
        }
        disc.cdText = { { QStringLiteral("title"), text.value(QStringLiteral("title")).toString() },
                        { QStringLiteral("artist"), text.value(QStringLiteral("artist")).toString() }, { QStringLiteral("tracks"), names } };
    }
    if (f->in)
        *f->in = false;
    f->in = std::make_shared<std::atomic_bool>(true);
    f->disc = disc;
    f->options = options;
    f->drive.state = disc.tracks.isEmpty() ? QStringLiteral("empty") : tracks.isEmpty() ? QStringLiteral("data")
        : disc.tracks.last().audio ? QStringLiteral("audio") : QStringLiteral("mixed");
    return QString();
}

QString AppCd::testFake(const QVariantMap &options)
{
    Fake f;
    f.drive.id = QStringLiteral("fake-cd-%1").arg(m_fakes.size() + 1);
    f.drive.device = QStringLiteral("/dev/") + f.drive.id;
    f.drive.vendor = options.value(QStringLiteral("vendor"), QStringLiteral("HL-DT-ST")).toString();
    f.drive.model = options.value(QStringLiteral("model"), QStringLiteral("DVDRAM GP65")).toString();
    const QString why = load(&f, options);
    if (!why.isEmpty()) {
        m_engine->throwError(QStringLiteral("Test.fakeCd: ") + why);
        return QString();
    }
    m_fakes << f;
    changed(now());
    return f.drive.id;
}

QString AppCd::testInsert(const QString &id, const QJSValue &cd)
{
    Fake *f = fake(id);
    if (!f)
        return QStringLiteral("no made-up CD drive %1").arg(id);
    const QString why = load(f, cd.isObject() ? cd.toVariant().toMap() : QVariantMap());
    if (why.isEmpty())
        changed(now());
    return why;
}
