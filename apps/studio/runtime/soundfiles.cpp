#include "soundfiles.h"

#include "wavfile.h"

#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSet>
#include <QUrl>
#include <QDir>
#include <QStringDecoder>
#include <QtEndian>

#include <cmath>

namespace {

quint32 be32(const char *p) { return qFromBigEndian<quint32>(p); }
quint32 syncsafe(const char *p)
{
    return (quint32(uchar(p[0]) & 0x7f) << 21) | (quint32(uchar(p[1]) & 0x7f) << 14) | (quint32(uchar(p[2]) & 0x7f) << 7)
         | (quint32(uchar(p[3]) & 0x7f));
}
QByteArray syncsafeBytes(quint32 v)
{
    QByteArray b(4, '\0');
    b[0] = char((v >> 21) & 0x7f);
    b[1] = char((v >> 14) & 0x7f);
    b[2] = char((v >> 7) & 0x7f);
    b[3] = char(v & 0x7f);
    return b;
}
QByteArray be32Bytes(quint32 v)
{
    QByteArray b(4, '\0');
    qToBigEndian<quint32>(v, b.data());
    return b;
}

// an ID3v2 tag at the start: its version (2, 3, 4; 0 none) and its whole size
int id3v2At(const QByteArray &d, qint64 *size)
{
    *size = 0;
    if (d.size() < 10 || !d.startsWith("ID3") || uchar(d[3]) == 0xff)
        return 0;
    *size = 10 + qint64(syncsafe(d.constData() + 6)) + ((uchar(d[5]) & 0x10) ? 10 : 0);
    return uchar(d[3]);
}

bool hasId3v1(const QByteArray &d) { return d.size() >= 128 && d.mid(d.size() - 128, 3) == "TAG"; }

// --- MP3 frames ----------------------------------------------------------------------

struct Mp3Frame
{
    int version = 0; // 1 MPEG-1, 2 MPEG-2, 25 MPEG-2.5
    int bitrate = 0, rate = 0, length = 0, samples = 0, channels = 2;
};

bool frameAt(const QByteArray &d, qint64 at, Mp3Frame *f)
{
    if (at + 4 > d.size())
        return false;
    const uchar b0 = uchar(d[at]), b1 = uchar(d[at + 1]), b2 = uchar(d[at + 2]), b3 = uchar(d[at + 3]);
    if (b0 != 0xff || (b1 & 0xe0) != 0xe0)
        return false;
    const int v = (b1 >> 3) & 3, layer = (b1 >> 1) & 3, bi = b2 >> 4, si = (b2 >> 2) & 3;
    if (v == 1 || layer != 1 || bi == 0 || bi == 15 || si == 3)
        return false;
    static const int br1[] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320 };
    static const int br2[] = { 0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160 };
    static const int sr[3][3] = { { 44100, 48000, 32000 }, { 22050, 24000, 16000 }, { 11025, 12000, 8000 } };
    f->version = v == 3 ? 1 : v == 2 ? 2 : 25;
    f->bitrate = f->version == 1 ? br1[bi] : br2[bi];
    f->rate = sr[f->version == 1 ? 0 : f->version == 2 ? 1 : 2][si];
    const int pad = (b2 >> 1) & 1;
    f->length = (f->version == 1 ? 144000 : 72000) * f->bitrate / f->rate + pad;
    f->samples = f->version == 1 ? 1152 : 576;
    f->channels = (b3 >> 6) == 3 ? 1 : 2;
    return f->length > 4;
}

