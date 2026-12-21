#include "sounddecode.h"

#include "wavfile.h"

#include <QFile>
#include <QFileInfo>
#include <QLibrary>
#include <QMutex>
#include <QVector>

#include <cstring>
#include <type_traits>
#include <vector>

namespace {

// --- libmpg123, loaded when it's first needed (no -dev package to build with) ----------

struct Mpg123
{
    int (*init)() = nullptr;
    void *(*create)(const char *, int *) = nullptr;
    void (*destroy)(void *) = nullptr;
    int (*param)(void *, int, long, double) = nullptr;
    int (*formatNone)(void *) = nullptr;
    int (*format)(void *, long, int, int) = nullptr;
    void (*rates)(const long **, size_t *) = nullptr;
    int (*open)(void *, const char *) = nullptr;
    int (*close)(void *) = nullptr;
    int (*getFormat)(void *, long *, int *, int *) = nullptr;
    int (*read)(void *, void *, size_t, size_t *) = nullptr;
    const char *(*strerror)(void *) = nullptr;
    QString problem;
};

// (mpg123.h's numbers)
constexpr int kMpgOk = 0, kMpgDone = -12, kMpgNewFormat = -11, kMpgNeedMore = -10;
constexpr int kMpgAddFlags = 2, kMpgGapless = 0x40, kMpgQuiet = 0x20;
constexpr int kMpgMono = 1, kMpgStereo = 2, kMpgFloat32 = 0x200;

const Mpg123 &mpg123()
{
    static QMutex mutex;
    static Mpg123 m;
    static bool tried = false;
    QMutexLocker lock(&mutex);
    if (tried)
        return m;
    tried = true;
    static QLibrary lib;
    bool loaded = false;
    for (int v : { 0, -1 }) {
        lib.setFileNameAndVersion(QStringLiteral("mpg123"), v);
        if (v < 0)
            lib.setFileName(QStringLiteral("mpg123"));
        if ((loaded = lib.load()))
            break;
    }
    if (!loaded) {
        m.problem = QStringLiteral("libmpg123 isn't installed (the libmpg123-0t64 package), so an MP3 can't be drawn");
        return m;
    }
    bool all = true;
    auto get = [&](auto &fn, const char *name) {
        fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(lib.resolve(name));
        all = all && fn;
    };
    get(m.init, "mpg123_init");
    get(m.create, "mpg123_new");
    get(m.destroy, "mpg123_delete");
    get(m.param, "mpg123_param");
    get(m.formatNone, "mpg123_format_none");
    get(m.format, "mpg123_format");
    get(m.rates, "mpg123_rates");
    get(m.open, "mpg123_open");
    get(m.close, "mpg123_close");
    get(m.getFormat, "mpg123_getformat");
    get(m.read, "mpg123_read");
    get(m.strerror, "mpg123_strerror");
    if (!all) {
        m.create = nullptr;
        m.problem = QStringLiteral("%1 hasn't what's needed to read an MP3").arg(lib.fileName());
        return m;
    }
    m.init();
    return m;
}

bool decodeMp3(const QString &path, const std::function<void(int)> &format,
               const std::function<bool(const float *, int)> &frames, QString *error)
{
    const Mpg123 &m = mpg123();
    if (!m.create) {
        *error = m.problem;
        return false;
    }
    int err = 0;
    void *h = m.create(nullptr, &err);
    if (!h) {
        *error = QStringLiteral("libmpg123 can't start");
        return false;
    }
    // floats, at the file's own rate; its delay and padding left out (gapless)
    m.param(h, kMpgAddFlags, kMpgGapless | kMpgQuiet, 0);
    m.formatNone(h);
    const long *list = nullptr;
    size_t count = 0;
    m.rates(&list, &count);
    for (size_t i = 0; i < count; ++i)
        m.format(h, list[i], kMpgMono | kMpgStereo, kMpgFloat32);
    if (m.open(h, QFile::encodeName(path).constData()) != kMpgOk) {
        *error = QStringLiteral("%1 can't be read as an MP3: %2").arg(QFileInfo(path).fileName(), QString::fromUtf8(m.strerror(h)));
        m.destroy(h);
        return false;
    }
    long rate = 0;
    int channels = 0, encoding = 0;
    bool ok = m.getFormat(h, &rate, &channels, &encoding) == kMpgOk && rate > 0 && channels > 0;
    if (!ok) {
        *error = QStringLiteral("%1 isn't an MP3 with any sound in it").arg(QFileInfo(path).fileName());
    } else {
        format(int(rate));
        std::vector<float> in(4096 * 2), lr(4096 * 2);
        for (;;) {
            size_t done = 0;
            const int r = m.read(h, in.data(), in.size() * sizeof(float), &done);
            const int got = int(done / sizeof(float) / qMax(1, channels));
            if (got > 0) {
                for (int i = 0; i < got; ++i) {
                    lr[2 * i] = in[size_t(i) * channels];
                    lr[2 * i + 1] = in[size_t(i) * channels + (channels > 1 ? 1 : 0)];
                }
                if (!frames(lr.data(), got))
                    break;
            }
            if (r == kMpgNewFormat) {
                m.getFormat(h, &rate, &channels, &encoding);
                continue;
            }
            // (done; or damaged further on: what's there is what's drawn)
            if (r != kMpgOk && r != kMpgNeedMore)
                break;
        }
    }
    m.close(h);
    m.destroy(h);
    return ok;
}

// --- libFLAC's decoder, the same way ------------------------------------------------------

struct FlacDecoder
{
    void *(*create)() = nullptr;
    void (*destroy)(void *) = nullptr;
    int (*initFile)(void *, const char *, void *, void *, void *, void *) = nullptr;
    int (*processAll)(void *) = nullptr;
    int (*finish)(void *) = nullptr;
    QString problem;
};

const FlacDecoder &flacDecoder()
{
    static QMutex mutex;
    static FlacDecoder f;
    static bool tried = false;
    QMutexLocker lock(&mutex);
    if (tried)
        return f;
    tried = true;
    static QLibrary lib;
    bool loaded = false;
    for (int v : { 14, 12, 8, -1 }) {
        lib.setFileNameAndVersion(QStringLiteral("FLAC"), v);
        if (v < 0)
            lib.setFileName(QStringLiteral("FLAC"));
        if ((loaded = lib.load()))
            break;
    }
    if (!loaded) {
        f.problem = QStringLiteral("libFLAC isn't installed (the libflac14 package), so a FLAC can't be drawn");
        return f;
    }
    bool all = true;
    auto get = [&](auto &fn, const char *name) {
        fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(lib.resolve(name));
        all = all && fn;
    };
    get(f.create, "FLAC__stream_decoder_new");
    get(f.destroy, "FLAC__stream_decoder_delete");
    get(f.initFile, "FLAC__stream_decoder_init_file");
    get(f.processAll, "FLAC__stream_decoder_process_until_end_of_stream");
    get(f.finish, "FLAC__stream_decoder_finish");
    if (!all) {
        f.create = nullptr;
        f.problem = QStringLiteral("%1 hasn't what's needed to read a FLAC").arg(lib.fileName());
    }
    return f;
}

// (the start of FLAC__Frame: its header's first fields)
struct FlacFrameHead { unsigned blocksize, sampleRate, channels, assignment, bits; };

struct FlacRun
{
    const std::function<void(int)> *format;
    const std::function<bool(const float *, int)> *frames;
    bool started = false, stopped = false;
    std::vector<float> lr;
};

int flacWrite(const void *, const void *frame, const qint32 *const buffer[], void *client)
{
    auto *run = static_cast<FlacRun *>(client);
    const auto *head = static_cast<const FlacFrameHead *>(frame);
    if (!run->started) {
        run->started = true;
        (*run->format)(int(head->sampleRate));
    }
    const int n = int(head->blocksize);
    const float scale = 1.0f / float(1u << (qBound(1u, head->bits, 32u) - 1));
    run->lr.resize(size_t(n) * 2);
    const qint32 *l = buffer[0], *r = buffer[head->channels > 1 ? 1 : 0];
    for (int i = 0; i < n; ++i) {
        run->lr[2 * i] = l[i] * scale;
        run->lr[2 * i + 1] = r[i] * scale;
    }
    if (!(*run->frames)(run->lr.data(), n)) {
        run->stopped = true;
        return 1; // FLAC__STREAM_DECODER_WRITE_STATUS_ABORT
    }
    return 0; // ..._CONTINUE
}

void flacError(const void *, int, void *) { }

bool decodeFlac(const QString &path, const std::function<void(int)> &format,
                const std::function<bool(const float *, int)> &frames, QString *error)
{
    const FlacDecoder &f = flacDecoder();
    if (!f.create) {
        *error = f.problem;
        return false;
    }
    void *d = f.create();
    if (!d) {
        *error = QStringLiteral("libFLAC can't start");
        return false;
    }
    FlacRun run { &format, &frames };
    const int init = f.initFile(d, QFile::encodeName(path).constData(), reinterpret_cast<void *>(&flacWrite), nullptr,
                                reinterpret_cast<void *>(&flacError), &run);
    if (init != 0) {
        *error = QStringLiteral("%1 can't be read as a FLAC").arg(QFileInfo(path).fileName());
        f.destroy(d);
        return false;
    }
    f.processAll(d);
    f.finish(d);
    f.destroy(d);
    if (!run.started) {
        *error = QStringLiteral("%1 isn't a FLAC with any sound in it").arg(QFileInfo(path).fileName());
        return false;
    }
    return true;
}

bool decodeWav(const QString &path, const std::function<void(int)> &format,
               const std::function<bool(const float *, int)> &frames, QString *error)
{
    WavReader in;
    if (!in.open(path)) {
        *error = in.errorString();
        return false;
    }
    format(in.sampleRate());
    QVector<float> buf(4096 * 2);
    for (;;) {
        const int got = in.readStereo(buf.data(), 4096);
        if (got <= 0 || !frames(buf.constData(), got))
            break;
    }
    return true;
}

} // namespace

