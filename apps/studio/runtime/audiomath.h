#pragma once

#include <QList>
#include <algorithm>
#include <QVector>
#include <cmath>
#include <complex>
#include <vector>

// Sound arithmetic the MediaPlayer's analyzer and the Recorder share.
namespace AudioMath {

// in place, a.size() a power of two
inline void fft(std::vector<std::complex<float>> &a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const float ang = -2.0f * float(M_PI) / float(len);
        const std::complex<float> wlen(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<float> w(1);
            for (size_t k = 0; k < len / 2; ++k) {
                const std::complex<float> u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
}

inline double toDb(double linear) { return linear > 0 ? 20 * std::log10(linear) : -120; }

// A spectrum as a Visualizer draws it: `bands` bars, low notes to high
// (40 Hz to 16 kHz, evenly by pitch), 0 to 1 (-60 dB to 0), falling slowly
// like a meter's, with peaks that hold a moment and then fall.
struct Spectrum
{
    int bands = 20;
    QList<qreal> levels = QList<qreal>(20, 0.0), peaks = QList<qreal>(20, 0.0);
    QVector<qint64> held = QVector<qint64>(20, 0);

    void setBands(int n)
    {
        bands = n;
        levels = QList<qreal>(n, 0.0);
        peaks = QList<qreal>(n, 0.0);
        held = QVector<qint64>(n, 0);
    }
    // a window of mono samples (count a power of two) at `rate`
    void update(const float *samples, int count, int rate, qint64 clockMs)
    {
        std::vector<std::complex<float>> a(count);
        for (int i = 0; i < count; ++i)
            a[i] = samples[i] * (0.5f - 0.5f * std::cos(2.0f * float(M_PI) * i / (count - 1)));
        fft(a);
        const double lo = 40, hi = 16000, binHz = double(rate) / count;
        for (int b = 0; b < bands; ++b) {
            const double f0 = lo * std::pow(hi / lo, double(b) / bands);
            const double f1 = lo * std::pow(hi / lo, double(b + 1) / bands);
            const int k0 = std::max(1, int(f0 / binHz)), k1 = std::max(k0 + 1, int(f1 / binHz));
            double power = 0;
            for (int k = k0; k < k1 && k < count / 2; ++k)
                power = std::max(power, double(std::norm(a[k])));
            const double mag = std::sqrt(power) / (count / 4.0);
            const qreal v = std::clamp<qreal>((toDb(mag) + 60) / 60, 0, 1);
            levels[b] = v > levels[b] ? v : std::max<qreal>(v, levels[b] - 0.05);
            if (levels[b] >= peaks[b]) {
                peaks[b] = levels[b];
                held[b] = clockMs;
            } else if (clockMs - held[b] > 400) {
                peaks[b] = std::max<qreal>(levels[b], peaks[b] - 0.02);
            }
        }
    }
    void fall()
    {
        for (int b = 0; b < bands; ++b) {
            levels[b] = std::max<qreal>(0, levels[b] - 0.05);
            peaks[b] = std::max<qreal>(levels[b], peaks[b] - 0.02);
        }
    }
};

} // namespace AudioMath