QVariantMap mp3Info(const QByteArray &d, qint64 start)
{
    QVariantMap r;
    // the first frame (two in a row, so a stray 0xFF in the tag's padding isn't taken)
    qint64 at = start;
    Mp3Frame first;
    const qint64 limit = std::min<qint64>(d.size(), start + 256 * 1024);
    for (; at < limit; ++at) {
        Mp3Frame next;
        if (frameAt(d, at, &first) && (at + first.length >= d.size() || frameAt(d, at + first.length, &next)))
            break;
    }
    if (at >= limit) {
        r.insert(QStringLiteral("error"), QStringLiteral("it isn't an MP3: no MPEG audio frames in it"));
        return r;
    }
    // a Xing/Info frame (and the LAME header in it)?
    const int side = first.version == 1 ? (first.channels == 2 ? 32 : 17) : (first.channels == 2 ? 17 : 9);
    const qint64 x = at + 4 + side;
    QString mode;
    int delay = 0, padding = 0;
    bool xing = false;
    if (x + 8 <= d.size() && (d.mid(x, 4) == "Xing" || d.mid(x, 4) == "Info")) {
        xing = true;
        const bool info = d.mid(x, 4) == "Info";
        const quint32 flags = be32(d.constData() + x + 4);
        qint64 p = x + 8;
        if (flags & 1) p += 4;
        if (flags & 2) p += 4;
        if (flags & 4) p += 100;
        if (flags & 8) p += 4;
        if (p + 24 <= d.size() && (d.mid(p, 4) == "LAME" || d.mid(p, 4) == "Lavc" || d.mid(p, 4) == "Lavf")) {
            const int method = uchar(d[p + 9]) & 0x0f;
            mode = (method == 1 || method == 8) ? QStringLiteral("CBR")
                 : (method == 2 || method == 9) ? QStringLiteral("ABR")
                 : (method >= 3 && method <= 6) ? QStringLiteral("VBR") : QString();
            const uchar *dp = reinterpret_cast<const uchar *>(d.constData() + p + 21);
            delay = (dp[0] << 4) | (dp[1] >> 4);
            padding = ((dp[1] & 0x0f) << 8) | dp[2];
        }
        if (mode.isEmpty())
            mode = info ? QStringLiteral("CBR") : QStringLiteral("VBR");
    }
    // count the frames (the Xing one isn't sound)
    const qint64 end = d.size() - (hasId3v1(d) ? 128 : 0);
    qint64 frames = 0, bytes = 0;
    bool sameRate = true;
    qint64 p = at;
    Mp3Frame f;
    if (xing && frameAt(d, p, &f))
        p += f.length;
    while (p + 4 <= end && frameAt(d, p, &f)) {
        if (f.bitrate != first.bitrate && frames > 0)
            sameRate = false;
        ++frames;
        bytes += f.length;
        p += f.length;
    }
    if (mode.isEmpty())
        mode = sameRate ? QStringLiteral("CBR") : QStringLiteral("VBR");
    const qint64 samples = std::max<qint64>(0, frames * first.samples - delay - padding);
    const qint64 ms = samples * 1000 / first.rate;
    r.insert(QStringLiteral("ok"), true);
    r.insert(QStringLiteral("format"), QStringLiteral("MP3"));
    r.insert(QStringLiteral("sampleRate"), first.rate);
    r.insert(QStringLiteral("channels"), first.channels);
    r.insert(QStringLiteral("frames"), samples);
    r.insert(QStringLiteral("duration"), ms);
    r.insert(QStringLiteral("mode"), mode);
    r.insert(QStringLiteral("bitrate"), mode == QLatin1String("CBR") && sameRate
                                            ? first.bitrate
                                            : int(std::lround(bytes * 8.0 / std::max<qint64>(1, frames * first.samples * 1000LL / first.rate))));
    return r;
}

