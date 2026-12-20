#include "appsystem.h"

namespace {
QString g_testFolder; // (Test.folder)
}

#include "audiomixer.h"
#include "drives.h"

#include <QAudioDevice>
#include <QDir>
#include <QFileInfo>
#include <QJSEngine>
#include <QLibrary>
#include <QLibraryInfo>
#include <QMediaDevices>
#include <QMediaFormat>
#include <QStorageInfo>
#include <QTimer>

namespace {

QString versionOf(unsigned combined)
{
    return QStringLiteral("%1.%2.%3").arg(combined >> 16).arg((combined >> 8) & 0xff).arg(combined & 0xff);
}

// a library by its short name: { found, version, file }
QVariantMap library(const QString &name)
{
    struct Known {
        const char *name;
        QList<int> versions; // the sonames' numbers, newest first
    };
    static const QList<Known> known = {
        { "mp3lame", { 0 } },
        { "tag", { 2, 1 } },
        { "avcodec", { 62, 61, 60, 59 } },
    };
    QList<int> versions;
    for (const Known &k : known)
        if (name == QLatin1String(k.name))
            versions = k.versions;
    versions.append(-1); // lib<name>.so itself

    for (int v : std::as_const(versions)) {
        QLibrary lib(name, v);
        if (v < 0)
            lib.setFileName(name);
        if (!lib.load())
            continue;
        QVariantMap r { { QStringLiteral("found"), true }, { QStringLiteral("file"), lib.fileName() } };
        if (name == QLatin1String("mp3lame")) {
            if (auto f = reinterpret_cast<const char *(*)()>(lib.resolve("get_lame_version")))
                r.insert(QStringLiteral("version"), QString::fromLatin1(f()));
        } else if (name == QLatin1String("tag")) {
            // TagLib 2: VersionNumber TagLib::runtimeVersion(), one unsigned int inside
            if (auto f = reinterpret_cast<unsigned (*)()>(lib.resolve("_ZN6TagLib14runtimeVersionEv"))) {
                const unsigned c = f();
                if ((c >> 16) >= 1 && (c >> 16) <= 9)
                    r.insert(QStringLiteral("version"), versionOf(c));
            } else if (v == 1) {
                r.insert(QStringLiteral("version"), QStringLiteral("1.x"));
            }
        } else if (name == QLatin1String("avcodec")) {
            if (auto f = reinterpret_cast<unsigned (*)()>(lib.resolve("avcodec_version")))
                r.insert(QStringLiteral("version"), versionOf(f()));
        }
        if (!r.contains(QStringLiteral("version")))
            r.insert(QStringLiteral("version"), QString());
        return r; // (left loaded: QLibrary unloads only when asked)
    }
    return { { QStringLiteral("found"), false }, { QStringLiteral("version"), QString() },
             { QStringLiteral("file"), QString() } };
}

QString formatName(QAudioFormat::SampleFormat f)
{
    switch (f) {
    case QAudioFormat::UInt8: return QStringLiteral("UInt8");
    case QAudioFormat::Int16: return QStringLiteral("Int16");
    case QAudioFormat::Int32: return QStringLiteral("Int32");
    case QAudioFormat::Float: return QStringLiteral("Float");
    default: return QString();
    }
}

// the mixer's devices with what Qt Multimedia says each can do
QVariantList devices(const QVariantList &mixerList, const QList<QAudioDevice> &qtList, const QByteArray &defaultId)
{
    QVariantList out;
    for (const QVariant &v : mixerList) {
        QVariantMap d = v.toMap();
        const QString description = d.value(QStringLiteral("description")).toString();
        const QString nodeName = d.value(QStringLiteral("nodeName")).toString();
        QAudioDevice qt;
        for (const QAudioDevice &a : qtList)
            if (QString::fromUtf8(a.id()) == nodeName || a.description() == description)
                qt = a;
        if (qt.isNull()) {
            d.insert(QStringLiteral("channels"), d.value(QStringLiteral("audioChannels")).toInt());
            d.insert(QStringLiteral("minRate"), 0);
            d.insert(QStringLiteral("maxRate"), 0);
            d.insert(QStringLiteral("formats"), QStringList());
            d.insert(QStringLiteral("rate44100"), false);
            d.insert(QStringLiteral("bits24"), false);
        } else {
            QStringList formats;
            for (QAudioFormat::SampleFormat f : qt.supportedSampleFormats())
                if (!formatName(f).isEmpty())
                    formats << formatName(f);
            // (PipeWire's own count: Qt's is what it converts to, often 32)
            const int own = d.value(QStringLiteral("audioChannels")).toInt();
            d.insert(QStringLiteral("channels"), own > 0 ? own : qt.maximumChannelCount());
            d.insert(QStringLiteral("minRate"), qt.minimumSampleRate());
            d.insert(QStringLiteral("maxRate"), qt.maximumSampleRate());
            d.insert(QStringLiteral("formats"), formats);
            d.insert(QStringLiteral("rate44100"), qt.minimumSampleRate() <= 44100 && qt.maximumSampleRate() >= 44100);
            // 24-bit samples travel as Int32 or Float
            d.insert(QStringLiteral("bits24"), formats.contains(QLatin1String("Int32")) || formats.contains(QLatin1String("Float")));
            if (!defaultId.isEmpty() && qt.id() == defaultId)
                d.insert(QStringLiteral("qtDefault"), true);
        }
        out << d;
    }
    return out;
}

void mergeInto(QVariantMap &base, const QVariantMap &changes)
{
    for (auto it = changes.begin(); it != changes.end(); ++it) {
        if (it.value().typeId() == QMetaType::QVariantMap && base.value(it.key()).typeId() == QMetaType::QVariantMap) {
            QVariantMap inner = base.value(it.key()).toMap();
            mergeInto(inner, it.value().toMap());
            base.insert(it.key(), inner);
        } else {
            base.insert(it.key(), it.value());
        }
    }
}

QStringList stringList(const QVariant &v)
{
    if (v.typeId() == QMetaType::QString)
        return { v.toString() };
    return v.toStringList();
}

} // namespace

