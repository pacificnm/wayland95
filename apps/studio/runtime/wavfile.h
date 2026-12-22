#pragma once

#include <QFile>
#include <QString>
#include <QVector>

// WAV files for the Recorder, the Waveform and App.audio.
//
// WavReader reads a PCM WAV (8, 16, 24 or 32-bit integers, or 32/64-bit
// floats; any number of channels; WAVE_FORMAT_EXTENSIBLE too) as float
// frames. WavWriter writes 24-bit PCM as it goes, patching the header's
// sizes every so often, so a file cut short by a crash is still a WAV
// with everything up to then.
class WavReader
{
public:
    bool open(const QString &path);
    QString errorString() const { return m_error; }
    int sampleRate() const { return m_rate; }
    int channels() const { return m_channels; }
    int bits() const { return m_bits; }
    bool isFloat() const { return m_float; }
    qint64 frames() const { return m_frames; }
    qint64 durationMs() const { return m_rate > 0 ? m_frames * 1000 / m_rate : 0; }
    // the next `count` frames as stereo floats (L R L R ...; a mono file's one
    // channel is both, more than two: the first two): how many were read
    int readStereo(float *out, int count);
    // all of a frame's channels, interleaved
    int read(float *out, int count);
    bool seek(qint64 frame);
    qint64 position() const { return m_pos; }

private:
    QFile m_file;
    QString m_error;
    int m_rate = 0, m_channels = 0, m_bits = 0, m_frameBytes = 0;
    bool m_float = false;
    qint64 m_dataStart = 0, m_frames = 0, m_pos = 0;
    QByteArray m_buf;
    QVector<float> m_all;
};

class WavWriter
{
public:
    ~WavWriter() { close(); }
    bool open(const QString &path, int rate, int channels, int bits = 24); // 16 or 24
    QString errorString() const { return m_error; }
    bool isOpen() const { return m_file.isOpen(); }
    // interleaved floats (-1 to 1)
    bool write(const float *samples, int frames);
    // the header's sizes made right, and what's written to the disk
    void sync();
    void close();
    qint64 frames() const { return m_frames; }

private:
    QFile m_file;
    QString m_error;
    int m_channels = 2, m_bytes = 3, m_rateForHeader = 44100;
    qint64 m_frames = 0;
    QByteArray m_buf;
};

// A sound's envelope: the loudest of each channel's samples in each 10 ms
// (`perSecond` 100), 0 to 65535, kept so it's worked out once (it's made
// again when the file's size or time changes): a WAV's in PATH.peaks beside
// it; an MP3's or a FLAC's (SoundDecode's) in the cache folder
// (~/.cache/wayland95/peaks/), so none are left among the music.
struct WavPeaks
{
    int perSecond = 100;
    int sampleRate = 0;
    qint64 frames = 0;
    QVector<quint16> left, right;
    QString error;
    qint64 durationMs() const { return sampleRate > 0 ? frames * 1000 / sampleRate : 0; }

    static QString cacheFile(const QString &path);
    // read from the cache, or worked out (and the cache written): slow for a big
    // WAV the first time, so off the main thread
    static WavPeaks load(const QString &wav);
    // (the Recorder's: what it gathered as it recorded)
    static bool save(const QString &wav, const WavPeaks &peaks);
};
