#include "tabengine/Pitch.h"

#include <algorithm>
#include <cmath>

namespace tabengine {

namespace {
constexpr double kClear = 0.15;   // a difference this small (of the average one) is the same wave again
constexpr double kQuiet = 0.0015; // -56 dBFS: under it there's only noise
}

PitchFinder::PitchFinder(double sampleRate, double lowest, double highest)
    : m_rate(sampleRate), m_window(2048), m_least(std::max(2, int(sampleRate / highest) - 1)), m_most(int(sampleRate / lowest) + 2)
{
    m_difference.resize(std::size_t(m_most) + 1);
}

Pitch PitchFinder::find(const float *x)
{
    double power = 0, mean = 0;
    const int n = window();
    for (int i = 0; i < n; ++i)
        mean += x[i];
    mean /= n;
    for (int i = 0; i < n; ++i)
        power += (x[i] - mean) * (x[i] - mean);
    if (std::sqrt(power / n) < kQuiet)
        return {};

    // The difference for each delay, over the average of those before it.
    std::vector<double> &d = m_difference;
    d[0] = 1.0;
    double sum = 0;
    for (int lag = 1; lag <= m_most; ++lag) {
        float total = 0;
        for (int i = 0; i < m_window; ++i) {
            const float by = x[i] - x[i + lag];
            total += by * by;
        }
        sum += total;
        d[std::size_t(lag)] = sum > 0 ? double(total) * lag / sum : 1.0;
    }

    const auto at = [&](int lag) { return d[std::size_t(lag)]; };
    int best = -1;
    for (int lag = m_least; lag < m_most; ++lag)
        if (at(lag) < kClear) { // down to the bottom of this dip
            while (lag + 1 < m_most && at(lag + 1) < at(lag))
                ++lag;
            best = lag;
            break;
        }
    if (best < 0) // none is clear: say how near the nearest came
        return {0.0, std::clamp(1.0 - *std::min_element(d.begin() + m_least, d.end()), 0.0, 1.0) * 0.5};

    // Between samples: the bottom of the curve through it and those either side.
    double period = best;
    const double a = at(best - 1), b = at(best), c = at(best + 1);
    if (const double curve = a - 2 * b + c; curve > 0)
        period += std::clamp(0.5 * (a - c) / curve, -1.0, 1.0);
    return {m_rate / period, std::clamp(1.0 - b, 0.0, 1.0)};
}

double midiOf(double frequency, double a4) { return 69.0 + 12.0 * std::log2(frequency / a4); }
double frequencyOf(double midi, double a4) { return a4 * std::exp2((midi - 69.0) / 12.0); }

std::string noteName(int midi)
{
    static const char *const kNames[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return kNames[((midi % 12) + 12) % 12];
}

} // namespace tabengine
