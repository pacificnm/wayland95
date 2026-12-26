#include "cdread.h"

#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLibrary>
#include <QMutex>
#include <QThread>
#include <QVector>

#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <type_traits>

#include <fcntl.h>
#include <linux/cdrom.h>
#include <scsi/sg.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace CdRead {

namespace {

struct Fd
{
    int fd = -1;
    explicit Fd(const QString &device) : fd(::open(QFile::encodeName(device).constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC)) { }
    ~Fd() { if (fd >= 0) ::close(fd); }
    Fd(const Fd &) = delete;
    Fd &operator=(const Fd &) = delete;
};

QString cantOpen(int error)
{
    if (error == EACCES || error == EPERM)
        return QStringLiteral("you aren't allowed to use the CD drive (add yourself to the cdrom group)");
    if (error == ENOENT || error == ENXIO || error == ENODEV)
        return QStringLiteral("the CD drive was unplugged");
    return QStringLiteral("the CD drive can't be opened: %1").arg(QString::fromLocal8Bit(strerror(error)));
}

int driveStatus(int fd) { return ::ioctl(fd, CDROM_DRIVE_STATUS, CDSL_CURRENT); }

// "" if there's a disc ready; else why not
QString notReady(int fd)
{
    switch (driveStatus(fd)) {
    case CDS_DISC_OK: return QString();
    case CDS_NO_INFO: return QString(); // (a drive that can't say: reading will)
    case CDS_TRAY_OPEN: return QStringLiteral("the drive is open");
    case CDS_DRIVE_NOT_READY: return QStringLiteral("the drive isn't ready");
    case CDS_NO_DISC: return QStringLiteral("there's no CD in the drive");
    }
    return QStringLiteral("the CD drive was unplugged");
}

QString sysText(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()).simplified() : QString();
}

// READ TOC/PMA/ATIP, format 5: the CD-Text packs (empty: none, or the drive can't)
QByteArray readCdTextPacks(int fd)
{
    auto ask = [fd](int size) {
        QByteArray out(size, '\0');
        unsigned char cmd[10] = { 0x43, 0, 5, 0, 0, 0, 0, (unsigned char)(size >> 8), (unsigned char)(size & 0xff), 0 };
        unsigned char sense[32] = {};
        sg_io_hdr_t io;
        memset(&io, 0, sizeof io);
        io.interface_id = 'S';
        io.dxfer_direction = SG_DXFER_FROM_DEV;
        io.cmd_len = sizeof cmd;
        io.cmdp = cmd;
        io.mx_sb_len = sizeof sense;
        io.sbp = sense;
        io.dxfer_len = unsigned(size);
        io.dxferp = out.data();
        io.timeout = 20000;
        if (::ioctl(fd, SG_IO, &io) < 0 || (io.info & SG_INFO_OK_MASK) != SG_INFO_OK)
            return QByteArray();
        out.truncate(size - qBound(0, io.resid, size));
        return out;
    };
    const QByteArray head = ask(4);
    if (head.size() < 4)
        return {};
    // (its length counts from after itself)
    const int length = (uchar(head[0]) << 8 | uchar(head[1])) + 2;
    if (length < 4 + 18)
        return {};
    const QByteArray all = ask(qMin(length, 0xfffc));
    const int have = qMin(int(all.size()), length) - 4;
    return have < 18 ? QByteArray() : all.mid(4, have / 18 * 18);
}