QVariantMap flacInfo(const QByteArray &d, qint64 start)
{
    QVariantMap r;
    if (d.mid(start, 4) != "fLaC" || d.size() < start + 4 + 4 + 34) {
        r.insert(QStringLiteral("error"), QStringLiteral("it isn't a FLAC"));
        return r;
    }
    const uchar *s = reinterpret_cast<const uchar *>(d.constData() + start + 8);
    const int rate = (s[10] << 12) | (s[11] << 4) | (s[12] >> 4);
    const int channels = ((s[12] >> 1) & 7) + 1;
    const int bits = (((s[12] & 1) << 4) | (s[13] >> 4)) + 1;
    const qint64 total = (qint64(s[13] & 0x0f) << 32) | (qint64(s[14]) << 24) | (qint64(s[15]) << 16) | (qint64(s[16]) << 8) | s[17];
    if (rate <= 0) {
        r.insert(QStringLiteral("error"), QStringLiteral("the FLAC's STREAMINFO is broken"));
        return r;
    }
    const qint64 ms = total * 1000 / rate;
    r.insert(QStringLiteral("ok"), true);
    r.insert(QStringLiteral("format"), QStringLiteral("FLAC"));
    r.insert(QStringLiteral("sampleRate"), rate);
    r.insert(QStringLiteral("channels"), channels);
    r.insert(QStringLiteral("bits"), bits);
    r.insert(QStringLiteral("frames"), total);
    r.insert(QStringLiteral("duration"), ms);
    r.insert(QStringLiteral("bitrate"), int(std::lround(d.size() * 8.0 / std::max<qint64>(1, ms))));
    return r;
}

// --- ID3v2 frames ----------------------------------------------------------------------

struct RawFrame
{
    QByteArray id, body;
    quint16 flags = 0;
};

// the tag's frames (2.3 and 2.4; a 2.2 tag isn't read)
QList<RawFrame> framesOf(const QByteArray &d, int *version)
{
    QList<RawFrame> out;
    qint64 size = 0;
    *version = id3v2At(d, &size);
    if (*version < 3 || *version > 4)
        return out;
    QByteArray tag = d.mid(10, int(syncsafe(d.constData() + 6)));
    const uchar flags = uchar(d[5]);
    if ((flags & 0x80) && *version == 3)
        tag.replace(QByteArray("\xff\x00", 2), QByteArray("\xff", 1));
    qint64 p = 0;
    if (flags & 0x40) // an extended header
        p = *version == 3 ? 4 + be32(tag.constData()) : syncsafe(tag.constData());
    while (p + 10 <= tag.size()) {
        const QByteArray id = tag.mid(p, 4);
        if (id.at(0) == '\0')
            break;
        const quint32 len = *version == 4 ? syncsafe(tag.constData() + p + 4) : be32(tag.constData() + p + 4);
        if (p + 10 + len > quint32(tag.size()))
            break;
        RawFrame f;
        f.id = id;
        f.flags = qFromBigEndian<quint16>(tag.constData() + p + 8);
        f.body = tag.mid(p + 10, len);
        if (*version == 4 && (f.flags & 0x02)) // (a frame of its own unsynchronised)
            f.body.replace(QByteArray("\xff\x00", 2), QByteArray("\xff", 1));
        out << f;
        p += 10 + len;
    }
    return out;
}

// text in an encoding (0 Latin-1, 1 UTF-16 with its BOM, 2 UTF-16BE, 3 UTF-8): what's
// up to its terminator, and where after it (`end`)
QString decodeText(int enc, const QByteArray &b, int from, int *end = nullptr)
{
    const bool wide = enc == 1 || enc == 2;
    int stop = b.size();
    if (wide) {
        for (int i = from; i + 1 < b.size(); i += 2)
            if (b[i] == '\0' && b[i + 1] == '\0') {
                stop = i;
                break;
            }
    } else {
        const int z = b.indexOf('\0', from);
        if (z >= 0)
            stop = z;
    }
    if (end)
        *end = std::min<int>(b.size(), stop + (wide ? 2 : 1));
    const QByteArray raw = b.mid(from, stop - from);
    switch (enc) {
    case 0: return QString::fromLatin1(raw);
    case 3: return QString::fromUtf8(raw);
    case 2: {
        QStringDecoder dec(QStringDecoder::Utf16BE);
        return dec(raw);
    }
    default: {
        QStringDecoder dec(raw.startsWith("\xfe\xff") ? QStringDecoder::Utf16BE : QStringDecoder::Utf16LE);
        QString s = dec(raw.startsWith("\xff\xfe") || raw.startsWith("\xfe\xff") ? raw.mid(2) : raw);
        return s;
    }
    }
}

