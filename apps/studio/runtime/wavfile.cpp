#include "wavfile.h"

#include "sounddecode.h"

#include <QDataStream>
#include <QDateTime>
#include <QFileInfo>
#include <QCryptographicHash>
#include <QDir>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtEndian>

#include <algorithm>
#include <cmath>

namespace {

quint32 u32(const char *p) { return qFromLittleEndian<quint32>(p); }
quint16 u16(const char *p) { return qFromLittleEndian<quint16>(p); }

} // namespace

// --- reading ---------------------------------------------------------------------

bool WavReader::open(const QString &path)
{
    m_file.close();
    m_file.setFileName(path);
    m_pos = 0;
    if (!m_file.open(QIODevice::ReadOnly)) {
        m_error = QStringLiteral("%1 can't be read: %2").arg(path, m_file.errorString());
        return false;
    }
    const QByteArray head = m_file.read(12);
    if (head.size() < 12 || !head.startsWith("RIFF") || head.mid(8, 4) != "WAVE") {
        m_error = QStringLiteral("%1 isn't a WAV file").arg(QFileInfo(path).fileName());
        return false;
    }
    bool haveFmt = false;
    int format = 0;
    while (!m_file.atEnd()) {
        const QByteArray ch = m_file.read(8);
        if (ch.size() < 8)
            break;
        const QByteArray id = ch.left(4);
        quint32 size = u32(ch.constData() + 4);
        if (id == "fmt ") {
            const QByteArray f = m_file.read(size);
            if (f.size() < 16)
                break;
            format = u16(f.constData());
            m_channels = u16(f.constData() + 2);
            m_rate = int(u32(f.constData() + 4));
            m_bits = u16(f.constData() + 14);
            if (format == 0xFFFE && f.size() >= 26)
                format = u16(f.constData() + 24); // the subformat GUID's first two bytes
            haveFmt = true;
            if (size & 1)
                m_file.read(1);
        } else if (id == "data") {
            if (!haveFmt)
                break;
            m_dataStart = m_file.pos();
            const qint64 left = m_file.size() - m_dataStart;
            // (0 or 0xFFFFFFFF: a recording that was never closed: all that's there)
            qint64 bytes = (size == 0 || size == 0xFFFFFFFFu || qint64(size) > left) ? left : qint64(size);
            m_float = format == 3;
            if ((format != 1 && format != 3) || m_channels < 1 || m_rate <= 0
                || (format == 1 && m_bits != 8 && m_bits != 16 && m_bits != 24 && m_bits != 32)
                || (format == 3 && m_bits != 32 && m_bits != 64)) {
                m_error = QStringLiteral("%1 is a kind of WAV that can't be read (format %2, %3-bit)")
                              .arg(QFileInfo(path).fileName()).arg(format).arg(m_bits);
                return false;
            }
            m_frameBytes = m_channels * (m_bits / 8);
            m_frames = bytes / m_frameBytes;
            m_error.clear();
            return true;
        } else {
            m_file.skip(size + (size & 1));
        }
    }
    m_error = QStringLiteral("%1 has no sound in it (no fmt or data)").arg(QFileInfo(path).fileName());
    return false;
}

bool WavReader::seek(qint64 frame)
{
    frame = qBound<qint64>(0, frame, m_frames);
    if (!m_file.seek(m_dataStart + frame * m_frameBytes))
        return false;
    m_pos = frame;
    return true;
}

int WavReader::read(float *out, int count)
{
    count = int(qMin<qint64>(count, m_frames - m_pos));
    if (count <= 0 || m_frameBytes == 0)
        return 0;
    m_buf.resize(qsizetype(count) * m_frameBytes);
    const qint64 got = m_file.read(m_buf.data(), m_buf.size());
    const int frames = got > 0 ? int(got / m_frameBytes) : 0;
    const int n = frames * m_channels;
    const char *p = m_buf.constData();
    const int bytes = m_bits / 8;
    for (int i = 0; i < n; ++i, p += bytes) {
        float v = 0;
        if (m_float) {
            v = m_bits == 32 ? qFromLittleEndian<float>(p) : float(qFromLittleEndian<double>(p));
        } else {
            switch (bytes) {
            case 1: v = (quint8(*p) - 128) / 128.0f; break;
            case 2: v = qint16(u16(p)) / 32768.0f; break;
            case 3: v = (qint32((quint32(quint8(p[0])) << 8) | (quint32(quint8(p[1])) << 16) | (quint32(quint8(p[2])) << 24)) >> 8) / 8388608.0f; break;
            case 4: v = float(qint32(u32(p)) / 2147483648.0); break;
            }
        }
        out[i] = v;
    }
    m_pos += frames;
    return frames;
}

