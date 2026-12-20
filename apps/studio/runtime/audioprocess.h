#pragma once

// A stretch of a WAV, processed as it's read, for App.audio.encodeMp3 and
// App.audio.render (floating point all the way; no files in between):
//
//   start, end    ms (the whole file)       the stretch
//   fadeIn, fadeOut  15, 15 ms (0: none)    half a cosine at the cut points, so a cut never clicks
//   gain          0 dB                      both channels
//   balance       0 dB                      +: the right up by half, the left down by half
//   highpass      0 Hz (off)                the rumble filter: Butterworth, 4th order (24 dB/octave)
//   notch         0 Hz (off)                the hum filter: 50 or 60, with notches at 2x and 3x, Q 30
//   limit         true                      a look-ahead brick-wall limiter at -0.3 dBFS; false: hard clip
//   dither        true                      TPDF dither when 24 bits (or more) become 16
//
// In this order: the filters (after half a second of the file before the
// stretch, so they've settled), gain and balance, the fades, the limiter.
//
// The result: { peak (dBFS, the processed stretch's), clipped (samples
// clipped at full scale: only with limit false), limited (samples the
// limiter turned down) }.

#include <QString>
#include <QVariantMap>

#include <deque>
#include <memory>
#include <vector>

#include "wavfile.h"

struct ProcessOptions
{
    qint64 startMs = 0, endMs = -1;
    double fadeInMs = 15, fadeOutMs = 15;
    double gainDb = 0, balanceDb = 0;
    double highpassHz = 0, notchHz = 0;
    bool limit = true, dither = true;

    // "" or what's wrong with them
    static QString read(const QVariantMap &options, ProcessOptions *out);
};

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double x1[2] = { 0, 0 }, x2[2] = { 0, 0 }, y1[2] = { 0, 0 }, y2[2] = { 0, 0 };
    static Biquad highpass(double rate, double freq, double q);
    static Biquad notch(double rate, double freq, double q);
    double run(int ch, double x)
    {
        const double y = b0 * x + b1 * x1[ch] + b2 * x2[ch] - a1 * y1[ch] - a2 * y2[ch];
        x2[ch] = x1[ch];
        x1[ch] = x;
        y2[ch] = y1[ch];
        y1[ch] = y;
        return y;
    }
};

class ProcessedStretch
{
public:
    bool open(const QString &path, const ProcessOptions &options);
    QString errorString() const { return m_error; }
    int sampleRate() const { return m_in.sampleRate(); }
    int sourceBits() const { return m_in.bits(); }
    bool sourceFloat() const { return m_in.isFloat(); }
    qint64 frames() const { return m_total; }   // the stretch's, all told
    qint64 done() const { return m_out; }       // how many read so far
    double fraction() const { return m_total > 0 ? double(m_out) / m_total : 1.0; }
    // the next frames, processed, stereo (L R L R ...): how many (0: the end)
    int read(float *out, int count);
    // { peak, clipped, limited } so far
    QVariantMap result() const;
    double peak() const { return m_peak; }

private:
    void processInput(float *frames, int count, qint64 firstIndex);
    float limiterPush(float l, float r, float *outR);

    WavReader m_in;
    ProcessOptions m_o;
    QString m_error;
    qint64 m_first = 0, m_total = 0, m_out = 0, m_fed = 0;
    double m_gainL = 1, m_gainR = 1;
    std::vector<Biquad> m_filters;
    double m_peak = 0;
    qint64 m_clipped = 0, m_limited = 0;

    // the limiter: L frames of look-ahead
    int m_look = 0;
    double m_ceiling = 1;
    std::deque<float> m_delayL, m_delayR;
    std::deque<std::pair<qint64, double>> m_minQ; // (index, need) for the sliding minimum
    std::deque<double> m_box;                     // the minima, released, for the average
    double m_boxSum = 0, m_released = 1;
    qint64 m_limIn = 0;
};

// interleaved floats (-1 to 1) into a WAV's or FLAC's integers: 16 bits with
// TPDF dither if asked (a random of its own, the same each time), else 24
class Quantizer
{
public:
    Quantizer(int bits, bool dither) : m_bits(bits), m_dither(dither && bits == 16) { }
    qint32 operator()(float v);

private:
    int m_bits;
    bool m_dither;
    quint32 m_seed = 0x12345678u;
    double rnd();
};
