#include "audioencode.h"

#include "audioprocess.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLibrary>
#include <QMutex>
#include <QtEndian>

#include <cmath>
#include <vector>

namespace AudioEncode {

namespace {

// --- LAME, loaded when first needed -------------------------------------------------

struct Lame
{
    void *(*init)() = nullptr;
    int (*setInRate)(void *, int) = nullptr;
    int (*setOutRate)(void *, int) = nullptr;
    int (*setChannels)(void *, int) = nullptr;
    int (*setMode)(void *, int) = nullptr;
    int (*setQuality)(void *, int) = nullptr;
    int (*setBrate)(void *, int) = nullptr;
    int (*setVbr)(void *, int) = nullptr;
    int (*setVbrQ)(void *, int) = nullptr;
    int (*setVbrMean)(void *, int) = nullptr;
    int (*setVbrMin)(void *, int) = nullptr;
    int (*setVbrMax)(void *, int) = nullptr;
    int (*setWriteTag)(void *, int) = nullptr;
    int (*initParams)(void *) = nullptr;
    int (*encodeFloat)(void *, const float *, int, unsigned char *, int) = nullptr;
    int (*flush)(void *, unsigned char *, int) = nullptr;
    size_t (*lameTag)(void *, unsigned char *, size_t) = nullptr;
    int (*close)(void *) = nullptr;
    QString problem;
};

const Lame &lame()
{
    static QMutex mutex;
    static Lame l;
    static bool tried = false;
    QMutexLocker lock(&mutex);
    if (tried)
        return l;
    tried = true;
    static QLibrary lib;
    bool loaded = false;
    for (int v : { 0, -1 }) {
        lib.setFileNameAndVersion(QStringLiteral("mp3lame"), v);
        if (v < 0)
            lib.setFileName(QStringLiteral("mp3lame"));
        if ((loaded = lib.load()))
            break;
    }
    if (!loaded) {
        l.problem = QStringLiteral("libmp3lame isn't installed (the libmp3lame0 package)");
        return l;
    }
    bool all = true;
    auto get = [&](auto &fn, const char *name) {
        fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(lib.resolve(name));
        all = all && fn;
    };
    get(l.init, "lame_init");
    get(l.setInRate, "lame_set_in_samplerate");
    get(l.setOutRate, "lame_set_out_samplerate");
    get(l.setChannels, "lame_set_num_channels");
    get(l.setMode, "lame_set_mode");
    get(l.setQuality, "lame_set_quality");
    get(l.setBrate, "lame_set_brate");
    get(l.setVbr, "lame_set_VBR");
    get(l.setVbrQ, "lame_set_VBR_q");
    get(l.setVbrMean, "lame_set_VBR_mean_bitrate_kbps");
    get(l.setVbrMin, "lame_set_VBR_min_bitrate_kbps");
    get(l.setVbrMax, "lame_set_VBR_max_bitrate_kbps");
    get(l.setWriteTag, "lame_set_bWriteVbrTag");
    get(l.initParams, "lame_init_params");
    get(l.encodeFloat, "lame_encode_buffer_interleaved_ieee_float");
    get(l.flush, "lame_encode_flush");
    get(l.lameTag, "lame_get_lametag_frame");
    get(l.close, "lame_close");
    if (!all) {
        l.init = nullptr;
        l.problem = QStringLiteral("%1 is too old to encode with (LAME 3.100 or newer)").arg(lib.fileName());
    }
    return l;
}

// --- libFLAC, the same way -----------------------------------------------------------

struct Flac
{
    void *(*create)() = nullptr;
    int (*setChannels)(void *, unsigned) = nullptr;
    int (*setBits)(void *, unsigned) = nullptr;
    int (*setRate)(void *, unsigned) = nullptr;
    int (*setLevel)(void *, unsigned) = nullptr;
    int (*setEstimate)(void *, quint64) = nullptr;
    int (*initFile)(void *, const char *, void *, void *) = nullptr;
    int (*process)(void *, const qint32 *, unsigned) = nullptr;
    int (*finish)(void *) = nullptr;
    void (*destroy)(void *) = nullptr;
    QString problem;
};

const Flac &flac()
{
    static QMutex mutex;
    static Flac f;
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
        f.problem = QStringLiteral("libFLAC isn't installed (the libflac14 package)");
        return f;
    }
    bool all = true;
    auto get = [&](auto &fn, const char *name) {
        fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(lib.resolve(name));
        all = all && fn;
    };
    get(f.create, "FLAC__stream_encoder_new");
    get(f.setChannels, "FLAC__stream_encoder_set_channels");
    get(f.setBits, "FLAC__stream_encoder_set_bits_per_sample");
    get(f.setRate, "FLAC__stream_encoder_set_sample_rate");
    get(f.setLevel, "FLAC__stream_encoder_set_compression_level");
    get(f.setEstimate, "FLAC__stream_encoder_set_total_samples_estimate");
    get(f.initFile, "FLAC__stream_encoder_init_file");
    get(f.process, "FLAC__stream_encoder_process_interleaved");
    get(f.finish, "FLAC__stream_encoder_finish");
    get(f.destroy, "FLAC__stream_encoder_delete");
    if (!all) {
        f.create = nullptr;
        f.problem = QStringLiteral("%1 hasn't what's needed to write a FLAC").arg(lib.fileName());
    }
    return f;
}

QVariantMap failed(const QString &error, const QString &path = QString())
{
    return { { QStringLiteral("ok"), false }, { QStringLiteral("error"), error }, { QStringLiteral("path"), path } };
}

// the folder made, and the .part's name
bool prepare(const QString &target, QString *part, QString *error)
{
    const QFileInfo info(target);
    if (info.isDir()) {
        *error = QStringLiteral("%1 is a folder").arg(target);
        return false;
    }
    if (!QDir().mkpath(info.absolutePath())) {
        *error = QStringLiteral("the folder %1 can't be made").arg(info.absolutePath());
        return false;
    }
    *part = target + QStringLiteral(".part");
    return true;
}

bool finishPart(const QString &part, const QString &target, QString *error)
{
    QFile::remove(target);
    if (!QFile::rename(part, target)) {
        *error = QStringLiteral("%1 can't be renamed to %2").arg(part, QFileInfo(target).fileName());
        QFile::remove(part);
        return false;
    }
    return true;
}

QString writeError(const QString &path, const QFile &f)
{
    const QString why = f.errorString();
    if (f.error() == QFileDevice::ResourceError || why.contains(QLatin1String("space"), Qt::CaseInsensitive))
        return QStringLiteral("can't write %1: no room left").arg(path);
    return QStringLiteral("can't write %1: %2").arg(path, why);
}

} // namespace