int WavReader::readStereo(float *out, int count)
{
    if (m_channels == 2)
        return read(out, count);
    m_all.resize(qsizetype(count) * m_channels);
    const int frames = read(m_all.data(), count);
    for (int i = 0; i < frames; ++i) {
        const float *f = m_all.constData() + qsizetype(i) * m_channels;
        out[2 * i] = f[0];
        out[2 * i + 1] = m_channels > 1 ? f[1] : f[0];
    }
    return frames;
}

// --- writing ---------------------------------------------------------------------

namespace {

QByteArray header(int rate, int channels, int bytes, qint64 frames)
{
    const quint32 dataBytes = quint32(qMin<qint64>(frames * channels * bytes, 0xFFFFFFFFll - 36));
    QByteArray h(44, '\0');
    char *p = h.data();
    memcpy(p, "RIFF", 4);
    qToLittleEndian<quint32>(36 + dataBytes, p + 4);
    memcpy(p + 8, "WAVEfmt ", 8);
    qToLittleEndian<quint32>(16, p + 16);
    qToLittleEndian<quint16>(1, p + 20);                          // PCM
    qToLittleEndian<quint16>(quint16(channels), p + 22);
    qToLittleEndian<quint32>(quint32(rate), p + 24);
    qToLittleEndian<quint32>(quint32(rate * channels * bytes), p + 28); // bytes a second
    qToLittleEndian<quint16>(quint16(channels * bytes), p + 32);      // a frame
    qToLittleEndian<quint16>(quint16(bytes * 8), p + 34);
    memcpy(p + 36, "data", 4);
    qToLittleEndian<quint32>(dataBytes, p + 40);
    return h;
}

} // namespace

bool WavWriter::open(const QString &path, int rate, int channels, int bits)
{
    close();
    m_bytes = bits == 16 ? 2 : 3;
    m_file.setFileName(path);
    m_channels = channels;
    m_frames = 0;
    if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        m_error = QStringLiteral("%1 can't be written: %2").arg(path, m_file.errorString());
        return false;
    }
    m_rateForHeader = rate;
    m_file.write(header(rate, channels, m_bytes, 0));
    m_file.flush();
    return true;
}

bool WavWriter::write(const float *samples, int frames)
{
    if (!m_file.isOpen())
        return false;
    const int n = frames * m_channels;
    m_buf.resize(qsizetype(n) * m_bytes);
    char *p = m_buf.data();
    for (int i = 0; i < n; ++i, p += m_bytes) {
        const float c = std::clamp(samples[i], -1.0f, 1.0f);
        if (m_bytes == 2) {
            qToLittleEndian<qint16>(qint16(std::lrint(c * 32767.0f)), p);
            continue;
        }
        const qint32 v = qint32(std::lrint(c * 8388607.0f));
        p[0] = char(v & 0xff);
        p[1] = char((v >> 8) & 0xff);
        p[2] = char((v >> 16) & 0xff);
    }
    if (m_file.write(m_buf) != m_buf.size()) {
        m_error = m_file.errorString();
        return false;
    }
    m_frames += frames;
    return true;
}

void WavWriter::sync()
{
    if (!m_file.isOpen())
        return;
    const qint64 at = m_file.pos();
    m_file.seek(0);
    m_file.write(header(m_rateForHeader, m_channels, m_bytes, m_frames));
    m_file.seek(at);
    m_file.flush();
}

void WavWriter::close()
{
    if (!m_file.isOpen())
        return;
    sync();
    m_file.close();
}

// --- peaks -----------------------------------------------------------------------