QString sectorTime(int sectors)
{
    const int s = sectors / SectorsPerSecond;
    return QStringLiteral("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
}

// zlib's CRC-32
class Crc32
{
public:
    void add(const char *p, int n)
    {
        static const std::array<quint32, 256> table = [] {
            std::array<quint32, 256> t {};
            for (quint32 i = 0; i < 256; ++i) {
                quint32 c = i;
                for (int k = 0; k < 8; ++k)
                    c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
                t[i] = c;
            }
            return t;
        }();
        for (int i = 0; i < n; ++i)
            m_crc = table[(m_crc ^ uchar(p[i])) & 0xff] ^ (m_crc >> 8);
    }
    QString text() const { return QStringLiteral("%1").arg(m_crc ^ 0xffffffffu, 8, 16, QLatin1Char('0')).toUpper(); }

private:
    quint32 m_crc = 0xffffffffu;
};

QByteArray wavHeader(quint32 dataBytes)
{
    QByteArray h;
    auto put32 = [&h](quint32 v) { for (int i = 0; i < 4; ++i) h.append(char(v >> (8 * i) & 0xff)); };
    auto put16 = [&h](quint16 v) { h.append(char(v & 0xff)); h.append(char(v >> 8)); };
    h.append("RIFF"); put32(36 + dataBytes); h.append("WAVEfmt "); put32(16);
    put16(1); put16(2); put32(44100); put32(44100 * 4); put16(4); put16(16);
    h.append("data"); put32(dataBytes);
    return h;
}

// --- libcdio-paranoia, loaded when it's first needed ------------------------------------

struct Paranoia
{
    void *(*identify)(const char *, int, char **) = nullptr;
    int (*open)(void *) = nullptr;
    int (*close)(void *) = nullptr;
    void (*verbose)(void *, int, int) = nullptr;
    void *(*init)(void *) = nullptr;
    void (*free)(void *) = nullptr;
    void (*mode)(void *, int) = nullptr;
    int32_t (*seek)(void *, int32_t, int) = nullptr;
    int16_t *(*read)(void *, void (*)(long, int), int) = nullptr;
    QString problem;
};

// (paranoia.h's numbers)
constexpr int kModeCareful = 0xff ^ 0x20; // everything, but a sector that can't be read is given up on
constexpr int kModeFast = 0;
constexpr int kCbFixupEdge = 2, kCbFixupAtom = 3, kCbScratch = 4, kCbRepair = 5, kCbSkip = 6;
constexpr int kCbDropped = 10, kCbDuped = 11, kCbReadError = 12;

const Paranoia &paranoia()
{
    static QMutex mutex;
    static Paranoia p;
    static bool tried = false;
    QMutexLocker lock(&mutex);
    if (tried)
        return p;
    tried = true;
    static QLibrary cdda, para;
    cdda.setFileNameAndVersion(QStringLiteral("cdio_cdda"), 2);
    para.setFileNameAndVersion(QStringLiteral("cdio_paranoia"), 2);
    if (!cdda.load() || !para.load()) {
        p.problem = QStringLiteral("libcdio-paranoia isn't installed (the libcdio-paranoia2t64 package), so a CD can't be ripped");
        return p;
    }
    bool all = true;
    auto get = [&all](QLibrary &lib, auto &fn, const char *name) {
        fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(lib.resolve(name));
        all = all && fn;
    };
    get(cdda, p.identify, "cdio_cddap_identify");
    get(cdda, p.open, "cdio_cddap_open");
    get(cdda, p.close, "cdio_cddap_close");
    get(cdda, p.verbose, "cdio_cddap_verbose_set");
    get(para, p.init, "cdio_paranoia_init");
    get(para, p.free, "cdio_paranoia_free");
    get(para, p.mode, "cdio_paranoia_modeset");
    get(para, p.seek, "cdio_paranoia_seek");
    get(para, p.read, "cdio_paranoia_read_limited");
    if (!all)
        p.problem = QStringLiteral("%1 hasn't what's needed to rip a CD").arg(para.fileName());
    return p;
}

// what the library says about the sector it's reading (its callback has no data of
// its own; a rip has a thread to itself)
thread_local int t_skipped = 0, t_failed = 0, t_fixed = 0;
void heard(long, int what)
{
    if (what == kCbSkip)
        ++t_skipped;
    else if (what == kCbReadError)
        ++t_failed;
    if (what == kCbFixupEdge || what == kCbFixupAtom || what == kCbScratch || what == kCbRepair || what == kCbDropped
        || what == kCbDuped || what == kCbReadError)
        ++t_fixed;
}

} // namespace

// ------------------------------------------------------------------ the disc

namespace {
int musicTracks(const Disc &d)
{
    int last = 0;
    for (int i = 0; i < d.tracks.size(); ++i)
        if (d.tracks.at(i).audio)
            last = i + 1;
    return last; // (data tracks before the music are counted, as MusicBrainz does)
}
int musicLeadOut(const Disc &d)
{
    const int n = musicTracks(d);
    return n < d.tracks.size() ? d.tracks.at(n).start - SessionGap : d.leadOut;
}
} // namespace

QString Disc::toc() const
{
    const int n = musicTracks(*this);
    if (!n)
        return QString();
    QStringList t { QString::number(tracks.first().number), QString::number(tracks.at(n - 1).number), QString::number(musicLeadOut(*this)) };
    for (int i = 0; i < n; ++i)
        t << QString::number(tracks.at(i).start);
    return t.join(QLatin1Char(' '));
}

