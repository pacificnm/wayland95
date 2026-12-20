#include "audioprocess.h"

#include <algorithm>
#include <cmath>

namespace {

double dbToGain(double db) { return std::pow(10.0, db / 20.0); }

} // namespace

QString ProcessOptions::read(const QVariantMap &o, ProcessOptions *out)
{
    ProcessOptions p;
    auto num = [&](const char *key, double fallback, bool *ok) {
        const QVariant v = o.value(QLatin1String(key));
        if (!v.isValid() || v.isNull()) {
            *ok = true;
            return fallback;
        }
        return v.toDouble(ok);
    };
    bool ok = true;
    const double start = num("start", 0, &ok);
    if (!ok || start < 0)
        return QStringLiteral("start is in ms, 0 or more");
    const double end = num("end", -1, &ok);
    if (!ok)
        return QStringLiteral("end is in ms");
    if (end >= 0 && end <= start)
        return QStringLiteral("end (%1 ms) comes after start (%2 ms)").arg(end).arg(start);
    p.startMs = qint64(start);
    p.endMs = end < 0 ? -1 : qint64(end);
    p.fadeInMs = num("fadeIn", 15, &ok);
    if (!ok || p.fadeInMs < 0 || p.fadeInMs > 60000)
        return QStringLiteral("fadeIn is in ms, 0 (none) to 60000");
    p.fadeOutMs = num("fadeOut", 15, &ok);
    if (!ok || p.fadeOutMs < 0 || p.fadeOutMs > 60000)
        return QStringLiteral("fadeOut is in ms, 0 (none) to 60000");
    p.gainDb = num("gain", 0, &ok);
    if (!ok || std::abs(p.gainDb) > 60)
        return QStringLiteral("gain is in dB, -60 to 60");
    p.balanceDb = num("balance", 0, &ok);
    if (!ok || std::abs(p.balanceDb) > 24)
        return QStringLiteral("balance is in dB, -24 to 24");
    p.highpassHz = num("highpass", 0, &ok);
    if (!ok || p.highpassHz < 0 || p.highpassHz > 500)
        return QStringLiteral("highpass is in Hz, 0 (off) to 500: 20 is the rumble filter");
    p.notchHz = num("notch", 0, &ok);
    if (!ok || p.notchHz < 0 || p.notchHz > 1000)
        return QStringLiteral("notch is in Hz, 0 (off), 50 or 60: the hum filter");
    p.limit = o.value(QStringLiteral("limit"), true).toBool();
    p.dither = o.value(QStringLiteral("dither"), true).toBool();
    *out = p;
    return QString();
}

// --- filters (RBJ's cookbook) -------------------------------------------------------

Biquad Biquad::highpass(double rate, double freq, double q)
{
    Biquad f;
    const double w = 2 * M_PI * freq / rate, c = std::cos(w), alpha = std::sin(w) / (2 * q);
    const double a0 = 1 + alpha;
    f.b0 = (1 + c) / 2 / a0;
    f.b1 = -(1 + c) / a0;
    f.b2 = (1 + c) / 2 / a0;
    f.a1 = -2 * c / a0;
    f.a2 = (1 - alpha) / a0;
    return f;
}

Biquad Biquad::notch(double rate, double freq, double q)
{
    Biquad f;
    const double w = 2 * M_PI * freq / rate, c = std::cos(w), alpha = std::sin(w) / (2 * q);
    const double a0 = 1 + alpha;
    f.b0 = 1 / a0;
    f.b1 = -2 * c / a0;
    f.b2 = 1 / a0;
    f.a1 = -2 * c / a0;
    f.a2 = (1 - alpha) / a0;
    return f;
}

// --- the stretch ---------------------------------------------------------------------

