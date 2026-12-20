#pragma once

// What's in a sound file, and an MP3's tags.
//
// SoundFiles::info(path): a WAV's, an MP3's or a FLAC's
//   { ok, error, format: "WAV" | "MP3" | "FLAC", sampleRate, channels, bits (WAV, FLAC),
//     float (WAV), frames, duration (ms), bitrate (kbps: the average for VBR),
//     mode ("CBR", "VBR", "ABR": an MP3's, from its LAME header), tags: { id3v2: "2.3" | "2.4" | "", id3v1 } }
//   (an MP3's length leaves out the encoder's delay and padding, as its LAME header says them)
//
// Id3::write(path, tags, options): ID3v2.3 (or 2.4) frames, written to a copy
// that's renamed over the file (a failed write never spoils it):
//   tags: title TIT2, artist TPE1, albumArtist TPE2, album TALB, year TYER (2.4: TDRC),
//         genre TCON, track/trackTotal TRCK "n/total", disc/discTotal TPOS "n/total" (left
//         out with one disc), label TPUB, comment COMM (eng, no description), cover APIC
//         (a JPEG or PNG file, the front cover)
//   options: version "2.3" | "2.4", encoding "UTF-16" (2.3's) | "UTF-8" (2.4's) | "Latin-1",
//            id3v1 (false: an ID3v1 tag too, its fields cut to 30 characters),
//            replace (true: the file's other frames go)
// Id3::read(path): those back (and discNumber, trackTotal...), { cover, coverMime } the picture's bytes

#include <QByteArray>
#include <QString>
#include <QVariantMap>

namespace SoundFiles {
QVariantMap info(const QString &path);
}

namespace Id3 {
// "" or what went wrong
QString write(const QString &path, const QVariantMap &tags, const QVariantMap &options);
QVariantMap read(const QString &path);
}