AppSystem::AppSystem(QJSEngine *engine, bool testing, QObject *parent)
    : QObject(parent), m_engine(engine), m_testing(testing)
{
}

QString AppSystem::expand(const QString &path)
{
    if (path == QLatin1String("~"))
        return QDir::homePath();
    if (path.startsWith(QLatin1String("~/")))
        return QDir::homePath() + path.mid(1);
    return path;
}

void AppSystem::info(const QJSValue &options, const QJSValue &callback)
{
    QJSValue fn = callback;
    QVariantMap opts;
    if (options.isCallable())
        fn = options;
    else if (options.isObject())
        opts = options.toVariant().toMap();

    m_pending.append({ opts, fn });
    if (m_testing) {
        QMetaObject::invokeMethod(this, &AppSystem::finish, Qt::QueuedConnection);
        return;
    }
    if (!m_mixer) {
        Drives::instance(); // (UDisks2 answers while PipeWire does)
        m_mixer = new AudioMixer(this);
        m_wait = new QTimer(this);
        m_wait->setSingleShot(true);
        m_wait->setInterval(3000); // PipeWire not answering by then: it isn't running
        connect(m_wait, &QTimer::timeout, this, &AppSystem::finish);
        connect(m_mixer, &AudioMixer::changed, this, [this] {
            if (m_wait->isActive()) {
                m_wait->stop();
                // (a moment more for the rest of the graph's first dump)
                QTimer::singleShot(300, this, &AppSystem::finish);
            }
        });
        m_wait->start();
        return;
    }
    if (!m_wait->isActive())
        QMetaObject::invokeMethod(this, &AppSystem::finish, Qt::QueuedConnection);
}

void AppSystem::finish()
{
    const QList<Pending> pending = std::exchange(m_pending, {});
    for (const Pending &p : pending) {
        const QVariantMap info = m_testing ? fake(p.options) : gather(p.options);
        if (p.callback.isCallable())
            QJSValue(p.callback).call({ m_engine->toScriptValue(info) });
    }
}

