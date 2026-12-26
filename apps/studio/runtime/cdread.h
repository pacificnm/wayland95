#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QVariantMap>

#include <atomic>
#include <functional>

// Audio CDs, for App.cd (appcd.h): the drives, a CD's table of contents, its
// MusicBrainz disc ID, barcode and CD-Text from the kernel's CD-ROM calls, and
// a track read into a WAV with libcdio-paranoia (loaded when it's first needed,
// as LAME is: no -dev package to build with). Nothing here is a QObject; what
// talks to a drive can take seconds, so call it off the main thread.
namespace CdRead {

constexpr int SectorBytes = 2352;     // 588 stereo 16-bit samples
constexpr int SectorsPerSecond = 75;
constexpr int LeadIn = 150;           // where sector 0 is, as MusicBrainz counts
constexpr int SessionGap = 11400;     // between a CD's music and the data session after it

struct Track
{
    int number = 0;
    bool audio = true;
    int start = 0;   // with the lead-in's 150 (track 1 is usually 150)
    int sectors = 0;
};

struct Disc
{
    QString error;
    QList<Track> tracks;
    int leadOut = 0;    // the whole disc's
    QString mcn;        // the barcode, 13 digits, or ""
    QVariantMap cdText; // { title, artist, tracks: [{ title, artist }] }, or empty
    // the music's: a data track after it isn't counted
    QString toc() const;    // "1 12 <lead-out> <offset 1> ... <offset 12>"
    QString discId() const; // MusicBrainz', 28 characters; "" with no music
};

struct Drive
{
    QString id, device, vendor, model;
    QString state;   // "empty", "open", "loading", "audio", "data", "mixed"
    QString problem; // why it can't be asked ("" if it can)
};

// the CD drives. `known`: as they were a moment ago; one that had a CD in it and
// still does isn't asked what kind it is again (it needn't spin up)
QList<Drive> drives(const QList<Drive> &known = {});

// a drive's CD: its tracks and lead-out (waiting, if it was just put in)
Disc toc(const QString &device, const std::atomic_bool &cancel);
// the same, with its barcode and CD-Text
Disc read(const QString &device, const std::atomic_bool &cancel);
// where each track ends: where the next starts, or 11400 sectors before a data session
void setLengths(Disc *disc);

// READ TOC's CD-Text packs (18 bytes each, no header) as { title, artist, tracks }
QVariantMap parseCdText(const QByteArray &packs, int trackCount);

// "" if it worked
QString eject(const QString &device);

struct RipProgress { double fraction = 0; double speed = 0; int rereads = 0; };
struct RipResult
{
    bool ok = false, cancelled = false;
    QString error, crc;
    qint64 bytes = 0, duration = 0;
    int badSectors = 0, rereads = 0;
};
// the next sector's 2352 bytes; `bad`: some of it couldn't be read; `rereads`: added to. null: `error`
using SectorSource = std::function<const char *(bool *bad, int *rereads, QString *error)>;

// `sectors` of them into a 44.1 kHz 16-bit stereo WAV: PATH.part, then renamed over PATH
RipResult writeWav(const SectorSource &next, int sectors, const QString &path, const std::atomic_bool &cancel,
                   const std::function<void(const RipProgress &)> &progress);
// a track off a real CD (libcdio-paranoia)
RipResult rip(const QString &device, const Track &track, const QString &path, bool careful,
              const std::atomic_bool &cancel, const std::function<void(const RipProgress &)> &progress);

} // namespace CdRead