bool ProcessedStretch::open(const QString &path, const ProcessOptions &options)
{
    m_o = options;
    if (!m_in.open(path)) {
        m_error = m_in.errorString();
        return false;
    }
    const int rate = m_in.sampleRate();
    if (rate <= 0 || m_in.channels() < 1) {
        m_error = QStringLiteral("%1 has no sound in it").arg(path);
        return false;
    }
    const qint64 all = m_in.frames();
    m_first = std::min(all, m_o.startMs * rate / 1000);
    const qint64 last = m_o.endMs < 0 ? all : std::min(all, m_o.endMs * rate / 1000);
    m_total = std::max<qint64>(0, last - m_first);
    if (m_total <= 0) {
        m_error = QStringLiteral("the stretch is empty: the file is %1 ms long").arg(m_in.durationMs());
        return false;
    }

    // the filters
    if (m_o.highpassHz > 0 && m_o.highpassHz < rate / 2.0) {
        // (4th-order Butterworth: two second-order sections)
        m_filters.push_back(Biquad::highpass(rate, m_o.highpassHz, 0.54119610));
        m_filters.push_back(Biquad::highpass(rate, m_o.highpassHz, 1.30656296));
    }
    if (m_o.notchHz > 0)
        for (int h = 1; h <= 3; ++h)
            if (m_o.notchHz * h < rate / 2.0)
                m_filters.push_back(Biquad::notch(rate, m_o.notchHz * h, 30));
    const double g = dbToGain(m_o.gainDb);
    m_gainL = g * dbToGain(-m_o.balanceDb / 2);
    m_gainR = g * dbToGain(m_o.balanceDb / 2);

    m_look = m_o.limit ? std::max(1, rate * 5 / 1000) : 0;
    m_ceiling = dbToGain(-0.3);

    // half a second before the stretch through the filters, so they've settled
    qint64 from = m_first;
    if (!m_filters.empty())
        from = std::max<qint64>(0, m_first - rate / 2);
    if (!m_in.seek(from)) {
        m_error = QStringLiteral("%1 can't be read").arg(path);
        return false;
    }
    std::vector<float> buf(4096 * 2);
    // too near the file's start for half a second of it: the start reflected (an odd
    // reflection, 2 x(0) - x(t), so the sound and its slope carry on) to settle them on
    const qint64 lacking = m_filters.empty() ? 0 : std::min<qint64>(rate / 2 - (m_first - from), all - from - 1);
    if (lacking > 0) {
        std::vector<float> head(size_t(lacking + 1) * 2);
        const int got = m_in.readStereo(head.data(), int(lacking + 1));
        for (qint64 k = got - 1; k >= 1; --k)
            for (int c = 0; c < 2; ++c) {
                double v = 2.0 * head[size_t(c)] - head[size_t(k) * 2 + c];
                for (Biquad &f : m_filters)
                    v = f.run(c, v);
            }
        m_in.seek(from);
    }
    while (from < m_first) {
        const int want = int(std::min<qint64>(4096, m_first - from));
        const int got = m_in.readStereo(buf.data(), want);
        if (got <= 0)
            break;
        for (int i = 0; i < got; ++i)
            for (int c = 0; c < 2; ++c) {
                double v = buf[size_t(i) * 2 + c];
                for (Biquad &f : m_filters)
                    v = f.run(c, v);
            }
        from += got;
    }
    return true;
}

void ProcessedStretch::processInput(float *frames, int count, qint64 firstIndex)
{
    const int rate = m_in.sampleRate();
    const qint64 fin = qint64(std::llround(m_o.fadeInMs * rate / 1000.0));
    const qint64 fout = qint64(std::llround(m_o.fadeOutMs * rate / 1000.0));
    for (int i = 0; i < count; ++i) {
        const qint64 k = firstIndex + i;
        double fade = 1.0;
        if (fin > 0 && k < fin)
            fade *= 0.5 * (1 - std::cos(M_PI * double(k) / fin));
        const qint64 back = m_total - 1 - k;
        if (fout > 0 && back < fout)
            fade *= 0.5 * (1 - std::cos(M_PI * double(back) / fout));
        for (int c = 0; c < 2; ++c) {
            double v = frames[size_t(i) * 2 + c];
            for (Biquad &f : m_filters)
                v = f.run(c, v);
            v *= (c == 0 ? m_gainL : m_gainR) * fade;
            frames[size_t(i) * 2 + c] = float(v);
        }
    }
}