QVariantMap AppSystem::gather(const QVariantMap &options) const
{
    QVariantMap info;
    info.insert(QStringLiteral("qt"), QString::fromLatin1(qVersion()));

    QVariantMap libs;
    QStringList wanted = stringList(options.value(QStringLiteral("libraries")));
    if (wanted.isEmpty())
        wanted = { QStringLiteral("mp3lame"), QStringLiteral("tag"), QStringLiteral("avcodec") };
    for (const QString &name : std::as_const(wanted))
        libs.insert(name, library(name));
    info.insert(QStringLiteral("libraries"), libs);

    // Qt Multimedia
    QString backend = qEnvironmentVariable("QT_MEDIA_BACKEND");
    if (backend.isEmpty()) {
        const QDir plugins(QLibraryInfo::path(QLibraryInfo::PluginsPath) + QStringLiteral("/multimedia"));
        if (!plugins.entryList({ QStringLiteral("*ffmpeg*") }).isEmpty())
            backend = QStringLiteral("ffmpeg");
        else if (!plugins.entryList({ QStringLiteral("*gstreamer*") }).isEmpty())
            backend = QStringLiteral("gstreamer");
    }
    QStringList decodes;
    QMediaFormat format;
    for (QMediaFormat::FileFormat f : format.supportedFileFormats(QMediaFormat::Decode))
        decodes << QMediaFormat::fileFormatName(f);
    QMediaFormat mp3(QMediaFormat::MP3);
    mp3.setAudioCodec(QMediaFormat::AudioCodec::MP3);
    info.insert(QStringLiteral("multimedia"), QVariantMap {
        { QStringLiteral("backend"), backend },
        { QStringLiteral("decodes"), decodes },
        { QStringLiteral("mp3Encoder"), mp3.isSupported(QMediaFormat::Encode) },
    });

    // the sound server
    const QString runtimeDir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    QVariantMap sound;
    const bool running = m_mixer && m_mixer->available();
    sound.insert(QStringLiteral("running"), running || (m_mixer && !m_mixer->inputs().isEmpty()));
    sound.insert(QStringLiteral("server"), QFileInfo::exists(runtimeDir + QStringLiteral("/pipewire-0"))
                                               ? QStringLiteral("PipeWire") : QString());
    sound.insert(QStringLiteral("pulse"), QFileInfo::exists(runtimeDir + QStringLiteral("/pulse/native")));
    QVariantList inputs = devices(m_mixer ? m_mixer->inputs() : QVariantList(), QMediaDevices::audioInputs(),
                                  QMediaDevices::defaultAudioInput().id());
    QVariantList outputs = devices(m_mixer ? m_mixer->outputs() : QVariantList(), QMediaDevices::audioOutputs(),
                                   QMediaDevices::defaultAudioOutput().id());
    sound.insert(QStringLiteral("inputs"), inputs);
    sound.insert(QStringLiteral("outputs"), outputs);
    // the default one: PipeWire's, else (none configured yet) the one Qt picks
    auto defaultOf = [](const QVariantList &list) {
        for (const QVariant &v : list)
            if (v.toMap().value(QStringLiteral("isDefault")).toBool())
                return v.toMap();
        for (const QVariant &v : list)
            if (v.toMap().value(QStringLiteral("qtDefault")).toBool())
                return v.toMap();
        return list.isEmpty() ? QVariantMap() : list.first().toMap();
    };
    const QVariantMap defaultInput = defaultOf(inputs), defaultOutput = defaultOf(outputs);
    sound.insert(QStringLiteral("defaultInput"), defaultInput);
    sound.insert(QStringLiteral("defaultOutput"), defaultOutput);
    info.insert(QStringLiteral("sound"), sound);

    // UDisks2
    Drives *drives = Drives::instance();
    QVariantList removable;
    for (const QVariant &v : drives->drives()) {
        const QVariantMap d = v.toMap();
        if (!d.value(QStringLiteral("canEject")).toBool())
            continue;
        removable << QVariantMap {
            { QStringLiteral("name"), d.value(QStringLiteral("name")) },
            { QStringLiteral("fsType"), d.value(QStringLiteral("fsType")) },
            { QStringLiteral("uuid"), d.value(QStringLiteral("uuid")) },
            { QStringLiteral("mounted"), d.value(QStringLiteral("mounted")) },
            { QStringLiteral("mountPath"), d.value(QStringLiteral("mountPath")) },
            { QStringLiteral("size"), d.value(QStringLiteral("size")) },
        };
    }
    info.insert(QStringLiteral("drives"), QVariantMap {
        { QStringLiteral("available"), drives->available() },
        { QStringLiteral("removable"), removable },
    });

    // room on the disk
    QVariantMap paths;
    for (const QString &p : stringList(options.value(QStringLiteral("paths")))) {
        const QString full = expand(p);
        QFileInfo fi(full);
        // (a folder not made yet: the nearest one that is)
        QString existing = full;
        while (!QFileInfo::exists(existing) && existing != QDir::rootPath() && !existing.isEmpty())
            existing = QFileInfo(existing).absolutePath();
        const QStorageInfo st(existing);
        paths.insert(p, QVariantMap {
            { QStringLiteral("exists"), fi.isDir() },
            { QStringLiteral("writable"), QFileInfo(existing).isWritable() },
            { QStringLiteral("free"), st.bytesAvailable() },
            { QStringLiteral("total"), st.bytesTotal() },
            { QStringLiteral("fsType"), QString::fromLatin1(st.fileSystemType()) },
        });
    }
    info.insert(QStringLiteral("paths"), paths);
    return info;
}

