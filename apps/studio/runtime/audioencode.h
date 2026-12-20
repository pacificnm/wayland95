#pragma once

// Writing sound files, for App.audio.encodeMp3 and App.audio.render: a
// stretch of a WAV, processed (audioprocess.h), into
//
//   an MP3   with LAME (libmp3lame, loaded when it's first needed: no build
//            dependency), 44.1 kHz joint stereo, a Xing/LAME header so
//            players show its length; mode "CBR" | "VBR" | "ABR", bitrate
//            (kbps for CBR and ABR, the V level 0 to 9 for VBR), quality (-q, 2)
//   a WAV    16 or 24 bits (`bits`, 24)
//   a FLAC   with libFLAC (loaded the same way), level 5
//
// Each is written to PATH.part and renamed when it's done (its folder made if
// it isn't there), so a file half written never looks finished; cancelled or
// failed, the .part is deleted.
//
// The answer: { ok, error, path, bytes, duration (ms), peak, clipped, limited }
// and, for an MP3, bitrate and mode.

#include <QString>
#include <QVariantMap>

#include <atomic>
#include <functional>

namespace AudioEncode {

using Progress = std::function<void(double)>;

QVariantMap encodeMp3(const QString &wav, const QString &mp3, const QVariantMap &options,
                      const std::atomic_bool *cancel, const Progress &progress);
QVariantMap render(const QString &wav, const QString &out, const QVariantMap &options,
                   const std::atomic_bool *cancel, const Progress &progress);

// "" if LAME (libFLAC) can be loaded, else why not
QString lameProblem();
QString flacProblem();

} // namespace AudioEncode