int ProcessedStretch::read(float *out, int count)
{
    int produced = 0;
    std::vector<float> buf;
    const double release = 1.0 - std::exp(-1.0 / (m_in.sampleRate() * 0.05));
    while (produced < count && m_out < m_total) {
        const int want = std::min(count - produced, 4096);
        buf.assign(size_t(want) * 2, 0.0f);
        int got = 0;
        if (m_fed < m_total) {
            got = m_in.readStereo(buf.data(), int(std::min<qint64>(want, m_total - m_fed)));
            if (got <= 0) {
                // (the file was shorter than it said: silence to the end)
                got = int(std::min<qint64>(want, m_total - m_fed));
                std::fill(buf.begin(), buf.end(), 0.0f);
            }
            processInput(buf.data(), got, m_fed);
            m_fed += got;
        } else {
            got = want; // (the limiter's look-ahead let out: silence after the stretch)
        }
        for (int i = 0; i < got && produced < count && m_out < m_total; ++i) {
            double l = buf[size_t(i) * 2], r = buf[size_t(i) * 2 + 1];
            if (m_look > 0) {
                // the sliding minimum of what each frame needs over the look-ahead
                const double big = std::max(std::abs(l), std::abs(r));
                const double need = big > m_ceiling ? m_ceiling / big : 1.0;
                const qint64 n = m_limIn++;
                while (!m_minQ.empty() && m_minQ.back().second >= need)
                    m_minQ.pop_back();
                m_minQ.emplace_back(n, need);
                while (m_minQ.front().first < n - m_look)
                    m_minQ.pop_front();
                const double m = m_minQ.front().second;
                m_released = std::min(m, m_released + (1.0 - m_released) * release);
                m_box.push_back(m_released);
                m_boxSum += m_released;
                if (int(m_box.size()) > m_look + 1) {
                    m_boxSum -= m_box.front();
                    m_box.pop_front();
                }
                m_delayL.push_back(float(l));
                m_delayR.push_back(float(r));
                if (int(m_delayL.size()) <= m_look)
                    continue;
                const double gain = (m_boxSum + double(m_look + 1 - int(m_box.size()))) / (m_look + 1);
                l = m_delayL.front() * gain;
                r = m_delayR.front() * gain;
                m_delayL.pop_front();
                m_delayR.pop_front();
                for (double *v : { &l, &r }) {
                    bool touched = gain < 0.99999;
                    if (std::abs(*v) > m_ceiling) {
                        *v = *v > 0 ? m_ceiling : -m_ceiling;
                        touched = true;
                    }
                    if (touched)
                        ++m_limited;
                }
            } else {
                for (double *v : { &l, &r })
                    if (std::abs(*v) > 1.0) {
                        *v = *v > 0 ? 1.0 : -1.0;
                        ++m_clipped;
                    }
            }
            m_peak = std::max({ m_peak, std::abs(l), std::abs(r) });
            out[size_t(produced) * 2] = float(l);
            out[size_t(produced) * 2 + 1] = float(r);
            ++produced;
            ++m_out;
        }
    }
    return produced;
}

QVariantMap ProcessedStretch::result() const
{
    const double db = m_peak > 0 ? 20 * std::log10(m_peak) : -120.0;
    return { { QStringLiteral("peak"), std::round(db * 10) / 10 },
             { QStringLiteral("clipped"), m_clipped },
             { QStringLiteral("limited"), m_limited } };
}

// --- integers ------------------------------------------------------------------------

double Quantizer::rnd()
{
    // xorshift32: the same noise each time
    m_seed ^= m_seed << 13;
    m_seed ^= m_seed >> 17;
    m_seed ^= m_seed << 5;
    return m_seed / 4294967296.0;
}

qint32 Quantizer::operator()(float v)
{
    const double full = m_bits == 16 ? 32767.0 : 8388607.0;
    double s = double(v) * full;
    if (m_dither)
        s += rnd() - rnd(); // TPDF, one LSB each way
    s = std::nearbyint(s);
    return qint32(std::clamp(s, -full - 1, full));
}
