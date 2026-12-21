#include "apptabs.h"

#include "appaudiotools.h"
#include "apphttp.h"
#include "tabengine/TabFile.h"
#include "tabengine/TabInfo.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>

#include <exception>

namespace {

QString text(const std::string &s) { return QString::fromStdString(s); }

} // namespace

AppTabs::AppTabs(QJSEngine *engine, QObject *parent) : QObject(parent), m_engine(engine)
{
    m_imports.setMaxThreadCount(1);
    m_single.setMaxThreadCount(1);
}

AppTabs::~AppTabs()
{
    for (auto &[id, job] : m_jobs)
        *job.cancel = true;
    m_single.clear();
    m_imports.waitForDone();
    m_single.waitForDone();
}

QStringList AppTabs::formats() const
{
    return { QStringLiteral("gp3"), QStringLiteral("gp4"), QStringLiteral("gp5"), QStringLiteral("gpx"),
             QStringLiteral("gp"), QStringLiteral("musicxml"), QStringLiteral("xml"), QStringLiteral("mxl") };
}

QString AppTabs::patterns() const
{
    return QStringLiteral("*.gp *.gpx *.gp5 *.gp4 *.gp3 *.musicxml *.mxl *.xml");
}

bool AppTabs::isTabFile(const QString &path) const
{
    return formats().contains(QFileInfo(path).suffix().toLower());
}

QVariantMap AppTabs::readFile(const QString &path)
{
    const QFileInfo file(path);
    QVariantMap r{ { QStringLiteral("ok"), false }, { QStringLiteral("error"), QString() }, { QStringLiteral("path"), path },
                   { QStringLiteral("format"), QString() }, { QStringLiteral("size"), file.isFile() ? double(file.size()) : 0.0 },
                   { QStringLiteral("modified"), file.exists() ? file.lastModified().toString(Qt::ISODate) : QString() } };
    tabengine::TabFileResult read;
    try {
        read = tabengine::readTabFile(QFile::encodeName(path).toStdString(), { true });
    } catch (const std::exception &) { // out of memory, on a file made to use it up
        read = {};
        read.error = "the file can't be read";
    }
    r[QStringLiteral("format")] = text(read.format);
    if (!read.score) {
        r[QStringLiteral("error")] = text(read.error);
        return r;
    }
    r[QStringLiteral("ok")] = true;
    describe(*read.score, r);
    return r;
}

void AppTabs::describe(const tabengine::Score &s, QVariantMap &r)
{
    r[QStringLiteral("title")] = text(s.title);
    r[QStringLiteral("subtitle")] = text(s.subtitle);
    r[QStringLiteral("artist")] = text(s.artist);
    r[QStringLiteral("album")] = text(s.album);
    r[QStringLiteral("words")] = text(s.words);
    r[QStringLiteral("music")] = text(s.music);
    r[QStringLiteral("tabber")] = text(s.tabber);
    r[QStringLiteral("copyright")] = text(s.copyright);
    r[QStringLiteral("tempo")] = s.tempos.empty() ? 120.0 : s.tempos.front().bpm;
    r[QStringLiteral("timeSignature")] = s.bars.empty() ? QString()
        : QStringLiteral("%1/%2").arg(s.bars.front().time.numerator).arg(s.bars.front().time.denominator);
    r[QStringLiteral("bars")] = int(s.bars.size());
    QVariantList sections;
    for (std::size_t i = 0; i < s.bars.size(); ++i)
        if (const tabengine::Section &section = s.bars[i].section; !section.empty())
            sections << QVariantMap{ { QStringLiteral("bar"), int(i) + 1 }, { QStringLiteral("letter"), text(section.letter) },
                                     { QStringLiteral("text"), text(section.text) } };
    r[QStringLiteral("sections")] = sections;
    QVariantList tracks;
    for (std::size_t i = 0; i < s.tracks.size(); ++i) {
        const tabengine::ScoreTrack &t = s.tracks[i];
        QVariantList tuning;
        for (int pitch : t.tuning)
            tuning << pitch;
        tracks << QVariantMap{
            { QStringLiteral("index"), int(i) }, { QStringLiteral("name"), text(t.name) }, { QStringLiteral("shortName"), text(t.shortName) },
            { QStringLiteral("family"), text(tabengine::instrumentFamily(t)) }, { QStringLiteral("strings"), int(t.tuning.size()) },
            { QStringLiteral("tuning"), tuning }, { QStringLiteral("tuningName"), text(tabengine::tuningNotes(t.tuning)) },
            { QStringLiteral("tuningLabel"), text(tabengine::tuningLabel(t.tuning)) }, { QStringLiteral("capo"), t.capo },
            { QStringLiteral("program"), t.program }, { QStringLiteral("percussion"), t.drums } };
    }
    r[QStringLiteral("tracks")] = tracks;
    r[QStringLiteral("instruments")] = text(tabengine::instrumentFamilies(s));
    r[QStringLiteral("embeddedAudio")] = !s.embeddedAudio.empty();
    r[QStringLiteral("embeddedSyncPoints")] = int(s.syncPoints.size());
}

