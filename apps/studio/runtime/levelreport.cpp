#include "levelreport.h"

#include "audioprocess.h"
#include "wavfile.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace LevelReport {

namespace {

using cd = std::complex<double>;

void fft(std::vector<cd> &a)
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
        const double ang = -2 * M_PI / double(len);
        const cd wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            cd w(1);
            for (size_t j = 0; j < len / 2; ++j) {
                const cd u = a[i + j], v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

constexpr int kN = 16384;

// Welch's average of power spectra (both channels' power added, halved), each
// bin's share of the mean square
struct Spectrum
{
    std::vector<double> power = std::vector<double>(kN / 2 + 1, 0.0);
    std::vector<double> window;
    double norm = 0;
    int frames = 0;
    Spectrum()
    {
        window.resize(kN);
        double s = 0;
        for (int i = 0; i < kN; ++i) {
            window[size_t(i)] = 0.5 * (1 - std::cos(2 * M_PI * i / kN));
            s += window[size_t(i)] * window[size_t(i)];
        }
        norm = 2.0 / (double(kN) * s);
    }
    // interleaved stereo, kN frames
    void add(const float *stereo)
    {
        std::vector<cd> a(kN);
        for (int c = 0; c < 2; ++c) {
            double mean = 0;
            for (int i = 0; i < kN; ++i)
                mean += stereo[size_t(i) * 2 + c];
            mean /= kN; // (the DC taken out: it isn't rumble)
            for (int i = 0; i < kN; ++i)
                a[size_t(i)] = cd((stereo[size_t(i) * 2 + c] - mean) * window[size_t(i)], 0);
            fft(a);
            for (int k = 0; k <= kN / 2; ++k)
                power[size_t(k)] += std::norm(a[size_t(k)]) * norm * 0.5;
            if (keep > 0) {
                if (c == 0)
                    kept.emplace_back(size_t(keep), 0.0f);
                for (int k = 0; k < keep; ++k)
                    kept.back()[size_t(k)] += float(std::norm(a[size_t(k)]) * norm * 0.5);
            }
        }
        ++frames;
    }
    double bin(int k) const { return frames ? power[size_t(k)] / frames : 0; }
    // (hum's: each frame's lowest bins kept, for the median of each over the frames:
    // hum is in every one, a click's ringing or a note's end only in a few)
    int keep = 0;
    std::vector<std::vector<float>> kept;
    double medianBin(int k) const
    {
        if (k >= keep || kept.empty())
            return bin(k);
        std::vector<double> v;
        v.reserve(kept.size());
        for (const auto &f : kept)
            v.push_back(f[size_t(k)]);
        std::nth_element(v.begin(), v.begin() + long(v.size() / 2), v.end());
        return v[v.size() / 2];
    }
    double band(double rate, double lo, double hi) const
    {
        const double df = rate / kN;
        double s = 0;
        for (int k = std::max(1, int(std::ceil(lo / df))); k <= kN / 2 && k * df < hi; ++k)
            s += bin(k);
        return s;
    }
};

double db(double power) { return power > 1e-14 ? 10 * std::log10(power) : -140.0; }
double dbAmp(double v) { return v > 1e-7 ? 20 * std::log10(v) : -140.0; }
double r1(double v) { return std::round(v * 10) / 10; }

double percentile(std::vector<double> v, double p)
{
    if (v.empty())
        return -140;
    const size_t k = size_t(std::clamp(p, 0.0, 1.0) * double(v.size() - 1));
    std::nth_element(v.begin(), v.begin() + long(k), v.end());
    return v[k];
}

// BS.1770's K weighting at any rate (the coefficients as libebur128 works them out)
void kFilters(double rate, Biquad *pre, Biquad *rlb)
{
    double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
    double K = std::tan(M_PI * f0 / rate);
    const double Vh = std::pow(10.0, G / 20.0), Vb = std::pow(Vh, 0.4996667741545416);
    double a0 = 1.0 + K / Q + K * K;
    pre->b0 = (Vh + Vb * K / Q + K * K) / a0;
    pre->b1 = 2.0 * (K * K - Vh) / a0;
    pre->b2 = (Vh - Vb * K / Q + K * K) / a0;
    pre->a1 = 2.0 * (K * K - 1.0) / a0;
    pre->a2 = (1.0 - K / Q + K * K) / a0;
    f0 = 38.13547087602444;
    Q = 0.5003270373238773;
    K = std::tan(M_PI * f0 / rate);
    a0 = 1.0 + K / Q + K * K;
    rlb->b0 = 1.0;
    rlb->b1 = -2.0;
    rlb->b2 = 1.0;
    rlb->a1 = 2.0 * (K * K - 1.0) / a0;
    rlb->a2 = (1.0 - K / Q + K * K) / a0;
}

// the 4x interpolator for the true peak: a windowed sinc, 12 taps a phase
struct TruePeak
{
    static constexpr int T = 12;
    double h[4][T];
    double hist[2][T] = {};
    int pos = 0;
    double peak[2] = { 0, 0 };
    TruePeak()
    {
        for (int p = 0; p < 4; ++p)
            for (int j = 0; j < T; ++j) {
                const int k = 4 * j + p; // (of 48, centred on 24)
                const double x = (k - 24) / 4.0;
                const double sinc = x == 0 ? 1.0 : std::sin(M_PI * x) / (M_PI * x);
                const double w = 0.42 - 0.5 * std::cos(2 * M_PI * (k + 0.5) / 48.0) + 0.08 * std::cos(4 * M_PI * (k + 0.5) / 48.0);
                h[p][j] = sinc * w;
            }
    }
    void push(double l, double r)
    {
        pos = (pos + 1) % T;
        hist[0][pos] = l;
        hist[1][pos] = r;
        for (int c = 0; c < 2; ++c)
            for (int p = 0; p < 4; ++p) {
                double y = 0;
                for (int j = 0; j < T; ++j)
                    y += h[p][j] * hist[c][(pos - j + T) % T];
                peak[c] = std::max(peak[c], std::abs(y));
            }
    }
};

QVariantMap lr(double l, double r) { return { { QStringLiteral("left"), l }, { QStringLiteral("right"), r } }; }

// integrated loudness and its range, from 100 ms sub-blocks' mean squares (both channels added)
void loudness(const std::vector<double> &sub, double *lufs, double *lra)
{
    *lufs = -70;
    *lra = 0;
    auto gated = [](const std::vector<double> &blocks, double relative) {
        std::vector<double> pass;
        for (double e : blocks)
            if (-0.691 + 10 * std::log10(std::max(e, 1e-20)) > -70)
                pass.push_back(e);
        if (pass.empty())
            return std::vector<double>();
        double mean = 0;
        for (double e : pass)
            mean += e;
        mean /= double(pass.size());
        const double gate = -0.691 + 10 * std::log10(mean) + relative;
        std::vector<double> out;
        for (double e : pass)
            if (-0.691 + 10 * std::log10(e) > gate)
                out.push_back(e);
        return out;
    };
    // 400 ms blocks, 75% overlapping
    std::vector<double> blocks;
    for (size_t i = 3; i < sub.size(); ++i)
        blocks.push_back((sub[i - 3] + sub[i - 2] + sub[i - 1] + sub[i]) / 4);
    const std::vector<double> in = gated(blocks, -10);
    if (!in.empty()) {
        double mean = 0;
        for (double e : in)
            mean += e;
        *lufs = -0.691 + 10 * std::log10(mean / double(in.size()));
    }
    // 3 s windows, a second apart: the 10th to the 95th percentile, gated at -20 LU
    std::vector<double> shortTerm;
    for (size_t i = 29; i < sub.size(); i += 10) {
        double s = 0;
        for (size_t k = i - 29; k <= i; ++k)
            s += sub[k];
        shortTerm.push_back(s / 30);
    }
    std::vector<double> st = gated(shortTerm, -20);
    if (st.size() >= 2) {
        std::vector<double> l;
        for (double e : st)
            l.push_back(-0.691 + 10 * std::log10(e));
        *lra = percentile(l, 0.95) - percentile(l, 0.10);
    }
}

} // namespace

QVariantMap measure(const QString &path, const QVariantMap &options)
{
    QVariantMap r { { QStringLiteral("ok"), false }, { QStringLiteral("error"), QString() } };
    WavReader in;
    if (!in.open(path)) {
        r.insert(QStringLiteral("error"), in.errorString());
        return r;
    }
    const int rate = in.sampleRate();
    const qint64 all = in.frames();
    const qint64 first = std::min(all, qint64(options.value(QStringLiteral("start"), 0).toDouble() * rate / 1000));
    const double endMs = options.value(QStringLiteral("end"), -1).toDouble();
    const qint64 last = endMs < 0 ? all : std::min(all, qint64(endMs * rate / 1000));
    const int mains = options.value(QStringLiteral("mains"), 0).toInt();
    if (mains != 0 && mains != 50 && mains != 60) {
        r.insert(QStringLiteral("error"), QStringLiteral("mains is 50, 60 or 0 (whichever hum is stronger)"));
        return r;
    }
    if (last - first < std::max(16, rate / 1000)) {
        r.insert(QStringLiteral("error"), QStringLiteral("the stretch is too short to measure (a millisecond at least)"));
        return r;
    }
    in.seek(first);

    // --- once through ---
    double peak[2] = { 0, 0 }, sum[2] = { 0, 0 }, sq[2] = { 0, 0 }, cross = 0;
    qint64 clipped[2] = { 0, 0 };
    const double full = in.isFloat() ? 1.0 : 1.0 - 1.0 / double(1LL << (std::max(8, in.bits()) - 1)) - 1e-9;
    TruePeak tp;
    Biquad pre, rlb;
    kFilters(rate, &pre, &rlb);
    const int subLen = rate / 10, winLen = rate / 20;
    std::vector<double> sub;              // K-weighted mean square each 100 ms
    std::vector<double> winL, winR, winB; // each 50 ms's RMS, dBFS (left, right, both)
    double subAcc = 0, wl = 0, wr = 0;
    int subN = 0, winN = 0;
    Spectrum spec;
    std::vector<float> ring;              // (the spectrum's frames: kN, half overlapping)
    ring.reserve(size_t(kN) * 2);
    const int block = 4096;
    std::vector<float> buf(size_t(block) * 2);
    qint64 pos = first;
    while (pos < last) {
        const int got = in.readStereo(buf.data(), int(std::min<qint64>(block, last - pos)));
        if (got <= 0)
            break;
        for (int i = 0; i < got; ++i) {
            const double l = buf[size_t(i) * 2], rr = buf[size_t(i) * 2 + 1];
            const double v[2] = { l, rr };
            for (int c = 0; c < 2; ++c) {
                peak[c] = std::max(peak[c], std::abs(v[c]));
                sum[c] += v[c];
                sq[c] += v[c] * v[c];
                if (std::abs(v[c]) >= full)
                    ++clipped[c];
                const double k = rlb.run(c, pre.run(c, v[c]));
                subAcc += k * k;
            }
            cross += l * rr;
            tp.push(l, rr);
            wl += l * l;
            wr += rr * rr;
            if (++winN == winLen) {
                winL.push_back(db(wl / winN));
                winR.push_back(db(wr / winN));
                winB.push_back(db((wl + wr) / (2.0 * winN)));
                wl = wr = 0;
                winN = 0;
            }
            if (++subN == subLen) {
                sub.push_back(subAcc / subN);
                subAcc = 0;
                subN = 0;
            }
        }
        ring.insert(ring.end(), buf.begin(), buf.begin() + got * 2);
        while (ring.size() >= size_t(kN) * 2) {
            spec.add(ring.data());
            ring.erase(ring.begin(), ring.begin() + kN); // (half of kN frames: kN floats)
        }
        pos += got;
    }
    const qint64 n = pos - first;
    if (n <= 0) {
        r.insert(QStringLiteral("error"), QStringLiteral("%1 can't be read").arg(path));
        return r;
    }
    if (spec.frames == 0 && !ring.empty()) {
        // (shorter than one frame: padded with silence)
        ring.resize(size_t(kN) * 2, 0.0f);
        spec.add(ring.data());
    }

    // --- hum: where it's quiet ---
    const double floorB = percentile(winB, 0.05);
    const double quietUnder = floorB + 10;
    Spectrum hum;
    hum.keep = std::min(kN / 2, int(1200.0 / (double(rate) / kN)) + 8);
    bool quietParts = true;
    auto gather = [&](bool quietOnly) {
        const int hop = kN / 2;
        std::vector<float> frame(size_t(kN) * 2);
        const qint64 count = n >= kN ? (n - kN) / hop + 1 : 0;
        // (at most 400 frames, spread over the stretch)
        const qint64 step = quietOnly ? 1 : std::max<qint64>(1, count / 400);
        for (qint64 f = 0; f < count && hum.frames < 400; f += step) {
            const qint64 s = f * hop;
            if (quietOnly) {
                const size_t w0 = size_t(s / winLen), w1 = std::min(winB.size(), size_t((s + kN) / winLen) + 1);
                bool quiet = w0 < w1;
                for (size_t w = w0; w < w1 && quiet; ++w)
                    quiet = winB[w] < quietUnder;
                if (!quiet)
                    continue;
            }
            in.seek(first + s);
            if (in.readStereo(frame.data(), kN) != kN)
                continue;
            hum.add(frame.data());
        }
    };
    gather(true);
    if (hum.frames < 2) {
        quietParts = false;
        hum = Spectrum();
        hum.keep = std::min(kN / 2, int(1200.0 / (double(rate) / kN)) + 8);
        gather(false);
        if (hum.frames == 0)
            hum = spec;
    }
    const double df = double(rate) / kN;
    // the noise around: each bin from 20 Hz to 1 kHz, away from 50 and 60 Hz and theirs
    std::vector<double> around;
    for (int k = int(20 / df); k * df < 1000 && k <= kN / 2; ++k) {
        bool near = false;
        for (double base : { 50.0, 60.0 })
            for (int h = 1; h * base < 1100 && !near; ++h)
                near = std::abs(k - h * base / df) < 4;
        if (!near)
            around.push_back(hum.medianBin(k));
    }
    const double noiseBin = std::max(1e-20, percentile(around, 0.5));
    auto level = [&](double f) {
        const int c = int(std::lround(f / df));
        if (c + 2 > kN / 2)
            return 0.0;
        double s = 0;
        for (int k = c - 2; k <= c + 2; ++k)
            s += hum.medianBin(k);
        return r1(db(s / (5 * noiseBin)));
    };
    int humFreq = mains;
    if (!humFreq)
        humFreq = level(60) >= level(50) ? 60 : 50;
    const QVariantList harmonics { level(2 * humFreq), level(3 * humFreq), level(4 * humFreq) };

    // --- the rest ---
    std::vector<double> lowest = { percentile(winL, 0.05), percentile(winR, 0.05) };
    const double below20 = spec.band(rate, df * 0.5, 20), above20 = spec.band(rate, 20, std::min(20000.0, rate / 2.0));
    double lufs, lra;
    loudness(sub, &lufs, &lra);
    const double corr = (sq[0] > 0 && sq[1] > 0) ? cross / std::sqrt(sq[0] * sq[1]) : 0;

    r.insert(QStringLiteral("ok"), true);
    r.insert(QStringLiteral("duration"), n * 1000 / rate);
    r.insert(QStringLiteral("sampleRate"), rate);
    r.insert(QStringLiteral("peak"), lr(r1(dbAmp(peak[0])), r1(dbAmp(peak[1]))));
    r.insert(QStringLiteral("truePeak"), lr(r1(dbAmp(std::max(tp.peak[0], peak[0]))), r1(dbAmp(std::max(tp.peak[1], peak[1])))));
    r.insert(QStringLiteral("rms"), lr(r1(db(sq[0] / n)), r1(db(sq[1] / n))));
    r.insert(QStringLiteral("clipped"), lr(double(clipped[0]), double(clipped[1])));
    r.insert(QStringLiteral("dc"), lr(std::round(sum[0] / n * 1e5) / 1e5, std::round(sum[1] / n * 1e5) / 1e5));
    r.insert(QStringLiteral("correlation"), std::round(corr * 100) / 100);
    r.insert(QStringLiteral("lufs"), r1(lufs));
    r.insert(QStringLiteral("lra"), r1(lra));
    r.insert(QStringLiteral("hum"), QVariantMap { { QStringLiteral("freq"), humFreq }, { QStringLiteral("db"), level(humFreq) },
                                                  { QStringLiteral("harmonics"), harmonics },
                                                  { QStringLiteral("quietParts"), quietParts } });
    r.insert(QStringLiteral("rumble"), r1(db(below20) - db(above20)));
    r.insert(QStringLiteral("rumbleLevel"), r1(db(below20)));
    r.insert(QStringLiteral("tone"), QVariantMap { { QStringLiteral("bass"), r1(db(spec.band(rate, 20, 250))) },
                                                   { QStringLiteral("mid"), r1(db(spec.band(rate, 250, 4000))) },
                                                   { QStringLiteral("treble"), r1(db(spec.band(rate, 4000, 16000))) } });
    r.insert(QStringLiteral("noiseFloor"), lr(r1(lowest[0]), r1(lowest[1])));
    return r;
}

} // namespace LevelReport
