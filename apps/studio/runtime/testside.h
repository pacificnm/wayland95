#pragma once

// A made-up side of a record, for tests (Test.makeSide): a WAV of surface
// noise with tracks of tone in it, gaps, a quiet moment inside a track,
// clicks, and run-out groove, the same bytes every time for the same
// options. With the defaults it is tests/studio/make-side.py's side, byte
// for byte (the noise from the same Mersenne Twister, seeded as Python's
// random.seed(95) is).
//
//   options (ms, dBFS):
//     length 26000       rate 44100         bits 16 (or 24)
//     tracks [[2000,8000],[10000,16000],[17200,22000]]   music, [start, end]
//     dips   [[13000,13400]]                 noise only, inside a track
//     peak   -6  (amplitude 0.5)             noise -60 (uniform +-0.0017)
//     clicks [100, 9000]  (0.3, 1 ms long; the first 4 ms)
//     mono false   clip []  (track indexes at 1.2, clipped)   gain 0 (dB, music and clicks)
//     seed 95
//     hum { freq: 50 | 60, db: -50 }   rumble -30 (a 10 Hz tone)   (dBFS RMS; both channels)
//     dc 0.02 (an offset, of full scale)          (none of these by default)
//   music: left 440 Hz; right 660 Hz at 0.7 of the left, its phase the track's index; 5 ms fades

#include <QString>
#include <QVariantMap>

namespace TestSide {

// "" or what's wrong (an option out of range, the file can't be written)
QString make(const QString &path, const QVariantMap &options);

} // namespace TestSide