QString Disc::discId() const
{
    const int n = musicTracks(*this);
    if (!n)
        return QString();
    auto hex = [](int v, int width) { return QByteArray::number(v, 16).toUpper().rightJustified(width, '0'); };
    QByteArray s = hex(tracks.first().number, 2) + hex(tracks.at(n - 1).number, 2) + hex(musicLeadOut(*this), 8);
    for (int number = 1; number <= 99; ++number) {
        int at = 0;
        for (int i = 0; i < n; ++i)
            if (tracks.at(i).number == number)
                at = tracks.at(i).start;
        s += hex(at, 8);
    }
    QByteArray id = QCryptographicHash::hash(s, QCryptographicHash::Sha1).toBase64();
    id.replace('+', '.').replace('/', '_').replace('=', '-');
    return QString::fromLatin1(id);
}

void setLengths(Disc *disc)
{
    for (int i = 0; i < disc->tracks.size(); ++i) {
        Track &t = disc->tracks[i];
        const bool last = i + 1 == disc->tracks.size();
        int end = last ? disc->leadOut : disc->tracks.at(i + 1).start;
        if (!last && t.audio && i + 1 == musicTracks(*disc))
            end -= SessionGap;
        t.sectors = qMax(0, end - t.start);
    }
}

QList<Drive> drives(const QList<Drive> &known)
{
    QList<Drive> found;
    const QStringList names = QDir(QStringLiteral("/sys/class/block")).entryList({ QStringLiteral("sr*") }, QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &name : names) {
        Drive d;
        d.id = name;
        d.device = QStringLiteral("/dev/") + name;
        const QString sys = QStringLiteral("/sys/class/block/%1/device/").arg(name);
        d.vendor = sysText(sys + QStringLiteral("vendor"));
        d.model = sysText(sys + QStringLiteral("model"));
        d.state = QStringLiteral("empty");
        Fd fd(d.device);
        if (fd.fd < 0) {
            d.problem = cantOpen(errno);
            found << d;
            continue;
        }
        const int status = driveStatus(fd.fd);
        if (status == CDS_TRAY_OPEN)
            d.state = QStringLiteral("open");
        else if (status == CDS_DRIVE_NOT_READY)
            d.state = QStringLiteral("loading");
        else if (status == CDS_DISC_OK || status == CDS_NO_INFO) {
            static const QStringList discs { QStringLiteral("audio"), QStringLiteral("data"), QStringLiteral("mixed") };
            QString was;
            for (const Drive &k : known)
                if (k.id == d.id && discs.contains(k.state))
                    was = k.state;
            if (!was.isEmpty() && status == CDS_DISC_OK) {
                d.state = was;
            } else {
                switch (::ioctl(fd.fd, CDROM_DISC_STATUS, CDSL_CURRENT)) {
                case CDS_AUDIO: d.state = QStringLiteral("audio"); break;
                case CDS_MIXED: d.state = QStringLiteral("mixed"); break;
                case CDS_DATA_1: case CDS_DATA_2: case CDS_XA_2_1: case CDS_XA_2_2: d.state = QStringLiteral("data"); break;
                default: break; // (a blank one)
                }
            }
        }
        found << d;
    }
    return found;
}

Disc toc(const QString &device, const std::atomic_bool &cancel)
{
    Disc disc;
    Fd fd(device);
    if (fd.fd < 0) {
        disc.error = cantOpen(errno);
        return disc;
    }
    // (just put in: it takes a while to spin up)
    for (int i = 0; i < 100 && driveStatus(fd.fd) == CDS_DRIVE_NOT_READY && !cancel; ++i)
        QThread::msleep(200);
    disc.error = notReady(fd.fd);
    if (!disc.error.isEmpty())
        return disc;

    cdrom_tochdr header {};
    if (::ioctl(fd.fd, CDROMREADTOCHDR, &header) < 0) {
        disc.error = errno == ENOMEDIUM ? QStringLiteral("there's no CD in the drive") : QStringLiteral("its table of contents can't be read (a blank or damaged disc?)");
        return disc;
    }
    auto entry = [&fd](int track, cdrom_tocentry *e) {
        memset(e, 0, sizeof *e);
        e->cdte_track = __u8(track);
        e->cdte_format = CDROM_LBA;
        return ::ioctl(fd.fd, CDROMREADTOCENTRY, e) >= 0;
    };
    cdrom_tocentry e;
    for (int t = header.cdth_trk0; t <= header.cdth_trk1; ++t) {
        if (!entry(t, &e)) {
            disc.error = QStringLiteral("its table of contents can't be read");
            return disc;
        }
        Track track;
        track.number = t;
        track.audio = !(e.cdte_ctrl & CDROM_DATA_TRACK);
        track.start = e.cdte_addr.lba + LeadIn;
        disc.tracks << track;
    }
    if (!entry(CDROM_LEADOUT, &e)) {
        disc.error = QStringLiteral("its table of contents can't be read");
        return disc;
    }
    disc.leadOut = e.cdte_addr.lba + LeadIn;
    setLengths(&disc);
    if (!musicTracks(disc))
        disc.error = QStringLiteral("there's no music on it (a data disc)");
    return disc;
}