QString frameText(const RawFrame &f)
{
    if (f.body.isEmpty())
        return QString();
    // (2.4's several values, each ended by a nul: the first)
    return decodeText(uchar(f.body[0]), f.body, 1).trimmed();
}

QByteArray encodeText(int enc, const QString &s, bool terminate)
{
    QByteArray b;
    if (enc == 1) {
        b.append("\xff\xfe", 2);
        for (QChar c : s) {
            b.append(char(c.unicode() & 0xff));
            b.append(char(c.unicode() >> 8));
        }
        if (terminate)
            b.append("\0\0", 2);
    } else if (enc == 3) {
        b = s.toUtf8();
        if (terminate)
            b.append('\0');
    } else {
        for (QChar c : s)
            b.append(c.unicode() < 256 ? char(c.unicode()) : '?');
        if (terminate)
            b.append('\0');
    }
    return b;
}

const char *const kGenres[] = {
    "Blues", "Classic Rock", "Country", "Dance", "Disco", "Funk", "Grunge", "Hip-Hop", "Jazz", "Metal",
    "New Age", "Oldies", "Other", "Pop", "R&B", "Rap", "Reggae", "Rock", "Techno", "Industrial",
    "Alternative", "Ska", "Death Metal", "Pranks", "Soundtrack", "Euro-Techno", "Ambient", "Trip-Hop", "Vocal", "Jazz+Funk",
    "Fusion", "Trance", "Classical", "Instrumental", "Acid", "House", "Game", "Sound Clip", "Gospel", "Noise",
    "AlternRock", "Bass", "Soul", "Punk", "Space", "Meditative", "Instrumental Pop", "Instrumental Rock", "Ethnic", "Gothic",
    "Darkwave", "Techno-Industrial", "Electronic", "Pop-Folk", "Eurodance", "Dream", "Southern Rock", "Comedy", "Cult", "Gangsta",
    "Top 40", "Christian Rap", "Pop/Funk", "Jungle", "Native American", "Cabaret", "New Wave", "Psychadelic", "Rave", "Showtunes",
    "Trailer", "Lo-Fi", "Tribal", "Acid Punk", "Acid Jazz", "Polka", "Retro", "Musical", "Rock & Roll", "Hard Rock",
};

QByteArray id3v1Tag(const QVariantMap &t)
{
    QByteArray b("TAG");
    auto field = [&](const QString &s, int n) {
        QByteArray f = encodeText(0, s, false).left(n);
        f.append(QByteArray(n - f.size(), '\0'));
        b.append(f);
    };
    field(t.value(QStringLiteral("title")).toString(), 30);
    field(t.value(QStringLiteral("artist")).toString(), 30);
    field(t.value(QStringLiteral("album")).toString(), 30);
    const int year = t.value(QStringLiteral("year")).toInt();
    field(year > 0 ? QString::number(year) : QString(), 4);
    field(t.value(QStringLiteral("comment")).toString(), 28);
    b.append('\0');
    b.append(char(qBound(0, t.value(QStringLiteral("track")).toInt(), 255)));
    uchar genre = 255;
    const QString g = t.value(QStringLiteral("genre")).toString();
    for (int i = 0; i < int(sizeof kGenres / sizeof *kGenres); ++i)
        if (g.compare(QLatin1String(kGenres[i]), Qt::CaseInsensitive) == 0)
            genre = uchar(i);
    b.append(char(genre));
    return b;
}

QString expandHome(const QString &path)
{
    if (path == QLatin1String("~") || path.startsWith(QLatin1String("~/")))
        return QDir::homePath() + path.mid(1);
    return path;
}

} // namespace

