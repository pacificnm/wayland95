#include "wavfile.h"

#include <QDataStream>
#include <QFileInfo>
#include <QtEndian>
#include <cmath>

namespace {

quint32 u32(const char *p) { return qFromLittleEndian<quint32>(p); }
quint16 u16(const char *p) { return qFromLittleEndian<quint16>(p); }

void put32(QByteArray &b, int at, quint32 v) { qToLittleEndian<quint32>(v, b.data() + at); }

QByteArray header(int rate, qint64 frames)
{
    const int channels = 2, bits = 24, block = channels * bits / 8;
    const quint32 data = quint32(qMin<qint64>(frames * block, 0xffffffffLL - 36));
    QByteArray h(44, '\0');
    memcpy(h.data(), "RIFF", 4);
    put32(h, 4, 36 + data);
    memcpy(h.data() + 8, "WAVEfmt ", 8);
    put32(h, 16, 16);
    qToLittleEndian<quint16>(1, h.data() + 20); // PCM
    qToLittleEndian<quint16>(channels, h.data() + 22);
    put32(h, 24, rate);
    put32(h, 28, rate * block);
    qToLittleEndian<quint16>(block, h.data() + 32);
    qToLittleEndian<quint16>(bits, h.data() + 34);
    memcpy(h.data() + 36, "data", 4);
    put32(h, 40, data);
    return h;
}

} // namespace

bool WavReader::open(const QString &path, QString *error)
{
    auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        m_file.close();
        return false;
    };
    m_file.close();
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::ReadOnly))
        return fail(QStringLiteral("%1 can't be read: %2").arg(path, m_file.errorString()));
    const QByteArray riff = m_file.read(12);
    if (riff.size() < 12 || !riff.startsWith("RIFF") || riff.mid(8, 4) != "WAVE")
        return fail(QStringLiteral("%1 isn't a WAV file").arg(path));
    bool haveFormat = false;
    int formatTag = 0;
    while (!m_file.atEnd()) {
        const QByteArray chunk = m_file.read(8);
        if (chunk.size() < 8)
            break;
        const quint32 size = u32(chunk.constData() + 4);
        if (chunk.startsWith("fmt ")) {
            const QByteArray f = m_file.read(size);
            if (f.size() < 16)
                return fail(QStringLiteral("%1's format can't be read").arg(path));
            formatTag = u16(f.constData());
            m_channels = u16(f.constData() + 2);
            m_rate = int(u32(f.constData() + 4));
            m_bits = u16(f.constData() + 14);
            if (formatTag == 0xfffe && f.size() >= 26) // WAVE_FORMAT_EXTENSIBLE: its sub-format
                formatTag = u16(f.constData() + 24);
            haveFormat = true;
            if (size & 1)
                m_file.read(1);
        } else if (chunk.startsWith("data")) {
            if (!haveFormat)
                return fail(QStringLiteral("%1 has its sound before its format").arg(path));
            m_dataStart = m_file.pos();
            qint64 bytes = size;
            // (a file still being written, or bigger than its header says)
            const qint64 left = m_file.size() - m_dataStart;
            if (bytes == 0 || bytes > left || size == 0xffffffffu)
                bytes = left;
            m_float = formatTag == 3;
            if ((formatTag != 1 && formatTag != 3) || m_channels < 1
                || (m_float && m_bits != 32) || (!m_float && m_bits != 8 && m_bits != 16 && m_bits != 24 && m_bits != 32))
                return fail(QStringLiteral("%1 isn't PCM or float sound (format %2, %3 bits)").arg(path).arg(formatTag).arg(m_bits));
            m_frameBytes = m_channels * m_bits / 8;
            m_frames = bytes / m_frameBytes;
            m_pos = 0;
            return true;
        } else {
            m_file.seek(m_file.pos() + size + (size & 1));
        }
    }
    return fail(QStringLiteral("%1 has no sound in it").arg(path));
}

bool WavReader::seek(qint64 frame)
{
    frame = qBound<qint64>(0, frame, m_frames);
    if (!m_file.seek(m_dataStart + frame * m_frameBytes))
        return false;
    m_pos = frame;
    return true;
}