Disc read(const QString &device, const std::atomic_bool &cancel)
{
    Disc disc = toc(device, cancel);
    Fd fd(device);
    if (!disc.error.isEmpty() || fd.fd < 0)
        return disc;
    if (!cancel) {
        cdrom_mcn mcn {};
        if (::ioctl(fd.fd, CDROM_GET_MCN, &mcn) >= 0) {
            const QString s = QString::fromLatin1(reinterpret_cast<const char *>(mcn.medium_catalog_number), 13);
            bool digits = true, some = false;
            for (const QChar c : s) {
                digits = digits && c >= QLatin1Char('0') && c <= QLatin1Char('9');
                some = some || c != QLatin1Char('0');
            }
            if (digits && some)
                disc.mcn = s;
        }
    }
    if (!cancel)
        disc.cdText = parseCdText(readCdTextPacks(fd.fd), int(disc.tracks.size()));
    return disc;
}

QVariantMap parseCdText(const QByteArray &packs, int trackCount)
{
    // each pack: its kind (0x80 titles, 0x81 performers, 0x8f sizes), the track its text
    // starts in, a counter, the block (language; the first only) and character position,
    // 12 bytes of text, a CRC. The texts run on from pack to pack, each ending in a 0.
    QByteArray titles, artists;
    int titlesFrom = -1, artistsFrom = -1;
    int charset = 0;
    for (int i = 0; i + 18 <= packs.size(); i += 18) {
        const uchar *p = reinterpret_cast<const uchar *>(packs.constData()) + i;
        if ((p[3] >> 4 & 7) != 0)
            continue;
        if (p[3] & 0x80)
            return {}; // (two bytes a character: Japanese, not read)
        if (p[0] == 0x80 || p[0] == 0x81) {
            QByteArray &text = p[0] == 0x80 ? titles : artists;
            int &from = p[0] == 0x80 ? titlesFrom : artistsFrom;
            if (from < 0)
                from = p[1] & 0x7f;
            text.append(reinterpret_cast<const char *>(p + 4), 12);
        } else if (p[0] == 0x8f && p[1] == 0) {
            charset = p[4];
        }
    }
    if (charset == 0x80)
        return {};
    auto split = [trackCount](const QByteArray &text, int from) {
        QStringList out;
        for (int i = 0; i <= trackCount; ++i)
            out << QString();
        if (from < 0)
            return out;
        const QList<QByteArray> parts = text.split('\0');
        // (what's after the last 0 is a text cut short, or nothing)
        for (int i = 0; i + 1 < parts.size() && from + i <= trackCount; ++i) {
            QString s = QString::fromLatin1(parts.at(i)).trimmed();
            if (parts.at(i) == "\t" && from + i > 0)
                s = out.at(from + i - 1); // (a tab: the same as the one before)
            out[from + i] = s;
        }
        return out;
    };
    const QStringList t = split(titles, titlesFrom), a = split(artists, artistsFrom);
    if (t.join(QString()).isEmpty() && a.join(QString()).isEmpty())
        return {};
    QVariantList list;
    for (int i = 1; i <= trackCount; ++i)
        list << QVariantMap { { QStringLiteral("title"), t.at(i) }, { QStringLiteral("artist"), a.at(i) } };
    return { { QStringLiteral("title"), t.at(0) }, { QStringLiteral("artist"), a.at(0) }, { QStringLiteral("tracks"), list } };
}

QString eject(const QString &device)
{
    Fd fd(device);
    if (fd.fd < 0)
        return cantOpen(errno);
    ::ioctl(fd.fd, CDROM_LOCKDOOR, 0);
    if (::ioctl(fd.fd, CDROMEJECT) >= 0)
        return QString();
    if (errno == EBUSY)
        return QStringLiteral("busy: a program is using the disc");
    return QStringLiteral("the drive won't open: %1").arg(QString::fromLocal8Bit(strerror(errno)));
}

// ------------------------------------------------------------------ ripping