QString lameProblem() { return lame().init ? QString() : lame().problem; }
QString flacProblem() { return flac().create ? QString() : flac().problem; }

QVariantMap encodeMp3(const QString &wav, const QString &mp3, const QVariantMap &options,
                      const std::atomic_bool *cancel, const Progress &progress)
{
    const Lame &L = lame();
    if (!L.init)
        return failed(L.problem, mp3);
    ProcessOptions po;
    QString why = ProcessOptions::read(options, &po);
    if (!why.isEmpty())
        return failed(why, mp3);
    const QString mode = options.value(QStringLiteral("mode"), QStringLiteral("CBR")).toString().toUpper();
    if (mode != QLatin1String("CBR") && mode != QLatin1String("VBR") && mode != QLatin1String("ABR"))
        return failed(QStringLiteral("mode is \"CBR\", \"VBR\" or \"ABR\""), mp3);
    const bool vbr = mode == QLatin1String("VBR");
    const int bitrate = options.value(QStringLiteral("bitrate"), vbr ? 2 : 320).toInt();
    if (vbr && (bitrate < 0 || bitrate > 9))
        return failed(QStringLiteral("for VBR, bitrate is the V level: 0 (best, about 245 kbps) to 9 (about 65 kbps)"), mp3);
    if (!vbr && (bitrate < 32 || bitrate > 320))
        return failed(QStringLiteral("bitrate is in kbps, 32 to 320"), mp3);
    const int quality = options.value(QStringLiteral("quality"), 2).toInt();
    if (quality < 0 || quality > 9)
        return failed(QStringLiteral("quality is LAME's -q: 0 (slowest) to 9"), mp3);

    ProcessedStretch in;
    if (!in.open(wav, po))
        return failed(in.errorString(), mp3);
    QString part;
    if (!prepare(mp3, &part, &why))
        return failed(why, mp3);
    QFile out(part);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return failed(writeError(part, out), mp3);

    void *gf = L.init();
    if (!gf) {
        out.remove();
        return failed(QStringLiteral("LAME couldn't start"), mp3);
    }
    L.setInRate(gf, in.sampleRate());
    L.setOutRate(gf, 44100);
    L.setChannels(gf, 2);
    L.setMode(gf, 1); // joint stereo
    L.setQuality(gf, quality);
    L.setWriteTag(gf, 1);
    if (mode == QLatin1String("CBR")) {
        L.setVbr(gf, 0);
        L.setBrate(gf, bitrate);
    } else if (vbr) {
        L.setVbr(gf, 4); // vbr_mtrh, LAME's default VBR
        L.setVbrQ(gf, bitrate);
    } else {
        L.setVbr(gf, 3); // vbr_abr
        L.setVbrMean(gf, bitrate);
    }
    if (L.initParams(gf) < 0) {
        L.close(gf);
        out.remove();
        return failed(QStringLiteral("LAME won't encode with these settings"), mp3);
    }

    const int block = 4096;
    std::vector<float> pcm(size_t(block) * 2);
    std::vector<unsigned char> buf(size_t(block) * 5 / 4 + 7200);
    QString error;
    qint64 lastTell = 0;
    while (error.isEmpty()) {
        if (cancel && cancel->load()) {
            error = QStringLiteral("cancelled");
            break;
        }
        const int got = in.read(pcm.data(), block);
        int n;
        if (got > 0)
            n = L.encodeFloat(gf, pcm.data(), got, buf.data(), int(buf.size()));
        else
            n = L.flush(gf, buf.data(), int(buf.size()));
        if (n < 0) {
            error = QStringLiteral("LAME failed (%1)").arg(n);
            break;
        }
        if (n > 0 && out.write(reinterpret_cast<const char *>(buf.data()), n) != n) {
            error = writeError(mp3, out);
            break;
        }
        if (progress && in.done() - lastTell >= in.sampleRate() / 4) {
            lastTell = in.done();
            progress(std::min(0.99, in.fraction()));
        }
        if (got <= 0)
            break;
    }
    if (error.isEmpty()) {
        // the Xing/LAME header, now that the frames are counted, over the first frame
        unsigned char tag[2880];
        const size_t t = L.lameTag(gf, tag, sizeof tag);
        if (t > 0 && t <= sizeof tag && (!out.seek(0) || out.write(reinterpret_cast<const char *>(tag), qint64(t)) != qint64(t)))
            error = writeError(mp3, out);
    }
    L.close(gf);
    const qint64 bytes = out.size();
    if (error.isEmpty() && !out.flush())
        error = writeError(mp3, out);
    out.close();
    if (!error.isEmpty()) {
        QFile::remove(part);
        return failed(error, mp3);
    }
    if (!finishPart(part, mp3, &error))
        return failed(error, mp3);
    if (progress)
        progress(1.0);

    QVariantMap r = in.result();
    const qint64 ms = in.frames() * 1000 / in.sampleRate();
    r.insert(QStringLiteral("ok"), true);
    r.insert(QStringLiteral("error"), QString());
    r.insert(QStringLiteral("path"), mp3);
    r.insert(QStringLiteral("bytes"), bytes);
    r.insert(QStringLiteral("duration"), ms);
    r.insert(QStringLiteral("mode"), mode);
    r.insert(QStringLiteral("bitrate"), mode == QLatin1String("CBR") ? bitrate
                                                                       : int(std::lround(bytes * 8.0 / std::max<qint64>(1, ms))));
    return r;
}