qint64 WavReader::read(float *out, qint64 count)
{
    count = qMin(count, m_frames - m_pos);
    if (count <= 0)
        return 0;
    m_buffer.resize(count * m_frameBytes);
    const qint64 got = m_file.read(m_buffer.data(), m_buffer.size()) / m_frameBytes;
    const char *p = m_buffer.constData();
    const int bytes = m_bits / 8;
    auto sample = [&](const char *s) -> float {
        if (m_float)
            return qFromLittleEndian<float>(s);
        switch (m_bits) {
        case 8: return (quint8(*s) - 128) / 128.0f;
        case 16: return qFromLittleEndian<qint16>(s) / 32768.0f;
        case 24: {
            qint32 v = quint8(s[0]) | (quint8(s[1]) << 8) | (qint32(qint8(s[2])) << 16);
            return v / 8388608.0f;
        }
        default: return qFromLittleEndian<qint32>(s) / 2147483648.0f;
        }
    };
    for (qint64 i = 0; i < got; ++i) {
        const char *f = p + i * m_frameBytes;
        const float l = sample(f);
        const float r = m_channels > 1 ? sample(f + bytes) : l;
        out[i * 2] = l;
        out[i * 2 + 1] = r;
    }
    m_pos += got;
    return got;
}

bool WavWriter::open(const QString &path, int sampleRate, QString *error)
{
    close();
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::ReadWrite | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("%1 can't be written: %2").arg(path, m_file.errorString());
        return false;
    }
    m_frames = 0;
    m_file.write(header(sampleRate, 0));
    m_rate = sampleRate;
    return true;
}

void WavWriter::write(const float *frames, qint64 count)
{
    if (!m_file.isOpen() || count <= 0)
        return;
    m_buffer.resize(count * 6);
    char *p = m_buffer.data();
    for (qint64 i = 0; i < count * 2; ++i) {
        const float s = qBound(-1.0f, frames[i], 1.0f);
        const qint32 v = qBound<qint32>(-8388608, qint32(std::lround(s * 8388607.0f)), 8388607);
        p[0] = char(v & 0xff);
        p[1] = char((v >> 8) & 0xff);
        p[2] = char((v >> 16) & 0xff);
        p += 3;
    }
    m_file.write(m_buffer);
    m_frames += count;
}

void WavWriter::update()
{
    if (!m_file.isOpen())
        return;
    const qint64 at = m_file.pos();
    m_file.seek(0);
    m_file.write(header(m_rate, m_frames));
    m_file.seek(at);
    m_file.flush();
}

void WavWriter::close()
{
    if (!m_file.isOpen())
        return;
    update();
    m_file.close();
}

void PeakTrack::add(const float *frames, qint64 count, int rate)
{
    const qint64 per = qMax(1, rate / PerSecond);
    for (qint64 i = 0; i < count; ++i) {
        m_acc = qMax(m_acc, qMax(std::fabs(frames[i * 2]), std::fabs(frames[i * 2 + 1])));
        if (++m_count >= per) {
            m_values.append(quint8(qBound(0, int(std::lround(qMin(1.0f, m_acc) * 255)), 255)));
            m_acc = 0;
            m_count = 0;
        }
    }
}

QList<qreal> PeakTrack::columns(qint64 startMs, qint64 endMs, int n) const
{
    QList<qreal> out;
    if (n <= 0 || endMs <= startMs)
        return out;
    out.reserve(n);
    const double per = double(endMs - startMs) / n * PerSecond / 1000.0; // values per column
    const double first = double(startMs) * PerSecond / 1000.0;
    for (int c = 0; c < n; ++c) {
        qint64 a = qint64(std::floor(first + c * per)), b = qint64(std::floor(first + (c + 1) * per));
        if (b <= a)
            b = a + 1;
        int m = 0;
        for (qint64 i = qMax<qint64>(0, a); i < b && i < m_values.size(); ++i)
            m = qMax(m, int(m_values.at(i)));
        out << m / 255.0;
    }
    return out;
}

bool PeakTrack::save(const QString &path) const
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    f.write("W95PEAKS");
    f.write(reinterpret_cast<const char *>(m_values.constData()), m_values.size());
    return true;
}

bool PeakTrack::load(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly) || f.read(8) != "W95PEAKS")
        return false;
    const QByteArray b = f.readAll();
    m_values = QVector<quint8>(b.size());
    memcpy(m_values.data(), b.constData(), b.size());
    return true;
}

bool PeakTrack::forWav(const QString &wav, PeakTrack *out, QString *error)
{
    const QFileInfo w(wav), c(cacheFile(wav));
    if (!w.exists()) {
        if (error)
            *error = QStringLiteral("%1 isn't there").arg(wav);
        return false;
    }
    if (c.exists() && c.lastModified() >= w.lastModified() && out->load(c.filePath()))
        return true;
    WavReader r;
    if (!r.open(wav, error))
        return false;
    out->clear();
    QVector<float> buf(2 * 65536);
    qint64 got;
    while ((got = r.read(buf.data(), 65536)) > 0)
        out->add(buf.constData(), got, r.sampleRate());
    out->save(c.filePath());
    return true;
}