RipResult writeWav(const SectorSource &next, int sectors, const QString &path, const std::atomic_bool &cancel,
                   const std::function<void(const RipProgress &)> &progress)
{
    RipResult r;
    const QString part = path + QStringLiteral(".part");
    QFile f(part);
    auto stop = [&](const QString &error) {
        f.close();
        QFile::remove(part);
        r.ok = false;
        r.error = error;
        return r;
    };
    QDir().mkpath(QFileInfo(path).absolutePath());
    const qint64 data = qint64(sectors) * SectorBytes;
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(wavHeader(quint32(data))) != 44)
        return stop(QStringLiteral("%1 can't be written: %2").arg(path, f.errorString()));

    Crc32 crc;
    QElapsedTimer clock, said;
    clock.start();
    progress({ 0, 0, 0 });
    said.start();
    int badRun = 0;
    for (int i = 0; i < sectors; ++i) {
        if (cancel) {
            r.cancelled = true;
            return stop(QStringLiteral("cancelled"));
        }
        bool bad = false;
        QString error;
        const char *p = next(&bad, &r.rereads, &error);
        if (!p)
            return stop(error.isEmpty() ? QStringLiteral("the disc can't be read at %1").arg(sectorTime(i)) : error);
        r.badSectors += bad;
        badRun = bad ? badRun + 1 : 0;
        // (two whole seconds of nothing: that part of the disc is gone, and each sector's slow)
        if (badRun >= 2 * SectorsPerSecond)
            return stop(QStringLiteral("the disc can't be read at %1").arg(sectorTime(i - badRun + 1)));
        crc.add(p, SectorBytes);
        if (f.write(p, SectorBytes) != SectorBytes)
            return stop(QStringLiteral("%1 can't be written: %2").arg(path, f.errorString()));
        if (said.elapsed() >= 250) {
            said.restart();
            const double seconds = clock.elapsed() / 1000.0;
            progress({ double(i + 1) / sectors, (i + 1) / double(SectorsPerSecond) / seconds, r.rereads });
        }
    }
    if (!f.flush() || ::fsync(f.handle()) != 0)
        return stop(QStringLiteral("%1 can't be written: %2").arg(path, QString::fromLocal8Bit(strerror(errno))));
    f.close();
    if (::rename(QFile::encodeName(part).constData(), QFile::encodeName(path).constData()) != 0)
        return stop(QStringLiteral("%1 can't be written: %2").arg(path, QString::fromLocal8Bit(strerror(errno))));
    r.ok = true;
    r.bytes = data + 44;
    r.duration = qRound64(sectors * 1000.0 / SectorsPerSecond);
    r.crc = crc.text();
    progress({ 1, sectors / double(SectorsPerSecond) / qMax(0.001, clock.elapsed() / 1000.0), r.rereads });
    return r;
}

RipResult rip(const QString &device, const Track &track, const QString &path, bool careful,
              const std::atomic_bool &cancel, const std::function<void(const RipProgress &)> &progress)
{
    RipResult r;
    const Paranoia &lib = paranoia();
    if (!lib.problem.isEmpty()) {
        r.error = lib.problem;
        return r;
    }
    Fd fd(device);
    r.error = fd.fd < 0 ? cantOpen(errno) : notReady(fd.fd);
    if (!r.error.isEmpty())
        return r;
    void *drive = lib.identify(QFile::encodeName(device).constData(), 0, nullptr);
    if (!drive) {
        r.error = QStringLiteral("the drive can't read music CDs");
        return r;
    }
    lib.verbose(drive, 0, 0);
    if (lib.open(drive) != 0) {
        lib.close(drive);
        r.error = QStringLiteral("the CD can't be opened");
        return r;
    }
    void *p = lib.init(drive);
    lib.mode(p, careful ? kModeCareful : kModeFast);
    if (lib.seek(p, track.start - LeadIn, SEEK_SET) < 0) {
        r.error = QStringLiteral("the track isn't on the disc");
    } else {
        r = writeWav([&](bool *bad, int *rereads, QString *error) -> const char * {
            t_skipped = t_failed = t_fixed = 0;
            const int16_t *s = lib.read(p, heard, 20);
            // (careful: a read error that was got round isn't a bad spot; a skip is)
            *bad = t_skipped > 0 || (!careful && t_failed > 0);
            *rereads += t_fixed;
            if (!s || *bad) {
                const QString why = notReady(fd.fd);
                if (!why.isEmpty()) {
                    *error = why == QLatin1String("the CD drive was unplugged") ? why : QStringLiteral("the CD was taken out");
                    return nullptr;
                }
            }
            return reinterpret_cast<const char *>(s);
        }, track.sectors, path, cancel, progress);
    }
    lib.free(p);
    lib.close(drive);
    return r;
}

} // namespace CdRead