QVariantMap AppSystem::fake(const QVariantMap &options) const
{
    auto device = [](int id, const QString &name, int channels, bool isDefault) {
        return QVariantMap {
            { QStringLiteral("id"), id }, { QStringLiteral("name"), name }, { QStringLiteral("description"), name },
            { QStringLiteral("nodeName"), name }, { QStringLiteral("volume"), 1.0 }, { QStringLiteral("muted"), false },
            { QStringLiteral("isDefault"), isDefault }, { QStringLiteral("channels"), channels },
            { QStringLiteral("minRate"), 44100 }, { QStringLiteral("maxRate"), 192000 },
            { QStringLiteral("formats"), QStringList { QStringLiteral("Int16"), QStringLiteral("Int32"), QStringLiteral("Float") } },
            { QStringLiteral("rate44100"), true }, { QStringLiteral("bits24"), true },
        };
    };
    const QVariantMap usb = device(60, QStringLiteral("Scarlett 2i2 USB Analog Stereo"), 2, true);
    const QVariantMap mic = device(53, QStringLiteral("Built-in Audio Analog Stereo"), 2, false);
    const QVariantMap speakers = device(52, QStringLiteral("Built-in Audio Analog Stereo"), 2, true);
    QVariantMap libs;
    QStringList wanted = stringList(options.value(QStringLiteral("libraries")));
    if (wanted.isEmpty())
        wanted = { QStringLiteral("mp3lame"), QStringLiteral("tag"), QStringLiteral("avcodec") };
    for (const QString &name : std::as_const(wanted))
        libs.insert(name, QVariantMap { { QStringLiteral("found"), true },
                                        { QStringLiteral("version"), name == QLatin1String("mp3lame") ? QStringLiteral("3.100") : QStringLiteral("2.0.2") },
                                        { QStringLiteral("file"), QStringLiteral("lib%1.so").arg(name) } });
    QVariantMap paths;
    for (const QString &p : stringList(options.value(QStringLiteral("paths")))) {
        // (inside the test's own folder: whether it's really there)
        const QString full = QDir::cleanPath(QFileInfo(expand(p)).absoluteFilePath());
        const bool real = !g_testFolder.isEmpty() && (full == g_testFolder || full.startsWith(g_testFolder + QLatin1Char('/')));
        paths.insert(p, QVariantMap { { QStringLiteral("exists"), real ? QFileInfo(full).isDir() : true }, { QStringLiteral("writable"), true },
                                      { QStringLiteral("free"), qint64(100) * 1024 * 1024 * 1024 },
                                      { QStringLiteral("total"), qint64(500) * 1024 * 1024 * 1024 },
                                      { QStringLiteral("fsType"), QStringLiteral("ext4") } });
    }
    QVariantMap info {
        { QStringLiteral("qt"), QString::fromLatin1(qVersion()) },
        { QStringLiteral("libraries"), libs },
        { QStringLiteral("multimedia"), QVariantMap { { QStringLiteral("backend"), QStringLiteral("ffmpeg") },
                                                     { QStringLiteral("decodes"), QStringList { QStringLiteral("MP3"), QStringLiteral("Wave") } },
                                                     { QStringLiteral("mp3Encoder"), false } } },
        { QStringLiteral("sound"), QVariantMap { { QStringLiteral("running"), true }, { QStringLiteral("server"), QStringLiteral("PipeWire") },
                                                { QStringLiteral("pulse"), true },
                                                { QStringLiteral("inputs"), QVariantList { usb, mic } },
                                                { QStringLiteral("outputs"), QVariantList { speakers } },
                                                { QStringLiteral("defaultInput"), usb },
                                                { QStringLiteral("defaultOutput"), speakers } } },
        { QStringLiteral("drives"), QVariantMap { { QStringLiteral("available"), true }, { QStringLiteral("removable"), QVariantList() } } },
        { QStringLiteral("paths"), paths },
    };
    mergeInto(info, m_testChanges);
    return info;
}

bool AppSystem::setInputVolume(int id, qreal volume, bool muted)
{
    if (m_testing)
        return true;
    if (!m_mixer)
        m_mixer = new AudioMixer(this);
    m_mixer->setVolume(id, qBound<qreal>(0, volume, 1.5));
    m_mixer->setMuted(id, muted);
    return true;
}

void AppSystem::setTestFolder(const QString &folder)
{
    g_testFolder = folder.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(folder).absoluteFilePath());
}

QString AppSystem::testFolder()
{
    return g_testFolder;
}

bool AppSystem::makeFolder(const QString &path)
{
    if (path.isEmpty())
        return false;
    const QString full = QDir::cleanPath(QFileInfo(expand(path)).absoluteFilePath());
    // (a test leaves the computer's folders as they are: only its own folder is real)
    if (m_testing && (g_testFolder.isEmpty() || (full != g_testFolder && !full.startsWith(g_testFolder + QLatin1Char('/')))))
        return true;
    return QDir().mkpath(full) && QFileInfo(full).isDir();
}

void AppSystem::testSet(const QJSValue &changes)
{
    mergeInto(m_testChanges, changes.toVariant().toMap());
}