namespace SoundFiles {

QVariantMap info(const QString &path)
{
    QVariantMap r { { QStringLiteral("ok"), false }, { QStringLiteral("error"), QString() } };
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        r.insert(QStringLiteral("error"), QStringLiteral("%1 can't be read: %2").arg(path, f.errorString()));
        return r;
    }
    const QByteArray head = f.read(12);
    if (head.startsWith("RIFF") && head.mid(8, 4) == "WAVE") {
        f.close();
        WavReader w;
        if (!w.open(path)) {
            r.insert(QStringLiteral("error"), w.errorString());
            return r;
        }
        return { { QStringLiteral("ok"), true }, { QStringLiteral("error"), QString() },
                 { QStringLiteral("format"), QStringLiteral("WAV") }, { QStringLiteral("sampleRate"), w.sampleRate() },
                 { QStringLiteral("channels"), w.channels() }, { QStringLiteral("bits"), w.bits() },
                 { QStringLiteral("float"), w.isFloat() }, { QStringLiteral("frames"), w.frames() },
                 { QStringLiteral("duration"), w.durationMs() },
                 { QStringLiteral("bitrate"), int(std::lround(double(w.sampleRate()) * w.channels() * w.bits() / 1000.0)) },
                 { QStringLiteral("tags"), QVariantMap { { QStringLiteral("id3v2"), QString() }, { QStringLiteral("id3v1"), false } } } };
    }
    f.seek(0);
    const QByteArray d = f.readAll();
    qint64 tagSize = 0;
    const int v2 = id3v2At(d, &tagSize);
    const QVariantMap tags { { QStringLiteral("id3v2"), v2 ? QStringLiteral("2.%1").arg(v2) : QString() },
                             { QStringLiteral("id3v1"), hasId3v1(d) } };
    QVariantMap out = d.mid(tagSize, 4) == "fLaC" ? flacInfo(d, tagSize) : mp3Info(d, tagSize);
    if (!out.value(QStringLiteral("ok")).toBool()) {
        out.insert(QStringLiteral("ok"), false);
        out.insert(QStringLiteral("error"), QStringLiteral("%1: %2").arg(QFileInfo(path).fileName(),
                                                                        out.value(QStringLiteral("error")).toString()));
        return out;
    }
    out.insert(QStringLiteral("error"), QString());
    out.insert(QStringLiteral("tags"), tags);
    return out;
}

} // namespace SoundFiles

