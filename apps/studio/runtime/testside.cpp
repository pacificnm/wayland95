#include "testside.h"

#include <QFile>
#include <QSaveFile>
#include <QVariantList>

#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace TestSide {

namespace {

// Python's random: MT19937, seeded from an int as random.seed(n) does
// (init_by_array of its 32-bit words), random() of 53 bits
class PyRandom
{
public:
    explicit PyRandom(uint32_t seed)
    {
        initGenrand(19650218u);
        const uint32_t key[1] = { seed };
        const int keyLength = 1;
        int i = 1, j = 0;
        for (int k = N > keyLength ? N : keyLength; k; --k) {
            mt[i] = (mt[i] ^ ((mt[i - 1] ^ (mt[i - 1] >> 30)) * 1664525u)) + key[j] + uint32_t(j);
            ++i;
            ++j;
            if (i >= N) {
                mt[0] = mt[N - 1];
                i = 1;
            }
            if (j >= keyLength)
                j = 0;
        }
        for (int k = N - 1; k; --k) {
            mt[i] = (mt[i] ^ ((mt[i - 1] ^ (mt[i - 1] >> 30)) * 1566083941u)) - uint32_t(i);
            ++i;
            if (i >= N) {
                mt[0] = mt[N - 1];
                i = 1;
            }
        }
        mt[0] = 0x80000000u;
    }
    double random()
    {
        const uint32_t a = next() >> 5, b = next() >> 6;
        return (a * 67108864.0 + b) * (1.0 / 9007199254740992.0);
    }
    double uniform(double a, double b) { return a + (b - a) * random(); }

private:
    static constexpr int N = 624, M = 397;
    uint32_t mt[N];
    int mti = N + 1;
    void initGenrand(uint32_t s)
    {
        mt[0] = s;
        for (mti = 1; mti < N; ++mti)
            mt[mti] = 1812433253u * (mt[mti - 1] ^ (mt[mti - 1] >> 30)) + uint32_t(mti);
    }
    uint32_t next()
    {
        static const uint32_t mag01[2] = { 0u, 0x9908b0dfu };
        uint32_t y;
        if (mti >= N) {
            int kk = 0;
            for (; kk < N - M; ++kk) {
                y = (mt[kk] & 0x80000000u) | (mt[kk + 1] & 0x7fffffffu);
                mt[kk] = mt[kk + M] ^ (y >> 1) ^ mag01[y & 1u];
            }
            for (; kk < N - 1; ++kk) {
                y = (mt[kk] & 0x80000000u) | (mt[kk + 1] & 0x7fffffffu);
                mt[kk] = mt[kk + (M - N)] ^ (y >> 1) ^ mag01[y & 1u];
            }
            y = (mt[N - 1] & 0x80000000u) | (mt[0] & 0x7fffffffu);
            mt[N - 1] = mt[M - 1] ^ (y >> 1) ^ mag01[y & 1u];
            mti = 0;
        }
        y = mt[mti++];
        y ^= (y >> 11);
        y ^= (y << 7) & 0x9d2c5680u;
        y ^= (y << 15) & 0xefc60000u;
        y ^= (y >> 18);
        return y;
    }
};

bool spans(const QVariant &v, std::vector<std::pair<double, double>> *out)
{
    out->clear();
    for (const QVariant &s : v.toList()) {
        const QVariantList p = s.toList();
        if (p.size() != 2)
            return false;
        bool ok1 = false, ok2 = false;
        const double a = p.at(0).toDouble(&ok1), b = p.at(1).toDouble(&ok2);
        if (!ok1 || !ok2 || b < a)
            return false;
        out->push_back({ a / 1000.0, b / 1000.0 }); // (seconds, as make-side.py has them)
    }
    return true;
}

void put32(QByteArray &b, uint32_t v)
{
    for (int i = 0; i < 4; ++i)
        b.append(char((v >> (8 * i)) & 0xff));
}
void put16(QByteArray &b, uint16_t v)
{
    b.append(char(v & 0xff));
    b.append(char(v >> 8));
}

} // namespace

