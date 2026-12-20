#pragma once

#include <QFile>
#include <QList>
#include <QString>
#include <QVector>

// WAV files for the Recorder, the Waveform and App.audio.
//
// WavReader reads PCM (8, 16, 24 or 32 bits) and 32-bit float WAVs, any
// number of channels, as stereo float frames (-1 to 1): a mono file in
// both, the first two of more.
//
// WavWriter writes a 24-bit stereo PCM WAV as it goes: its header's sizes
// are brought up to date every so often (update()) and when it's closed, so
// a program that stops halfway leaves a file that plays to where it got.
//
// PeakTrack: a sound's outline for drawing, how loud it gets in each 10 ms
// (0 to 255, the biggest sample of either channel), kept beside a WAV as
// NAME.wav.peaks so it's worked out once.
class WavReader
{
public:
    bool open(const QString &path, QString *error = nullptr);
    void close() { m_file.close(); }
    int sampleRate() const { return m_rate; }
    int channels() const { return m_channels; }
    int bits() const { return m_bits; }
    bool isFloat() const { return m_float; }
    qint64 frames() const { return m_frames; }
    qint64 durationMs() const { return m_rate ? m_frames * 1000 / m_rate : 0; }
    qint64 position() const { return m_pos; }
    bool seek(qint64 frame);
    // up to `count` frames into `out` (2 floats each): how many were read
    qint64 read(float *out, qint64 count);

private:
    QFile m_file;
    int m_rate = 0, m_channels = 0, m_bits = 0, m_frameBytes = 0;
    bool m_float = false;
    qint64 m_dataStart = 0, m_frames = 0, m_pos = 0;
    QByteArray m_buffer;
};

class WavWriter
{
public:
    ~WavWriter() { close(); }
    bool open(const QString &path, int sampleRate, QString *error = nullptr);
    bool isOpen() const { return m_file.isOpen(); }
    QString path() const { return m_file.fileName(); }
    // stereo float frames, written as 24-bit
    void write(const float *frames, qint64 count);
    // the header's sizes, as far as it's got (the file flushed)
    void update();
    void close();
    qint64 frames() const { return m_frames; }

private:
    QFile m_file;
    qint64 m_frames = 0;
    int m_rate = 44100;
    QByteArray m_buffer;
};

class PeakTrack
{
public:
    static constexpr int PerSecond = 100;
    void clear() { m_values.clear(); m_acc = 0; m_count = 0; }
    // stereo frames at `rate`, in order
    void add(const float *frames, qint64 count, int rate);
    qint64 durationMs() const { return qint64(m_values.size()) * 1000 / PerSecond; }
    // `n` columns from startMs to endMs, each the loudest (0 to 1) in it
    QList<qreal> columns(qint64 startMs, qint64 endMs, int n) const;
    bool save(const QString &path) const;
    bool load(const QString &path);
    const QVector<quint8> &values() const { return m_values; }
    void setValues(const QVector<quint8> &v) { m_values = v; }

    // a WAV's: from NAME.wav.peaks if it's newer than the WAV, else read
    // (and kept there); false if the WAV can't be read
    static bool forWav(const QString &wav, PeakTrack *out, QString *error = nullptr);
    static QString cacheFile(const QString &wav) { return wav + QStringLiteral(".peaks"); }

private:
    QVector<quint8> m_values;
    float m_acc = 0;
    qint64 m_count = 0;
};