QVariantMap render(const QString &wav, const QString &target, const QVariantMap &options,
                   const std::atomic_bool *cancel, const Progress &progress)
{
    ProcessOptions po;
    QString why = ProcessOptions::read(options, &po);
    if (!why.isEmpty())
        return failed(why, target);
    const bool isFlac = target.endsWith(QLatin1String(".flac"), Qt::CaseInsensitive);
    const int bits = options.value(QStringLiteral("bits"), 24).toInt();
    if (bits != 16 && bits != 24)
        return failed(QStringLiteral("bits is 16 or 24"), target);
    const Flac &F = flac();
    if (isFlac && !F.create)
        return failed(F.problem, target);
    ProcessedStretch in;
    if (!in.open(wav, po))
        return failed(in.errorString(), target);
    QString part;
    if (!prepare(target, &part, &why))
        return failed(why, target);

    // (dither only when it's needed: more bits in than out, as asked)
    Quantizer q(bits, po.dither && (in.sourceBits() > bits || in.sourceFloat()));
    const int rate = in.sampleRate();
    const int block = 4096;
    std::vector<float> pcm(size_t(block) * 2);
    QString error;
    qint64 lastTell = 0;
    auto tell = [&]() {
        if (progress && in.done() - lastTell >= rate / 4) {
            lastTell = in.done();
            progress(std::min(0.99, in.fraction()));
        }
    };

    if (isFlac) {
        void *enc = F.create();
        F.setChannels(enc, 2);
        F.setBits(enc, unsigned(bits));
        F.setRate(enc, unsigned(rate));
        F.setLevel(enc, 5);
        F.setEstimate(enc, quint64(in.frames()));
        const QByteArray name = QFile::encodeName(part);
        if (F.initFile(enc, name.constData(), nullptr, nullptr) != 0) {
            F.destroy(enc);
            return failed(QStringLiteral("can't write %1").arg(part), target);
        }
        std::vector<qint32> ints(size_t(block) * 2);
        while (error.isEmpty()) {
            if (cancel && cancel->load()) {
                error = QStringLiteral("cancelled");
                break;
            }
            const int got = in.read(pcm.data(), block);
            if (got <= 0)
                break;
            for (int i = 0; i < got * 2; ++i)
                ints[size_t(i)] = q(pcm[size_t(i)]);
            if (!F.process(enc, ints.data(), unsigned(got)))
                error = QStringLiteral("can't write %1: libFLAC stopped (no room left?)").arg(target);
            tell();
        }
        if (!F.finish(enc) && error.isEmpty())
            error = QStringLiteral("can't write %1: libFLAC couldn't finish it").arg(target);
        F.destroy(enc);
    } else {
        QFile out(part);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return failed(writeError(part, out), target);
        const int bytes = bits / 8;
        QByteArray head(44, '\0');
        auto put32 = [&](int at, quint32 v) { qToLittleEndian<quint32>(v, head.data() + at); };
        auto put16 = [&](int at, quint16 v) { qToLittleEndian<quint16>(v, head.data() + at); };
        const quint32 dataBytes = quint32(in.frames() * 2 * bytes);
        memcpy(head.data(), "RIFF", 4);
        put32(4, 36 + dataBytes);
        memcpy(head.data() + 8, "WAVEfmt ", 8);
        put32(16, 16);
        put16(20, 1);
        put16(22, 2);
        put32(24, quint32(rate));
        put32(28, quint32(rate * 2 * bytes));
        put16(32, quint16(2 * bytes));
        put16(34, quint16(bits));
        memcpy(head.data() + 36, "data", 4);
        put32(40, dataBytes);
        if (out.write(head) != head.size())
            error = writeError(target, out);
        QByteArray chunk;
        while (error.isEmpty()) {
            if (cancel && cancel->load()) {
                error = QStringLiteral("cancelled");
                break;
            }
            const int got = in.read(pcm.data(), block);
            if (got <= 0)
                break;
            chunk.resize(got * 2 * bytes);
            char *p = chunk.data();
            for (int i = 0; i < got * 2; ++i) {
                const quint32 v = quint32(q(pcm[size_t(i)]));
                for (int b = 0; b < bytes; ++b)
                    *p++ = char((v >> (8 * b)) & 0xff);
            }
            if (out.write(chunk) != chunk.size())
                error = writeError(target, out);
            tell();
        }
        if (error.isEmpty() && !out.flush())
            error = writeError(target, out);
        out.close();
    }
    if (!error.isEmpty()) {
        QFile::remove(part);
        return failed(error, target);
    }
    if (!finishPart(part, target, &error))
        return failed(error, target);
    if (progress)
        progress(1.0);
    QVariantMap r = in.result();
    r.insert(QStringLiteral("ok"), true);
    r.insert(QStringLiteral("error"), QString());
    r.insert(QStringLiteral("path"), target);
    r.insert(QStringLiteral("bytes"), QFileInfo(target).size());
    r.insert(QStringLiteral("duration"), in.frames() * 1000 / rate);
    r.insert(QStringLiteral("format"), isFlac ? QStringLiteral("FLAC") : QStringLiteral("WAV"));
    r.insert(QStringLiteral("bits"), bits);
    return r;
}

} // namespace AudioEncode