QString SoundDecode::kind(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    QByteArray head = f.read(12);
    if (head.startsWith("RIFF") && head.mid(8, 4) == "WAVE")
        return QStringLiteral("WAV");
    qint64 start = 0;
    // (an ID3v2 tag first: past it)
    if (head.startsWith("ID3") && head.size() >= 10) {
        start = 10 + ((qint64(uchar(head[6]) & 0x7f) << 21) | (qint64(uchar(head[7]) & 0x7f) << 14)
                      | (qint64(uchar(head[8]) & 0x7f) << 7) | qint64(uchar(head[9]) & 0x7f));
        if (uchar(head[5]) & 0x10)
            start += 10;
        f.seek(start);
        head = f.read(4);
    }
    if (head.startsWith("fLaC"))
        return QStringLiteral("FLAC");
    if (start > 0 || (head.size() >= 2 && uchar(head[0]) == 0xff && (uchar(head[1]) & 0xe0) == 0xe0))
        return QStringLiteral("MP3");
    return QString();
}

bool SoundDecode::decode(const QString &path, const std::function<void(int)> &format,
                         const std::function<bool(const float *, int)> &frames, QString *error)
{
    const QFileInfo fi(path);
    if (!fi.isFile()) {
        *error = QStringLiteral("%1 isn't there").arg(path);
        return false;
    }
    const QString k = kind(path);
    if (k == QLatin1String("WAV"))
        return decodeWav(path, format, frames, error);
    if (k == QLatin1String("FLAC"))
        return decodeFlac(path, format, frames, error);
    if (k == QLatin1String("MP3"))
        return decodeMp3(path, format, frames, error);
    *error = QStringLiteral("%1 isn't a WAV, an MP3 or a FLAC").arg(fi.fileName());
    return false;
}
