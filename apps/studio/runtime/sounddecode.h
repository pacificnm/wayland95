#pragma once

#include <functional>

#include <QString>

// A sound file decoded from start to end as stereo floats, for a
// Waveform's envelope: a WAV (WavReader), an MP3 (libmpg123, loaded when
// it's first needed; its encoder's delay and padding left out, as its LAME
// header says them, so its times are the player's) or a FLAC (libFLAC,
// the same way). A mono file's one channel is both; more than two: the
// first two.
//
//   SoundDecode::decode(path, [](int rate) { ... }, [](const float *lr, int frames) { ... return true; }, &error)
//
// `format` is called once, before any sound; `frames` with L R L R ...
// (return false to stop). False, and `error` says why, if the file can't
// be read; a file cut short gives what's there.
namespace SoundDecode {
bool decode(const QString &path, const std::function<void(int rate)> &format,
            const std::function<bool(const float *lr, int frames)> &frames, QString *error);
// "WAV", "MP3", "FLAC" or "" (by what's in the file, not its name)
QString kind(const QString &path);
}