QString make(const QString &path, const QVariantMap &o)
{
    const double lengthMs = o.value(QStringLiteral("length"), 26000).toDouble();
    const int rate = o.value(QStringLiteral("rate"), 44100).toInt();
    const int bits = o.value(QStringLiteral("bits"), 16).toInt();
    const double peak = o.value(QStringLiteral("peak"), -6).toDouble();
    const double noiseDb = o.value(QStringLiteral("noise"), -60).toDouble();
    const double gainDb = o.value(QStringLiteral("gain"), 0).toDouble();
    const bool mono = o.value(QStringLiteral("mono"), false).toBool();
    const uint32_t seed = uint32_t(o.value(QStringLiteral("seed"), 95).toLongLong());
    if (!(lengthMs > 0 && lengthMs <= 3600000))
        return QStringLiteral("length is in ms, more than 0 and at most an hour (3600000)");
    if (rate < 8000 || rate > 192000)
        return QStringLiteral("rate is 8000 to 192000");
    if (bits != 16 && bits != 24)
        return QStringLiteral("bits is 16 or 24");
    std::vector<std::pair<double, double>> tracks, dips;
    if (!spans(o.contains(QStringLiteral("tracks")) ? o.value(QStringLiteral("tracks"))
                                                    : QVariantList{ QVariantList{ 2000, 8000 }, QVariantList{ 10000, 16000 }, QVariantList{ 17200, 22000 } },
               &tracks))
        return QStringLiteral("tracks is a list of [start, end] in ms: [[2000, 8000], [10000, 16000]]");
    if (!spans(o.contains(QStringLiteral("dips")) ? o.value(QStringLiteral("dips")) : QVariantList{ QVariantList{ 13000, 13400 } }, &dips))
        return QStringLiteral("dips is a list of [start, end] in ms: [[13000, 13400]]");
    std::vector<double> clicks;
    for (const QVariant &c : (o.contains(QStringLiteral("clicks")) ? o.value(QStringLiteral("clicks")).toList() : QVariantList{ 100, 9000 }))
        clicks.push_back(c.toDouble() / 1000.0);
    std::vector<bool> clipped(tracks.size(), false);
    for (const QVariant &c : o.value(QStringLiteral("clip")).toList()) {
        const int k = c.toInt();
        if (k < 0 || k >= int(tracks.size()))
            return QStringLiteral("clip names tracks by their index, from 0: %1 isn't one").arg(c.toString());
        clipped[k] = true;
    }

    // mains hum, rumble and a DC offset, added to both channels when asked (none by default,
    // so the defaults stay make-side.py's bytes)
    double humFreq = 0, humAmp = 0, rumbleAmp = 0, dc = 0;
    if (o.contains(QStringLiteral("hum"))) {
        const QVariantMap h = o.value(QStringLiteral("hum")).toMap();
        humFreq = h.value(QStringLiteral("freq"), 60).toDouble();
        const double db = h.value(QStringLiteral("db"), -50).toDouble();
        if ((humFreq != 50 && humFreq != 60) || db > 0)
            return QStringLiteral("hum is { freq: 50 or 60, db: its level, dBFS RMS (-50) }");
        humAmp = std::sqrt(2.0) * std::pow(10.0, db / 20.0);
    }
    if (o.contains(QStringLiteral("rumble"))) {
        const double db = o.value(QStringLiteral("rumble")).toDouble();
        if (db > 0)
            return QStringLiteral("rumble is a 10 Hz tone's level, dBFS RMS (-30)");
        rumbleAmp = std::sqrt(2.0) * std::pow(10.0, db / 20.0);
    }
    if (o.contains(QStringLiteral("dc"))) {
        dc = o.value(QStringLiteral("dc")).toDouble();
        if (std::abs(dc) > 0.5)
            return QStringLiteral("dc is an offset, a fraction of full scale (0.02)");
    }

    // (the defaults' numbers exactly as make-side.py has them: 0.5, 0.0017, 1.0)
    const double amp = peak == -6 ? 0.5 : 0.5 * std::pow(10.0, (peak + 6) / 20.0);
    const double noise = noiseDb == -60 ? 0.0017 : 0.0017 * std::pow(10.0, (noiseDb + 60) / 20.0);
    const double gain = gainDb == 0 ? 1.0 : (gainDb == -40 ? 0.01 : std::pow(10.0, gainDb / 20.0));
    const double clipAmp = 1.2 * amp / 0.5;
    const double full = bits == 16 ? 32767.0 : 8388607.0;
    const int bytes = bits / 8;

    PyRandom rnd(seed);
    const qint64 n = qint64(lengthMs / 1000.0 * rate);
    QByteArray data;
    data.reserve(int(n * 2 * bytes));
    for (qint64 i = 0; i < n; ++i) {
        const double t = double(i) / rate;
        double l = 0.0, r = 0.0;
        bool inDip = false;
        for (const auto &d : dips)
            inDip = inDip || (d.first <= t && t < d.second);
        for (size_t k = 0; k < tracks.size(); ++k) {
            const double a = tracks[k].first, b = tracks[k].second;
            if (a <= t && t < b && !inDip) {
                const double env = std::min({ 1.0, (t - a) / 0.005, (b - t) / 0.005 });
                const double ak = clipped[k] ? clipAmp : amp;
                l = env * ak * gain * std::sin(2 * M_PI * 440 * t);
                r = env * ak * gain * 0.7 * std::sin(2 * M_PI * 660 * t + double(k));
            }
        }
        if (mono)
            r = l;
        const double nl = rnd.uniform(-noise, noise);
        const double nr = mono ? nl : rnd.uniform(-noise, noise);
        l += nl;
        r += nr;
        if (humAmp > 0 || rumbleAmp > 0 || dc != 0) {
            const double extra = humAmp * std::sin(2 * M_PI * humFreq * t) + rumbleAmp * std::sin(2 * M_PI * 10 * t) + dc;
            l += extra;
            r += extra;
        }
        bool click = false;
        for (size_t c = 0; c < clicks.size(); ++c)
            click = click || std::fabs(t - clicks[c]) < (c == 0 ? 0.002 : 0.0005);
        if (click) {
            l += 0.3 * gain;
            r += !mono ? 0.3 * gain : 0.0;
            if (mono)
                r = l;
        }
        l = std::max(-1.0, std::min(1.0, l));
        r = std::max(-1.0, std::min(1.0, r));
        for (double s : { l, r }) {
            // (Python's round(): halves to even, as nearbyint does)
            const int32_t v = int32_t(std::nearbyint(s * full));
            for (int b = 0; b < bytes; ++b)
                data.append(char((uint32_t(v) >> (8 * b)) & 0xff));
        }
    }

    QByteArray wav;
    wav.append("RIFF");
    put32(wav, uint32_t(36 + data.size()));
    wav.append("WAVEfmt ");
    put32(wav, 16);
    put16(wav, 1);
    put16(wav, 2);
    put32(wav, uint32_t(rate));
    put32(wav, uint32_t(rate * 2 * bytes));
    put16(wav, uint16_t(2 * bytes));
    put16(wav, uint16_t(bits));
    wav.append("data");
    put32(wav, uint32_t(data.size()));
    wav.append(data);

    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(wav) != wav.size() || !f.commit())
        return QStringLiteral("%1 can't be written: %2").arg(path, f.errorString());
    return QString();
}

} // namespace TestSide