namespace Id3 {

QString write(const QString &path, const QVariantMap &tags, const QVariantMap &options)
{
    const QString version = options.value(QStringLiteral("version"), QStringLiteral("2.3")).toString();
    if (version != QLatin1String("2.3") && version != QLatin1String("2.4"))
        return QStringLiteral("version is \"2.3\" or \"2.4\"");
    const int major = version == QLatin1String("2.4") ? 4 : 3;
    const QString encName = options.value(QStringLiteral("encoding"), major == 3 ? QStringLiteral("UTF-16") : QStringLiteral("UTF-8"))
                                .toString().toUpper().remove(QLatin1Char('-'));
    int enc;
    if (encName == QLatin1String("UTF16"))
        enc = 1;
    else if (encName == QLatin1String("UTF8") && major == 4)
        enc = 3;
    else if (encName == QLatin1String("LATIN1") || encName == QLatin1String("ISO88591"))
        enc = 0;
    else
        return major == 3 ? QStringLiteral("encoding for 2.3 is \"UTF-16\" or \"Latin-1\"")
                          : QStringLiteral("encoding is \"UTF-8\", \"UTF-16\" or \"Latin-1\"");
    const bool replace = options.value(QStringLiteral("replace"), true).toBool();
    const bool v1 = options.value(QStringLiteral("id3v1"), false).toBool();

    QFile in(path);
    if (!in.open(QIODevice::ReadOnly))
        return QStringLiteral("%1 can't be read: %2").arg(path, in.errorString());
    const QByteArray d = in.readAll();
    in.close();
    qint64 oldSize = 0;
    id3v2At(d, &oldSize);
    Mp3Frame probe;
    {
        bool found = false;
        for (qint64 at = oldSize; at < std::min<qint64>(d.size(), oldSize + 65536) && !found; ++at)
            found = frameAt(d, at, &probe);
        if (!found)
            return QStringLiteral("%1 isn't an MP3").arg(QFileInfo(path).fileName());
    }

    // the frames
    QList<RawFrame> frames;
    auto text = [&](const char *id, const QString &value) {
        if (value.trimmed().isEmpty())
            return;
        RawFrame f;
        f.id = id;
        f.body.append(char(enc));
        f.body.append(encodeText(enc, value.trimmed(), false));
        frames << f;
    };
    auto str = [&](const char *key) { return tags.value(QLatin1String(key)).toString(); };
    auto num = [&](const char *key) { return tags.value(QLatin1String(key)).toInt(); };
    text("TIT2", str("title"));
    text("TPE1", str("artist"));
    text("TPE2", str("albumArtist"));
    text("TALB", str("album"));
    if (num("year") > 0)
        text(major == 3 ? "TYER" : "TDRC", QString::number(num("year")));
    text("TCON", str("genre"));
    if (num("track") > 0)
        text("TRCK", num("trackTotal") > 0 ? QStringLiteral("%1/%2").arg(num("track")).arg(num("trackTotal")) : QString::number(num("track")));
    if (num("disc") > 0 && (num("discTotal") > 1 || (num("discTotal") <= 0 && num("disc") > 1)))
        text("TPOS", num("discTotal") > 0 ? QStringLiteral("%1/%2").arg(num("disc")).arg(num("discTotal")) : QString::number(num("disc")));
    text("TPUB", str("label"));
    if (!str("comment").trimmed().isEmpty()) {
        RawFrame f;
        f.id = "COMM";
        f.body.append(char(enc));
        f.body.append("eng");
        f.body.append(encodeText(enc, QString(), true));
        f.body.append(encodeText(enc, str("comment").trimmed(), false));
        frames << f;
    }
    const QString cover = expandHome(str("cover").startsWith(QLatin1String("file://")) ? QUrl(str("cover")).toLocalFile() : str("cover"));
    if (!cover.isEmpty()) {
        QFile pic(cover);
        if (!pic.open(QIODevice::ReadOnly))
            return QStringLiteral("the cover %1 can't be read: %2").arg(cover, pic.errorString());
        const QByteArray bytes = pic.readAll();
        QByteArray mime;
        if (bytes.startsWith("\xff\xd8"))
            mime = "image/jpeg";
        else if (bytes.startsWith("\x89PNG"))
            mime = "image/png";
        else
            return QStringLiteral("the cover %1 isn't a JPEG or a PNG").arg(QFileInfo(cover).fileName());
        RawFrame f;
        f.id = "APIC";
        f.body.append('\0'); // (its description's encoding: Latin-1, and it has none)
        f.body.append(mime);
        f.body.append('\0');
        f.body.append(char(3)); // the front cover
        f.body.append('\0');
        f.body.append(bytes);
        frames << f;
    }
    // the file's other frames, kept (from a tag of the same version)
    if (!replace) {
        int oldVersion = 0;
        const QList<RawFrame> old = framesOf(d, &oldVersion);
        if (oldVersion == major) {
            QSet<QByteArray> written;
            for (const RawFrame &f : std::as_const(frames))
                written.insert(f.id);
            written.insert(major == 3 ? "TDRC" : "TYER");
            for (const RawFrame &f : old) {
                if (written.contains(f.id))
                    continue;
                frames << f;
            }
        }
    }

    QByteArray body;
    for (const RawFrame &f : std::as_const(frames)) {
        body.append(f.id);
        body.append(major == 4 ? syncsafeBytes(quint32(f.body.size())) : be32Bytes(quint32(f.body.size())));
        // (2.4's per-frame unsynchronisation flag isn't carried: the body is plain now)
        const quint16 flags = major == 4 ? quint16(f.flags & ~0x0003) : f.flags;
        body.append(char(flags >> 8));
        body.append(char(flags & 0xff));
        body.append(f.body);
    }
    body.append(QByteArray(1024, '\0')); // padding, for a change later without rewriting
    QByteArray out("ID3");
    out.append(char(major));
    out.append('\0');
    out.append('\0');
    out.append(syncsafeBytes(quint32(body.size())));
    out.append(body);
    QByteArray audio = d.mid(oldSize);
    if (hasId3v1(audio) && (v1 || replace))
        audio.chop(128);
    out.append(audio);
    if (v1)
        out.append(id3v1Tag(tags));

    QSaveFile save(path);
    if (!save.open(QIODevice::WriteOnly))
        return QStringLiteral("can't write %1: %2").arg(path, save.errorString());
    if (save.write(out) != out.size() || !save.commit())
        return QStringLiteral("can't write %1: %2").arg(path, save.errorString().isEmpty() ? QStringLiteral("no room left?") : save.errorString());
    return QString();
}

QVariantMap read(const QString &path)
{
    QVariantMap r;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return r;
    const QByteArray head = f.read(10);
    qint64 size = 0;
    if (id3v2At(head, &size) == 0)
        return r;
    f.seek(0);
    const QByteArray d = f.read(size + 10);
    int version = 0;
    const QList<RawFrame> frames = framesOf(d, &version);
    auto pair = [](const QString &s, int *n, int *total) {
        *n = s.section(QLatin1Char('/'), 0, 0).trimmed().toInt();
        *total = s.section(QLatin1Char('/'), 1, 1).trimmed().toInt();
    };
    for (const RawFrame &fr : frames) {
        const QByteArray id = fr.id;
        if (id == "TIT2") r.insert(QStringLiteral("title"), frameText(fr));
        else if (id == "TPE1") r.insert(QStringLiteral("artist"), frameText(fr));
        else if (id == "TPE2") r.insert(QStringLiteral("albumArtist"), frameText(fr));
        else if (id == "TALB") r.insert(QStringLiteral("album"), frameText(fr));
        else if (id == "TCON") r.insert(QStringLiteral("genre"), frameText(fr));
        else if (id == "TPUB") r.insert(QStringLiteral("label"), frameText(fr));
        else if (id == "TYER" || id == "TDRC") r.insert(QStringLiteral("year"), frameText(fr).left(4).toInt());
        else if (id == "TRCK") {
            int n, t;
            pair(frameText(fr), &n, &t);
            r.insert(QStringLiteral("trackNumber"), n);
            r.insert(QStringLiteral("trackTotal"), t);
        } else if (id == "TPOS") {
            int n, t;
            pair(frameText(fr), &n, &t);
            r.insert(QStringLiteral("discNumber"), n);
            r.insert(QStringLiteral("discTotal"), t);
        } else if (id == "COMM" && fr.body.size() > 4 && !r.contains(QStringLiteral("comment"))) {
            const int enc = uchar(fr.body[0]);
            int after = 4;
            decodeText(enc, fr.body, 4, &after);
            r.insert(QStringLiteral("comment"), decodeText(enc, fr.body, after).trimmed());
        } else if (id == "APIC" && fr.body.size() > 4 && !r.contains(QStringLiteral("cover"))) {
            const int enc = uchar(fr.body[0]);
            const int z = fr.body.indexOf('\0', 1);
            if (z < 0)
                continue;
            const QByteArray mime = fr.body.mid(1, z - 1);
            int after = z + 2;
            decodeText(enc, fr.body, z + 2, &after);
            r.insert(QStringLiteral("cover"), fr.body.mid(after));
            r.insert(QStringLiteral("coverMime"), QString::fromLatin1(mime));
        }
    }
    r.insert(QStringLiteral("id3v2"), version ? QStringLiteral("2.%1").arg(version) : QString());
    return r;
}

} // namespace Id3