void AppTabs::call(const QJSValue &fn, const QVariantMap &value)
{
    if (!fn.isCallable())
        return;
    const QJSValue e = QJSValue(fn).call({ m_engine->toScriptValue(value) });
    if (e.isError())
        reportCallbackError(e);
}

QJSValue AppTabs::readInfo(const QString &path, const QJSValue &callback)
{
    const QJSValue d = HttpCore::deferred(m_engine);
    const QString file = AppAudioTools::expand(path);
    // The script's functions stay on this thread. (The destructor waits for the
    // worker, so `this` is there to post to.)
    const int id = m_nextJob++;
    m_reads[id] = { callback, d.property(QStringLiteral("resolve")) };
    m_single.start([this, id, file]() {
        const QVariantMap info = readFile(file);
        QMetaObject::invokeMethod(this, [this, id, info]() {
            const Read read = m_reads[id];
            m_reads.erase(id);
            call(read.done, info);
            read.resolve.call({ m_engine->toScriptValue(info) });
        }, Qt::QueuedConnection);
    });
    return d.property(QStringLiteral("promise"));
}

QJSValue AppTabs::readInfoMany(const QJSValue &paths, const QJSValue &progress, const QJSValue &done)
{
    QStringList files = paths.toVariant().toStringList(); // (a list, App.listFiles' own kind, or one path)
    for (QString &f : files)
        f = AppAudioTools::expand(f);
    const QJSValue d = HttpCore::deferred(m_engine);
    const int id = m_nextJob++;
    Import job;
    job.cancel = std::make_shared<std::atomic_bool>(false);
    job.count = int(files.size());
    job.progress = progress;
    job.done = done;
    job.resolve = d.property(QStringLiteral("resolve"));
    m_jobs[id] = job;
    m_imports.start([this, id, files, cancel = job.cancel]() {
        for (int i = 0; i < files.size() && !*cancel; ++i) {
            const QVariantMap info = readFile(files.at(i));
            QMetaObject::invokeMethod(this, [this, id, i, path = files.at(i), info]() { reported(id, i, path, info); }, Qt::QueuedConnection);
        }
        QMetaObject::invokeMethod(this, [this, id]() { finished(id); }, Qt::QueuedConnection);
    });
    return d.property(QStringLiteral("promise"));
}

void AppTabs::reported(int id, int index, const QString &path, const QVariantMap &info)
{
    const auto it = m_jobs.find(id);
    if (it == m_jobs.end() || it->second.cancelled) // (read ahead of the app when it cancelled)
        return;
    Import &job = it->second;
    if (info.value(QStringLiteral("ok")).toBool())
        ++job.read;
    else
        job.failed << QVariantMap{ { QStringLiteral("path"), path }, { QStringLiteral("error"), info.value(QStringLiteral("error")) } };
    call(job.progress, { { QStringLiteral("index"), index }, { QStringLiteral("count"), job.count },
                         { QStringLiteral("path"), path }, { QStringLiteral("info"), info } });
}

void AppTabs::finished(int id)
{
    const auto it = m_jobs.find(id);
    if (it == m_jobs.end())
        return;
    const Import job = it->second;
    m_jobs.erase(it);
    const QVariantMap r{ { QStringLiteral("ok"), !job.cancelled }, { QStringLiteral("read"), job.read },
                         { QStringLiteral("failed"), job.failed }, { QStringLiteral("cancelled"), job.cancelled } };
    call(job.done, r);
    job.resolve.call({ m_engine->toScriptValue(r) });
}

bool AppTabs::cancel()
{
    bool any = false;
    for (auto &[id, job] : m_jobs) {
        any = any || !job.cancelled;
        job.cancelled = true;
        *job.cancel = true;
    }
    return any;
}