namespace {

const char kMagic[8] = { 'W', '9', '5', 'P', 'E', 'A', 'K', '1' };

} // namespace

QString WavPeaks::cacheFile(const QString &path)
{
    if (path.endsWith(QLatin1String(".wav"), Qt::CaseInsensitive))
        return path + QStringLiteral(".peaks");
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/wayland95/peaks");
    QDir().mkpath(dir);
    const QByteArray key = QCryptographicHash::hash(QFileInfo(path).absoluteFilePath().toUtf8(), QCryptographicHash::Sha1).toHex();
    return dir + QLatin1Char('/') + QString::fromLatin1(key) + QStringLiteral(".peaks");
}

bool WavPeaks::save(const QString &wav, const WavPeaks &peaks)
{
    const QFileInfo fi(wav);
    QSaveFile f(cacheFile(wav));
    if (!f.open(QIODevice::WriteOnly))
        return false;
    QDataStream s(&f);
    s.setByteOrder(QDataStream::LittleEndian);
    s.writeRawData(kMagic, 8);
    s << qint64(fi.size()) << qint64(fi.lastModified().toMSecsSinceEpoch()) << qint32(peaks.sampleRate)
      << qint32(peaks.perSecond) << qint64(peaks.frames) << qint32(peaks.left.size());
    for (qsizetype i = 0; i < peaks.left.size(); ++i)
        s << peaks.left.at(i) << peaks.right.value(i);
    return f.commit();
}

WavPeaks WavPeaks::load(const QString &wav)
{
    WavPeaks r;
    const QFileInfo fi(wav);
    if (!fi.isFile()) {
        r.error = QStringLiteral("%1 isn't there").arg(wav);
        return r;
    }
    // the cache, if it's of this WAV as it is now
    QFile c(cacheFile(wav));
    if (c.open(QIODevice::ReadOnly)) {
        QDataStream s(&c);
        s.setByteOrder(QDataStream::LittleEndian);
        char magic[8];
        qint64 size = 0, mtime = 0, frames = 0;
        qint32 rate = 0, per = 0, count = 0;
        if (s.readRawData(magic, 8) == 8 && memcmp(magic, kMagic, 8) == 0) {
            s >> size >> mtime >> rate >> per >> frames >> count;
            if (s.status() == QDataStream::Ok && size == fi.size() && mtime == fi.lastModified().toMSecsSinceEpoch()
                && per > 0 && count >= 0 && count < 100000000) {
                r.sampleRate = rate;
                r.perSecond = per;
                r.frames = frames;
                r.left.resize(count);
                r.right.resize(count);
                for (qint32 i = 0; i < count; ++i)
                    s >> r.left[i] >> r.right[i];
                if (s.status() == QDataStream::Ok)
                    return r;
            }
        }
        r = WavPeaks();
    }

    // (a WAV, an MP3 or a FLAC)
    int step = 1, at = 0;
    float l = 0, rr = 0;
    QString error;
    const bool ok = SoundDecode::decode(wav, [&](int rate) {
        r.sampleRate = rate;
        step = qMax(1, rate / r.perSecond);
        r.left.reserve(qsizetype(fi.size() / 4 / step));
        r.right.reserve(qsizetype(fi.size() / 4 / step));
    }, [&](const float *lr, int frames) {
        for (int i = 0; i < frames; ++i) {
            l = qMax(l, std::abs(lr[2 * i]));
            rr = qMax(rr, std::abs(lr[2 * i + 1]));
            if (++at == step) {
                r.left.append(quint16(qMin(1.0f, l) * 65535));
                r.right.append(quint16(qMin(1.0f, rr) * 65535));
                at = 0;
                l = rr = 0;
            }
        }
        r.frames += frames;
        return true;
    }, &error);
    if (!ok) {
        r = WavPeaks();
        r.error = error;
        return r;
    }
    if (at > 0) {
        r.left.append(quint16(qMin(1.0f, l) * 65535));
        r.right.append(quint16(qMin(1.0f, rr) * 65535));
    }
    r.left.squeeze();
    r.right.squeeze();
    save(wav, r); // (a folder it can't write in: worked out again next time)
    return r;
}
