#pragma once

// App.audio.levelReport(path, { start, end, mains }): what Check Levels needs
// from a WAV's samples (the whole of it, or start to end, ms), read twice off
// the main thread (once for everything, once more for hum in the quiet parts):
//
//   peak, truePeak (4x oversampled, dBTP), rms, clipped (samples at full scale),
//   dc (a fraction of full scale), noiseFloor (the quietest 5% of 50 ms windows):
//   each { left, right }
//   correlation         -1 to 1
//   lufs, lra           integrated loudness (ITU-R BS.1770-4, gated) and loudness range (LU)
//   hum                 { freq (50 or 60), db, harmonics: [2x, 3x, 4x] }: dB over the noise
//                       around them, measured where it's quiet (under the floor + 10 dB);
//                       quietParts: false if nowhere was, and all of it was used
//   rumble              the power under 20 Hz against the power from 20 Hz up (the music), dB;
//                       rumbleLevel: the power under 20 Hz, dBFS
//   tone                { bass (20-250 Hz), mid (250 Hz-4 kHz), treble (4-16 kHz) }: dBFS,
//                       from a long FFT (16384 points, averaged)
//   duration (ms of the stretch), sampleRate

#include <QString>
#include <QVariantMap>

namespace LevelReport {
QVariantMap measure(const QString &path, const QVariantMap &options);
}
